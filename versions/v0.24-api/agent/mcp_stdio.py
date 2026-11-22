"""zeroAOS MCP stdio 服务器：把内核工具暴露成 MCP（Model Context Protocol）工具。

用最朴素的 JSON-RPC 2.0 over stdio：stdin/stdout 一行一条 JSON，stdout 只输出
协议响应，日志一律走 stderr（否则会污染 MCP 通道）。实现的方法：

    initialize              握手，返回 protocolVersion / capabilities / serverInfo
    notifications/initialized  通知，不响应
    ping                    返回空结果
    tools/list              每个 zeroAOS 工具 → {name, description, inputSchema}
    tools/call              调工具；参数在 arguments.args（字符串），走 Manager.call

和 agent/server.py 共用 Manager：同样是懒连接、失败重连一次、destructive/system
默认拒绝（必须显式 --allow-destructive）。

在 Claude Desktop / Cursor 等 MCP 客户端里配置（stdio）：

    {
      "mcpServers": {
        "zeroos": {
          "command": "python3",
          "args": ["-m", "agent.mcp_stdio", "--serial-port", "5621"]
        }
      }
    }

用法：
    python3 -m agent.mcp_stdio --serial-port 5621 [--allow-destructive]
"""
import argparse
import json
import sys

from .server import BridgeError, Manager

# 本实现跟随 MCP 2024-11-05 版的 stdio 传输：一行一条 JSON-RPC 消息
PROTOCOL_VERSION = "2024-11-05"
SERVER_INFO = {"name": "zeroos-mcp", "version": "0.1.0"}

# JSON-RPC 2.0 错误码
PARSE_ERROR = -32700
INVALID_REQUEST = -32600
METHOD_NOT_FOUND = -32601
INVALID_PARAMS = -32602
INTERNAL_ERROR = -32603


def _log(message):
    """日志只走 stderr，绝不碰 stdout（stdout 是 MCP 协议通道）。"""
    sys.stderr.write("[mcp] %s\n" % message)
    sys.stderr.flush()


def _tool_schema(tool):
    """把一个 zeroAOS 工具描述转成 MCP tools/list 需要的 shape。

    内核的工具参数是一个字符串（和 shell 里 `tool <name> [args]` 一样），
    所以 inputSchema 只有一个可选的 args 字符串字段，required 为空数组。
    """
    name = tool.get("name", "")
    description = tool.get("description", "")
    params = tool.get("params", "")
    level = tool.get("level", "?")
    extra = []
    if params:
        extra.append("params: %s" % params)
    extra.append("level: %s" % level)
    description = "%s（%s）" % (description, "; ".join(extra)) if description else "; ".join(extra)
    return {
        "name": name,
        "description": description,
        "inputSchema": {
            "type": "object",
            "properties": {
                "args": {
                    "type": "string",
                    "description": "工具参数字符串，和 `tool <name> [args]` 的 [args] 完全一样；"
                                   "不需要参数就留空。",
                },
            },
            "required": [],
        },
    }


