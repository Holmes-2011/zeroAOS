"""zeroAOS 管理 API：只用 Python 标准库实现的 HTTP JSON 服务。

把宿主机侧的 Agent 运行时包装成一个本机 HTTP 服务，外部程序（脚本、编辑器插件、
本地 Web 控制台、其它 Agent）就可以用普通 HTTP 请求来「让 AI 管理 zeroAOS」：

    HTTP 客户端 ──► ThreadingHTTPServer ──► Manager ──► Bridge（串口 TCP）──► zeroAOS 内核
                                              │
                                              └─ 工具等级过滤 + 内存审计日志（可选 JSONL）

安全边界（默认最保守）：
- 只绑定 127.0.0.1（默认 --host 127.0.0.1）；绑非本机地址必须显式给 --token。
- destructive / system 等级的工具默认拒绝，返回 outcome=denied_by_api；
  要真正执行必须显式 --allow-destructive。
- 设置 --token（或环境变量 ZERO_API_TOKEN）后，所有 /v1/* 端点都要求
  Authorization: Bearer <token>；/healthz 不需要鉴权，方便探活。
- 审计日志只保存在内存（最近 200 条）；给了 --audit-file 才追加写 JSONL。

用法：
    python3 -m agent.server --port 8765 --serial-port 5621
    python3 -m agent.server --port 8765 --serial-port 5621 --token my-secret
    python3 -m agent.server --port 8765 --allow-destructive --audit-file audit.jsonl
"""
import argparse
import datetime
import hmac
import http.server
import ipaddress
import json
import os
import sys
import threading
import traceback
from urllib.parse import parse_qs, urlparse

from .backends import OpenAIBackend, ScriptedBackend
from .loop import run as run_loop
from .protocol import Bridge, BridgeError

# 内存审计日志最多保留多少条（协议里建议的数量，避免长时间运行占内存）
AUDIT_LIMIT = 200
# 这两个等级默认不通过 API 放行（需要 --allow-destructive）
DESTRUCTIVE_LEVELS = ("destructive", "system")
# 串口调用默认超时；和 Bridge.call 的默认值保持一致
SERIAL_TIMEOUT = 5.0
# HTTP 请求体上限（管理 API 只发小 JSON，1 MiB 足够）
MAX_BODY = 1 << 20


def _now_iso():
    """本地时区的 ISO8601 时间，精确到毫秒，写审计日志用。"""
    return datetime.datetime.now().astimezone().isoformat(timespec="milliseconds")


class _GuardedBridge:
    """给 loop.run 用的桥接代理：所有工具调用都走 Manager.call。

    这样 Agent 循环里的工具调用也会被工具等级过滤、也会记审计日志，
    不会绕过 Manager 直接从串口发破坏性工具。
    """

    def __init__(self, manager):
        self._manager = manager
        # loop.run 只需要 tools 和 call 两个属性，工具清单在 arm 时已经握手拿到
        self.tools = manager.tools()

    def call(self, name, args="", timeout=SERIAL_TIMEOUT):
        return self._manager.call(name, args)


