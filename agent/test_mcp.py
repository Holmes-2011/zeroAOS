#!/usr/bin/env python3
"""zeroAOS MCP stdio 端到端测试：起 QEMU（串口 TCP），用 subprocess 跑 agent.mcp_stdio，
按 MCP 2024-11-05 的 stdio 传输发 JSON-RPC，断言 initialize / tools/list / tools/call。

用法：
    python3 agent/test_mcp.py                        # 默认镜像 versions/v0.32-browser/build/os-image.bin
    python3 agent/test_mcp.py /path/to/os-image.bin  # 指定镜像
    IMAGE=/path/to/os-image.bin python3 agent/test_mcp.py

环境变量：
    IMAGE      镜像路径（命令行参数优先，其次 $IMAGE，最后默认 v0.32 镜像）
    QEMU       QEMU 可执行文件
    QEMU_BIOS  QEMU 的 -L 固件目录（存在才加 -L）

镜像不存在时打印 [跳过] 并以 0 退出（不伪造结果）。
"""
import json
import os
os.environ.setdefault("DYLD_FRAMEWORK_PATH", os.path.expanduser("~/Applications/UTM.app/Contents/Frameworks")) if not os.path.isdir("/Applications/UTM.app/Contents/Frameworks") else None
import select
import shutil
import socket
import subprocess
import sys
import tempfile
import time
import traceback

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
QEMU = os.environ.get(
    "QEMU", os.path.expanduser("~/Documents/Harness WorkSpace/c-dev-apps/toolchain/qemu-i386"))
QEMU_BIOS = os.environ.get("QEMU_BIOS", "/Applications/UTM.app/Contents/Resources/qemu")
DEFAULT_IMAGE = os.path.join(REPO_ROOT, "versions/v0.32-browser/build/os-image.bin")

PASS = 0
FAIL = 0


def check(desc, cond, detail=""):
    """记录一条断言结果。"""
    global PASS, FAIL
    if cond:
        print("[通过] " + desc)
        PASS += 1
    else:
        print("[失败] " + desc)
        if detail != "":
            print("       " + str(detail)[:800])
        FAIL += 1
    return bool(cond)


def free_port():
    """让内核分配一个空闲 TCP 端口（先占再放，冲突概率极低）。"""
    sock = socket.socket()
    try:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]
    finally:
        sock.close()


class McpClient:
    """MCP stdio 客户端：一行一条 JSON-RPC，读超时用 select 控制。"""

    def __init__(self, proc):
        self.proc = proc
        self.buf = b""
        self.next_id = 1

    def send(self, message):
        raw = (json.dumps(message, ensure_ascii=False) + "\n").encode("utf-8")
        self.proc.stdin.write(raw)
        self.proc.stdin.flush()

    def send_raw(self, text):
        self.proc.stdin.write((text + "\n").encode("utf-8"))
        self.proc.stdin.flush()

    def read(self, timeout=40.0):
        """读一条响应；超时/EOF/非 JSON 都抛异常。"""
        deadline = time.monotonic() + timeout
        while True:
            while b"\n" not in self.buf:
                remain = deadline - time.monotonic()
                if remain <= 0:
                    raise TimeoutError("等待 MCP 响应超时（%.0fs）" % timeout)
                ready, _, _ = select.select([self.proc.stdout], [], [], remain)
                if not ready:
                    raise TimeoutError("等待 MCP 响应超时（%.0fs）" % timeout)
                chunk = os.read(self.proc.stdout.fileno(), 65536)
                if not chunk:
                    raise EOFError("MCP 服务器已退出（stdout EOF）")
                self.buf += chunk
            line, self.buf = self.buf.split(b"\n", 1)
            line = line.strip()
            if not line:
                continue  # 空行忽略（协议要求 stdout 只输出 JSON，空行不算错误）
            # stdout 只允许是 JSON：解析失败说明服务器往 stdout 打了日志
            return json.loads(line.decode("utf-8"))

    def request(self, method, params=None, timeout=40.0):
        req_id = self.next_id
        self.next_id += 1
        self.send({"jsonrpc": "2.0", "id": req_id, "method": method, "params": params or {}})
        response = self.read(timeout)
        if response.get("id") != req_id:
            raise AssertionError("响应 id 不匹配: 期望 %r, 实际 %r" % (req_id, response.get("id")))
        return response

    def request_retry(self, method, params=None, attempts=3, timeout=40.0):
        """只读请求重试：QEMU 刚启动时串口 TCP 可能还没 bind，重连一次够不够看运气。"""
        last = None
        for _ in range(attempts):
            last = self.request(method, params, timeout=timeout)
            if "result" in last:
                return last
            time.sleep(0.5)
        return last

    def notify(self, method, params=None):
        self.send({"jsonrpc": "2.0", "method": method, "params": params or {}})