class McpServer:
    """JSON-RPC 分发器：不碰 stdio，方便单测；只依赖 Manager。"""

    def __init__(self, manager):
        self.manager = manager

    @staticmethod
    def _result(req_id, result):
        return {"jsonrpc": "2.0", "id": req_id, "result": result}

    @staticmethod
    def _error(req_id, code, message, data=None):
        error = {"code": code, "message": message}
        if data is not None:
            error["data"] = data
        return {"jsonrpc": "2.0", "id": req_id, "error": error}

    def handle(self, message):
        """处理一条已解析的 JSON-RPC 消息；通知返回 None（不回应）。"""
        if not isinstance(message, dict):
            return self._error(None, INVALID_REQUEST, "消息必须是 JSON 对象")
        if message.get("jsonrpc") != "2.0":
            return self._error(message.get("id"), INVALID_REQUEST, "缺少 jsonrpc: \"2.0\"")

        method = message.get("method")
        req_id = message.get("id")
        is_notification = "id" not in message

        if not isinstance(method, str) or not method:
            # 没有 method 的请求（比如客户端回过来的响应）忽略；有 id 就按非法请求处理
            if is_notification:
                return None
            return self._error(req_id, INVALID_REQUEST, "缺少 method")

        try:
            if method == "initialize":
                result = self._initialize(message.get("params"))
            elif method == "notifications/initialized":
                # 初始化完成通知：按协议不响应
                _log("客户端已初始化")
                return None
            elif method == "ping":
                result = {}
            elif method == "tools/list":
                result = {"tools": [_tool_schema(t) for t in self.manager.tools()]}
            elif method == "tools/call":
                return self._tools_call(req_id, message.get("params"))
            else:
                if is_notification:
                    return None  # 未知通知直接忽略
                return self._error(req_id, METHOD_NOT_FOUND, "method not found: %s" % method)
        except BridgeError as exc:
            _log("串口桥接错误: %s" % exc)
            if is_notification:
                return None
            return self._error(req_id, INTERNAL_ERROR, "serial bridge unavailable: %s" % exc)
        except Exception as exc:  # 兜底，避免一个坏请求把服务器打挂
            _log("内部错误: %r" % (exc,))
            if is_notification:
                return None
            return self._error(req_id, INTERNAL_ERROR, "internal error: %s" % exc)

        if is_notification:
            return None
        return self._result(req_id, result)

    def _initialize(self, params):
        client = (params or {}).get("clientInfo") if isinstance(params, dict) else None
        if isinstance(client, dict) and client.get("name"):
            _log("客户端: %s %s" % (client.get("name"), client.get("version", "")))
        return {
            "protocolVersion": PROTOCOL_VERSION,
            "capabilities": {"tools": {"listChanged": False}},
            "serverInfo": SERVER_INFO,
        }

    def _tools_call(self, req_id, params):
        """tools/call：执行工具，执行结果（包括失败）用 content + isError 返回。"""
        if not isinstance(params, dict):
            return self._error(req_id, INVALID_PARAMS, "params 必须是 JSON 对象")
        name = params.get("name")
        if not isinstance(name, str) or not name:
            return self._error(req_id, INVALID_PARAMS, "缺少字符串参数 name")
        arguments = params.get("arguments")
        if arguments is None:
            arguments = {}
        if not isinstance(arguments, dict):
            return self._error(req_id, INVALID_PARAMS, "arguments 必须是 JSON 对象")
        args = arguments.get("args", "")
        if args is None:
            args = ""
        if not isinstance(args, str):
            args = str(args)

        result = self.manager.call(name, args)
        outcome = result.get("outcome")
        output = result.get("output") or ""
        return self._result(req_id, {
            "content": [{"type": "text", "text": output}],
            "isError": outcome != "ok",
        })


def _send(response):
    """把一条 JSON-RPC 响应写到 stdout，一行一条并立刻 flush。"""
    sys.stdout.write(json.dumps(response, ensure_ascii=True) + "\n")
    sys.stdout.flush()


def main(argv=None):
    parser = argparse.ArgumentParser(
        prog="python3 -m agent.mcp_stdio",
        description="zeroAOS 的 MCP stdio 服务器：一行一条 JSON-RPC 2.0，stdout 只输出协议。")
    parser.add_argument("--serial-host", default="127.0.0.1", help="zeroAOS 串口 TCP 地址")
    parser.add_argument("--serial-port", type=int, default=5621,
                        help="zeroAOS 串口 TCP 端口（默认 5621）")
    parser.add_argument("--allow-destructive", action="store_true",
                        help="允许调用 destructive / system 等级的工具（默认拒绝）")
    args = parser.parse_args(argv)

    manager = Manager(serial_host=args.serial_host, serial_port=args.serial_port,
                      allow_destructive=args.allow_destructive)
    server = McpServer(manager)
    _log("zeroAOS MCP stdio 服务器已启动（串口 %s:%d，破坏性工具: %s）" % (
        args.serial_host, args.serial_port,
        "允许" if args.allow_destructive else "拒绝"))

    try:
        while True:
            line = sys.stdin.readline()
            if not line:  # EOF：客户端关闭了管道
                break
            line = line.strip()
            if not line:
                continue
            try:
                message = json.loads(line)
            except json.JSONDecodeError as exc:
                _send({"jsonrpc": "2.0", "id": None,
                       "error": {"code": PARSE_ERROR, "message": "parse error: %s" % exc}})
                continue
            response = server.handle(message)
            if response is not None:
                _send(response)
    except KeyboardInterrupt:
        _log("收到 Ctrl-C，退出")
    finally:
        manager.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