class Manager:
    """管理 zeroAOS 的单例：懒连接串口、工具等级过滤、审计日志、Agent 循环。"""

    def __init__(self, serial_host="127.0.0.1", serial_port=5621,
                 allow_destructive=False, audit_file=None):
        self.serial_host = serial_host
        self.serial_port = serial_port
        self.allow_destructive = bool(allow_destructive)
        self.audit_file = audit_file
        self._bridge = None
        self._welcome = None
        self._tools = []
        self._audit_log = []
        # Manager 会被 ThreadingHTTPServer 的多个线程同时调用，串口是单线程的，
        # 所以所有收发和状态都要串行化；用 RLock 是因为 call() 里还会嵌套 _perform()。
        self._lock = threading.RLock()

    # ---------------- 串口连接：懒连接 + 失败重连一次 ----------------

    def _connect(self):
        """新建一条 Bridge 并完成握手。失败时关掉半开的 socket 再抛出。"""
        bridge = Bridge(self.serial_host, self.serial_port)
        try:
            welcome, tools = bridge.handshake()
        except Exception:
            bridge.close()
            raise
        return bridge, welcome, tools

    def _bridge_locked(self):
        """返回已握手好的 Bridge；未连接时懒连接。调用方必须持有 self._lock。"""
        if self._bridge is None:
            bridge, welcome, tools = self._connect()
            self._bridge = bridge
            self._welcome = welcome
            self._tools = tools
        return self._bridge

    def _drop_locked(self):
        """丢弃当前连接，下次请求会重新懒连接。调用方必须持有 self._lock。"""
        if self._bridge is not None:
            self._bridge.close()
        self._bridge = None
        self._welcome = None
        self._tools = []

    def _ensure(self):
        """确保有一条握手完成的连接；失败时丢弃再重连一次。调用方须持有 self._lock。"""
        try:
            return self._bridge_locked()
        except (BridgeError, OSError) as first:
            self._drop_locked()
            try:
                return self._bridge_locked()
            except (BridgeError, OSError) as second:
                self._drop_locked()
                raise BridgeError("串口桥接失败: %s（首次: %s）" % (second, first)) from second

    def _perform(self, op):
        """在锁内执行 op(bridge)；连接/收发失败时丢弃连接、重连一次再试。

        注意：如果失败发生在「调用已经发出、但结果没收到」的时候（比如内核
        忙导致超时），重试可能让只读/可撤销工具被执行两次。破坏性/系统级工具
        默认拒绝，所以自动重试只发生在允许的等级上；这是文档里写明的已知限制。
        """
        with self._lock:
            bridge = self._ensure()  # 连接失败已经在 _ensure 里重连过一次
            try:
                return op(bridge)
            except (BridgeError, OSError, ValueError) as first:
                self._drop_locked()
                bridge = self._ensure()
                try:
                    return op(bridge)
                except (BridgeError, OSError, ValueError) as second:
                    self._drop_locked()
                    raise BridgeError("串口桥接失败: %s（首次: %s）" % (second, first)) from second

    # ---------------- 只读信息 ----------------

    def status(self):
        """系统概况：内核版本、开发者模式、启动时长、工具数量。"""
        def op(_bridge):
            # _perform 已经保证连接可用、welcome/tools 已缓存
            welcome = self._welcome or {}
            return {
                "kernel": welcome.get("kernel"),
                "devmode": welcome.get("devmode"),
                "uptime_ms": welcome.get("uptime_ms"),
                "tools": len(self._tools),
            }

        return self._perform(op)

    def tools(self):
        """内核登记的工具清单（深拷贝，避免调用方改到内部缓存）。"""
        return self._perform(lambda _bridge: [dict(t) for t in self._tools])

    def _tool_level_locked(self, name):
        """按名字查工具等级；未知工具返回 None（交给内核回 unknown_tool）。"""
        for tool in self._tools:
            if tool.get("name") == name:
                return tool.get("level")
        return None

    # ---------------- 工具调用 ----------------

    def call(self, name, args=""):
        """调用一个 zeroAOS 工具；destructive/system 未开启时直接拒绝。

        返回内核的 result 字典（ok 时），或者拒绝时的
        {"outcome": "denied_by_api", "output": "destructive tools disabled"}。
        """
        if not isinstance(name, str) or not name:
            raise ValueError("工具名不能为空")
        if args is None:
            args = ""
        if not isinstance(args, str):
            args = str(args)

        with self._lock:
            self._ensure()  # 先握手拿工具清单，才能判断等级
            level = self._tool_level_locked(name)
            if level in DESTRUCTIVE_LEVELS and not self.allow_destructive:
                self._audit_locked(name, args, "denied_by_api")
                return {"outcome": "denied_by_api", "output": "destructive tools disabled"}

            result = self._perform(lambda b: b.call(name, args, timeout=SERIAL_TIMEOUT))
            outcome = result.get("outcome")
            self._audit_locked(name, args, outcome)
            return result

    # ---------------- 审计日志 ----------------

    def _audit_locked(self, name, args, outcome):
        """记一条审计：内存环形列表；配置了文件就同时追加 JSONL。"""
        entry = {"time": _now_iso(), "name": name, "args": args, "outcome": outcome}
        self._audit_log.append(entry)
        if len(self._audit_log) > AUDIT_LIMIT:
            del self._audit_log[: len(self._audit_log) - AUDIT_LIMIT]
        if self.audit_file:
            self._append_jsonl_locked(self.audit_file, [entry])

    def audit_entries(self, limit=50):
        """最近 limit 条审计（不超过 AUDIT_LIMIT）。"""
        try:
            limit = int(limit)
        except (TypeError, ValueError):
            limit = 50
        if limit <= 0:
            limit = 50
        limit = min(limit, AUDIT_LIMIT)
        with self._lock:
            return list(self._audit_log[-limit:])

    def export_audit(self, path, limit=50):
        """把最近 limit 条审计追加写进 path（JSONL），返回写入的条数。"""
        if not isinstance(path, str) or not path:
            raise ValueError("审计文件路径不能为空")
        entries = self.audit_entries(limit)
        with self._lock:
            self._append_jsonl_locked(path, entries)
        return len(entries)

    def _append_jsonl_locked(self, path, entries):
        try:
            with open(os.path.expanduser(path), "a", encoding="utf-8") as f:
                for entry in entries:
                    f.write(json.dumps(entry, ensure_ascii=False) + "\n")
        except OSError as exc:
            # 审计写失败不能影响工具调用本身，只记到 stderr
            sys.stderr.write("[audit] 写 %s 失败: %s\n" % (path, exc))

    # ---------------- Agent 循环 ----------------

    def run_agent(self, task, plan=None, backend="scripted", model=None, base_url=None):
        """跑一轮 Agent 循环：模型 → 工具 → 结果 → 模型。

        backend="scripted" 需要 plan（和 ScriptedBackend 的格式一样）；
        backend="openai" 用 model / base_url 连 OpenAI 兼容服务。
        工具调用经由 _GuardedBridge 走 Manager.call，因此同样受等级过滤和审计。
        """
        if not isinstance(task, str) or not task.strip():
            raise ValueError("task 不能为空")
        if backend == "scripted":
            if not isinstance(plan, list) or not plan:
                raise ValueError("scripted 后端需要非空的 plan 数组")
            backend_obj = ScriptedBackend(plan)
        elif backend == "openai":
            backend_obj = OpenAIBackend(base_url=base_url, model=model)
        else:
            raise ValueError("不支持的 backend: %r（只能是 scripted / openai）" % (backend,))

        with self._lock:
            self._ensure()
        guarded = _GuardedBridge(self)
        text, transcript = run_loop(task, guarded, backend_obj)
        return {"text": text, "steps": transcript, "backend": backend}

    # ---------------- 生命周期 ----------------

    def close(self):
        with self._lock:
            self._drop_locked()