def _dump_tail(path, lines=20):
    try:
        with open(path, "r", encoding="utf-8", errors="replace") as f:
            rows = f.readlines()
        return "".join(rows[-lines:])
    except OSError:
        return "<无日志>"


def main(argv=None):
    global FAIL
    argv = list(sys.argv[1:] if argv is None else argv)
    # 镜像路径：位置参数 / --image PATH / --image=PATH > $IMAGE > 默认 v0.32 镜像
    image = None
    if argv and argv[0] == "--image" and len(argv) >= 2:
        image = argv[1]
    elif argv and argv[0].startswith("--image="):
        image = argv[0][len("--image="):]
    elif argv and not argv[0].startswith("--"):
        image = argv[0]
    image = image or os.environ.get("IMAGE", DEFAULT_IMAGE)
    image = os.path.abspath(image)
    if not os.path.isfile(image):
        print("[跳过] 镜像不存在: %s" % image)
        print("       用法: python3 agent/test_mcp.py [os-image.bin|--image os-image.bin]  或  IMAGE=/path/to/os-image.bin python3 agent/test_mcp.py")
        return 0
    if not (os.path.isfile(QEMU) and os.access(QEMU, os.X_OK)):
        print("[失败] QEMU 不存在或不可执行: %s" % QEMU)
        return 1

    serial_port = free_port()
    tmp_dir = tempfile.mkdtemp(prefix="zeroos-mcp-test.")
    qemu_log = os.path.join(tmp_dir, "qemu.log")
    mcp_log = os.path.join(tmp_dir, "mcp.log")

    qemu_args = []
    if os.path.isdir(QEMU_BIOS):
        qemu_args += ["-L", QEMU_BIOS]
    qemu_args += [
        "-M", "pc", "-m", "64", "-snapshot",
        "-drive", "format=raw,file=%s" % image,
        "-serial", "tcp:127.0.0.1:%d,server=on,wait=on" % serial_port,
        "-display", "none", "-monitor", "none",
    ]
    mcp_args = [sys.executable, "-m", "agent.mcp_stdio", "--serial-port", str(serial_port)]

    print("== zeroAOS MCP stdio 测试 ==")
    print("   镜像: %s" % image)
    print("   串口: 127.0.0.1:%d" % serial_port)

    qemu = None
    mcp = None
    qemu_log_file = mcp_log_file = None
    try:
        qemu_log_file = open(qemu_log, "wb")
        qemu = subprocess.Popen([QEMU] + qemu_args, cwd=REPO_ROOT,
                                stdout=qemu_log_file, stderr=subprocess.STDOUT)
        time.sleep(0.3)  # 给 QEMU 一点时间把串口 TCP 端口 bind 起来
        mcp_log_file = open(mcp_log, "wb")
        mcp = subprocess.Popen(mcp_args, cwd=REPO_ROOT, stdin=subprocess.PIPE,
                               stdout=subprocess.PIPE, stderr=mcp_log_file)
        client = McpClient(mcp)

        # ---- initialize ----
        init = client.request("initialize", {
            "protocolVersion": "2024-11-05",
            "capabilities": {},
            "clientInfo": {"name": "zeroos-mcp-test", "version": "0.1"},
        })
        result = init.get("result", {})
        check("initialize 返回 protocolVersion 2024-11-05",
              result.get("protocolVersion") == "2024-11-05", init)
        check("initialize 声明 tools 能力", isinstance(result.get("capabilities", {}).get("tools"), dict), init)
        check("initialize 返回 serverInfo（name=zeroos-mcp）",
              result.get("serverInfo", {}).get("name") == "zeroos-mcp", init)

        # ---- 通知不响应：发完 notifications/initialized 再 ping，第一个响应必须是 ping ----
        client.notify("notifications/initialized")
        pong = client.request("ping")
        check("notifications/initialized 不响应，随后的 ping 正常", pong.get("result") == {}, pong)

        # ---- tools/list ----
        listed = client.request_retry("tools/list")
        tools = listed.get("result", {}).get("tools", [])
        names = [t.get("name") for t in tools]
        check("tools/list 返回至少 5 个工具", len(tools) >= 5, listed)
        check("tools/list 含只读工具 get_uptime", "get_uptime" in names, names)
        uptime = next((t for t in tools if t.get("name") == "get_uptime"), {})
        schema = uptime.get("inputSchema", {})
        props = schema.get("properties", {})
        check("get_uptime 的 inputSchema 是 object + args:string + required:[]",
              schema.get("type") == "object"
              and props.get("args", {}).get("type") == "string"
              and schema.get("required") == [], schema)
        check("get_uptime 的 description 标注了工具等级",
              "level: readonly" in uptime.get("description", ""), uptime.get("description"))

        # ---- tools/call：只读工具 ----
        called = client.request("tools/call", {"name": "get_uptime", "arguments": {"args": ""}})
        result = called.get("result", {})
        content = result.get("content") or [{}]
        text = content[0].get("text", "")
        check("tools/call get_uptime 返回 isError=false 且含 uptime_ms=",
              result.get("isError") is False and "uptime_ms=" in text, called)

        # ---- tools/call：destructive 默认拒绝 ----
        if "clear_events" in names:
            denied = client.request("tools/call", {"name": "clear_events", "arguments": {"args": ""}})
            result = denied.get("result", {})
            content = result.get("content") or [{}]
            text = content[0].get("text", "")
            check("tools/call clear_events 默认被拒（destructive/isError=true）",
                  result.get("isError") is True and "destructive" in text, denied)
        else:
            print("[跳过] 当前镜像工具清单里没有 clear_events，跳过破坏性拒绝断言")

        # ---- 协议错误路径 ----
        unknown = client.request("resources/list")
        check("未知方法返回 JSON-RPC -32601",
              unknown.get("error", {}).get("code") == -32601, unknown)
        bad_params = client.request("tools/call", {"arguments": {}})
        check("tools/call 缺 name 返回 JSON-RPC -32602",
              bad_params.get("error", {}).get("code") == -32602, bad_params)
        client.send_raw("this is not json")
        parse_err = client.read()
        check("非法 JSON 行返回 JSON-RPC -32700",
              parse_err.get("error", {}).get("code") == -32700, parse_err)

        # ---- MCP 日志必须全在 stderr：stdout 上每一行都已被 json.loads 解析过，
        #      这里再确认 stderr 有启动日志（stdout 没有日志是这条断言的前提） ----
        check("MCP 日志走 stderr（mcp.log 非空）",
              os.path.getsize(mcp_log) > 0, _dump_tail(mcp_log, 5))

    except Exception:
        print("[失败] 测试过程异常：")
        traceback.print_exc()
        FAIL += 1
    finally:
        for proc in (mcp, qemu):
            if proc is not None:
                try:
                    proc.terminate()
                except OSError:
                    pass
        for proc in (mcp, qemu):
            if proc is not None:
                try:
                    proc.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait(timeout=5)
        for handle in (mcp_log_file, qemu_log_file):
            if handle is not None:
                handle.close()

    if FAIL:
        print()
        print("---- mcp.log ----")
        print(_dump_tail(mcp_log))
        print("---- qemu.log ----")
        print(_dump_tail(qemu_log))
        print("（日志保留在 %s）" % tmp_dir)

    print()
    print("结果：%s" % ("全部通过（%d 项）" % PASS if FAIL == 0
                     else "有失败（通过 %d 项，失败 %d 项）" % (PASS, FAIL)))
    if FAIL == 0:
        shutil.rmtree(tmp_dir, ignore_errors=True)
    return 0 if FAIL == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