class BadRequest(Exception):
    """HTTP 400：请求内容不合法。"""


class APIServer(http.server.ThreadingHTTPServer):
    """带 Manager / token / CORS 状态的多线程 HTTP 服务。"""

    daemon_threads = True
    allow_reuse_address = True

    def __init__(self, addr, manager, token=None, cors=True):
        super().__init__(addr, APIHandler)
        self.manager = manager
        self.token = token or None
        self.cors = bool(cors)


class APIHandler(http.server.BaseHTTPRequestHandler):
    """一条路由对应一个方法；所有异常在 _handle 里统一转成 {"error": ...}。"""

    server_version = "zeroos-api/0.1"
    protocol_version = "HTTP/1.1"

    # 路由表：路径 → 处理函数名（只实现 GET/POST）
    GET_ROUTES = {"/v1/status": "_status", "/v1/tools": "_tools", "/v1/audit": "_audit"}
    POST_ROUTES = {"/v1/call": "_call", "/v1/agent": "_agent"}

    # BaseHTTPRequestHandler 默认把日志打到 stderr，这里统一加前缀
    def log_message(self, fmt, *args):
        sys.stderr.write("[api] %s - %s\n" % (self.address_string(), fmt % args))

    # ---------------- HTTP 方法入口 ----------------

    def do_OPTIONS(self):
        self._send(204, None)

    def do_GET(self):
        self._handle("GET")

    def do_POST(self):
        self._handle("POST")

    def _handle(self, method):
        try:
            parsed = urlparse(self.path)
            path = parsed.path.rstrip("/") or "/"
            if path == "/healthz":
                if method != "GET":
                    return self._send(405, {"error": "method not allowed"})
                return self._send(200, {"ok": True})
            if not path.startswith("/v1/"):
                return self._send(404, {"error": "not found"})
            if not self._check_token():
                return self._send(401, {"error": "unauthorized"},
                                  [("WWW-Authenticate", 'Bearer realm="zeroos"')])
            routes = self.GET_ROUTES if method == "GET" else self.POST_ROUTES
            handler_name = routes.get(path)
            if handler_name is None:
                all_paths = set(self.GET_ROUTES) | set(self.POST_ROUTES)
                if path in all_paths:
                    return self._send(405, {"error": "method not allowed"})
                return self._send(404, {"error": "not found"})
            getattr(self, handler_name)(parsed)
        except BadRequest as exc:
            self._send(400, {"error": str(exc)})
        except BridgeError as exc:
            # 串口/内核侧的问题统一按上游错误（502 Bad Gateway）返回
            sys.stderr.write("[api] 串口桥接错误: %s\n" % exc)
            self._send(502, {"error": "serial bridge: %s" % exc})
        except (BrokenPipeError, ConnectionResetError):
            # 客户端提前断开，不用回应
            pass
        except Exception as exc:  # 兜底：任何未预期异常都要变成 JSON 错误
            traceback.print_exc(file=sys.stderr)
            self._send(500, {"error": "internal error: %s" % exc})

    # ---------------- 鉴权 / 请求体 ----------------

    def _check_token(self):
        token = self.server.token
        if not token:
            return True
        header = self.headers.get("Authorization", "")
        if not header.startswith("Bearer "):
            return False
        return hmac.compare_digest(header[7:].strip(), token)

    def _json_body(self):
        """读取并解析 JSON 对象请求体；任何问题都抛 BadRequest（→ 400）。"""
        length = self.headers.get("Content-Length")
        if length is None:
            raise BadRequest("缺少 Content-Length")
        try:
            size = int(length)
        except ValueError:
            raise BadRequest("Content-Length 不合法")
        if size < 0 or size > MAX_BODY:
            raise BadRequest("请求体过大（上限 %d 字节）" % MAX_BODY)
        raw = self.rfile.read(size)
        try:
            data = json.loads(raw.decode("utf-8"))
        except (UnicodeDecodeError, json.JSONDecodeError):
            raise BadRequest("请求体不是合法 JSON")
        if not isinstance(data, dict):
            raise BadRequest("请求体必须是 JSON 对象")
        return data

    # ---------------- 具体端点 ----------------

    def _status(self, parsed):
        self._send(200, self.server.manager.status())

    def _tools(self, parsed):
        self._send(200, {"tools": self.server.manager.tools()})

    def _call(self, parsed):
        data = self._json_body()
        name = data.get("name")
        if not isinstance(name, str) or not name:
            raise BadRequest("缺少字符串字段 name")
        args = data.get("args", "")
        if args is None:
            args = ""
        if not isinstance(args, str):
            raise BadRequest("args 必须是字符串（格式和 `tool <name> [args]` 一样）")
        self._send(200, self.server.manager.call(name, args))

    def _agent(self, parsed):
        data = self._json_body()
        task = data.get("task")
        if not isinstance(task, str) or not task.strip():
            raise BadRequest("缺少字符串字段 task")
        backend = data.get("backend") or "scripted"
        if backend not in ("scripted", "openai"):
            raise BadRequest("backend 只能是 scripted 或 openai")
        plan = data.get("plan")
        if plan is not None and not isinstance(plan, list):
            raise BadRequest("plan 必须是数组")
        model = data.get("model")
        base_url = data.get("base_url")
        for key, value in (("model", model), ("base_url", base_url)):
            if value is not None and not isinstance(value, str):
                raise BadRequest("%s 必须是字符串" % key)
        if backend == "scripted" and not plan:
            raise BadRequest("scripted 后端需要非空的 plan 数组")
        result = self.server.manager.run_agent(
            task, plan=plan, backend=backend, model=model, base_url=base_url)
        self._send(200, result)

    def _audit(self, parsed):
        params = parse_qs(parsed.query)
        limit = 50
        if "limit" in params:
            try:
                limit = int(params["limit"][0])
            except ValueError:
                raise BadRequest("limit 必须是整数")
            if limit <= 0:
                raise BadRequest("limit 必须大于 0")
        manager = self.server.manager
        entries = manager.audit_entries(limit)
        payload = {"entries": entries, "count": len(entries)}
        if "file" in params:
            # ?file=路径：把本次返回的审计窗口追加写进 JSONL（本机管理工具用）
            path = params["file"][0]
            if not path:
                raise BadRequest("file 不能为空")
            written = manager.export_audit(path, limit)
            payload["file"] = path
            payload["written"] = written
        self._send(200, payload)

    # ---------------- 统一响应 ----------------

    def _cors_headers(self):
        if not self.server.cors:
            return []
        return [
            ("Access-Control-Allow-Origin", "*"),
            ("Access-Control-Allow-Methods", "GET, POST, OPTIONS"),
            ("Access-Control-Allow-Headers", "Authorization, Content-Type"),
            ("Access-Control-Max-Age", "600"),
        ]

    def _send(self, status, payload, extra_headers=None):
        body = b"" if payload is None else (
            json.dumps(payload, ensure_ascii=False) + "\n").encode("utf-8")
        try:
            self.send_response(status)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            for key, value in self._cors_headers():
                self.send_header(key, value)
            for key, value in (extra_headers or []):
                self.send_header(key, value)
            self.end_headers()
            if body:
                self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError):
            pass


def _is_loopback(host):
    """--host 是否为本机地址（本机才允许开 CORS *）。"""
    if host in ("localhost",):
        return True
    try:
        return ipaddress.ip_address(host).is_loopback
    except ValueError:
        return False


def main(argv=None):
    parser = argparse.ArgumentParser(
        prog="python3 -m agent.server",
        description="zeroAOS 管理 API：通过 HTTP JSON 让外部程序调用 zeroAOS 工具、跑 Agent 循环。")
    parser.add_argument("--host", default="127.0.0.1",
                        help="HTTP 监听地址（默认 127.0.0.1；绑非本机地址必须给 --token）")
    parser.add_argument("--port", type=int, default=8765, help="HTTP 端口（默认 8765）")
    parser.add_argument("--serial-host", default="127.0.0.1", help="zeroAOS 串口 TCP 地址")
    parser.add_argument("--serial-port", type=int, default=5621,
                        help="zeroAOS 串口 TCP 端口（QEMU -serial tcp:...，默认 5621）")
    parser.add_argument("--token", default=os.environ.get("ZERO_API_TOKEN"),
                        help="API 令牌；也可用环境变量 ZERO_API_TOKEN")
    parser.add_argument("--allow-destructive", action="store_true",
                        help="允许调用 destructive / system 等级的工具（默认拒绝）")
    parser.add_argument("--audit-file", default=None,
                        help="审计日志 JSONL 追加写入路径（不设则只在内存里）")
    args = parser.parse_args(argv)

    if not _is_loopback(args.host) and not args.token:
        parser.error("绑定非本机地址时必须设置 --token（否则任何人可调用内核工具）")

    # 只有本机绑定时才开 CORS *；对局域网/公网暴露时不加跨域头
    cors = _is_loopback(args.host)

    manager = Manager(serial_host=args.serial_host, serial_port=args.serial_port,
                      allow_destructive=args.allow_destructive,
                      audit_file=args.audit_file)
    server = APIServer((args.host, args.port), manager, token=args.token, cors=cors)

    sys.stderr.write(
        "[api] zeroAOS 管理 API 已启动: http://%s:%d（串口 %s:%d, 破坏性工具: %s, 鉴权: %s）\n" % (
            args.host, args.port, args.serial_host, args.serial_port,
            "允许" if args.allow_destructive else "拒绝",
            "开" if args.token else "关"))
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        sys.stderr.write("[api] 收到 Ctrl-C，退出\n")
    finally:
        server.server_close()
        manager.close()


if __name__ == "__main__":
    main()
