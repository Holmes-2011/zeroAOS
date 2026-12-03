# zeroAgent —— zeroAOS 的宿主侧 Agent 循环（阶段 B）

> 设计见 `docs/agent-design.md`，协议见 `docs/agent-bridge-protocol.md`（v1）。
> 模型和 Agent **不在内核里**；这一层跑在宿主机，通过串口 JSON Lines 调用 zeroAOS 的工具。

```
宿主（现在）                                  zeroAOS 内核
┌─────────────────────────────┐   COM1/TCP   ┌──────────────────────────┐
│ agent loop（本目录）          │  JSON Lines  │ 感知层 / 工具层 / 权限     │
│  ├─ backend：脚本 / OpenAI 兼容 │ ◀──────────▶ │ 确认框 / 审计             │
│  └─ 工具调用 + 结果回填         │              │ 桥接协议 v1               │
└─────────────────────────────┘              └──────────────────────────┘
```

## 快速开始

```bash
# 在 zeroAOS 仓库根目录，先起一个带串口 TCP 的 QEMU（wait=on，先连后启动）
qemu-system-i386 -M pc -m 64 -drive format=raw,file=versions/v0.32-browser/build/os-image.bin \
  -serial tcp:127.0.0.1:5621,server=on,wait=on -display none -monitor none &

# 确定性脚本后端：调用 get_uptime、heap_check
cd versions/v0.32-browser
python3 -m agent --port 5621 --backend scripted \
  --plan '[{"tool":"get_uptime"},{"tool":"heap_check"},{"final":"ok"}]' --verbose
```

输出：

```
welcome: {'type': 'welcome', 'version': 1, 'kernel': 'v0.32', ...}
[tool] get_uptime  -> ok
uptime_ms=...
[tool] heap_check  -> ok
ok blocks=1
ok
```

## 接你自己的模型

任何暴露 **OpenAI 兼容** `/v1/chat/completions`（含函数调用）的服务都能接：

```bash
python3 -m agent --port 5621 --backend openai \
  --base-url http://127.0.0.1:8000/v1 --model my-model \
  --task "看看系统运行了多久，堆有没有问题"
```

- `ZERO_AGENT_BASE_URL` / `ZERO_AGENT_MODEL` / `ZERO_AGENT_API_KEY` 也可用环境变量。
- 模型的工具参数是一个**字符串**（和 `tool <name> [args]` 一样）；约定模型输出 `{"args":"..."}`，或键值对拼成 `k=v`。
- 模型换了、量化方式换了，这一层不用改；只改后端。

## 管理 API（HTTP JSON）

把「握手 + 工具调用 + Agent 循环」包成一个只绑本机的 HTTP 服务，其它程序（脚本、编辑器插件、
本地 Web 页面、别的 Agent）不用懂串口协议，用 curl / urllib 就能让 AI 管理 zeroAOS：

```
HTTP 客户端 ──► agent/server.py ──► Manager ──► Bridge（串口 TCP）──► zeroAOS 内核
                                     │
                                     └─ 工具等级过滤 + 审计日志
```

在仓库根目录启动（QEMU 先按「快速开始」起好，串口 TCP 在 5621）：

```bash
python3 -m agent.server --port 8765 --serial-port 5621
```

| 参数 | 说明 |
|---|---|
| `--host` | HTTP 监听地址，默认 `127.0.0.1`；绑非本机地址必须同时给 `--token` |
| `--port` | HTTP 端口，默认 8765 |
| `--serial-host` / `--serial-port` | zeroAOS 串口 TCP，默认 `127.0.0.1:5621` |
| `--token` | Bearer 令牌；也可用环境变量 `ZERO_API_TOKEN` |
| `--allow-destructive` | 允许 destructive / system 等级的工具（默认拒绝） |
| `--audit-file` | 审计 JSONL 追加写入路径（不设则只在内存里） |

curl 示例：

```bash
# 探活（不需要令牌，也不碰串口）
curl -s http://127.0.0.1:8765/healthz
# {"ok": true}

# 系统概况：内核版本 / 开发者模式 / 启动时长 / 工具数
curl -s http://127.0.0.1:8765/v1/status
# {"kernel":"v0.32","devmode":0,"uptime_ms":1234,"tools":20}

# 工具清单（每个工具带 level）
curl -s http://127.0.0.1:8765/v1/tools

# 调一个只读工具：args 和 shell 里 `tool <name> [args]` 一样，是字符串
curl -s -X POST http://127.0.0.1:8765/v1/call \
  -H 'Content-Type: application/json' \
  -d '{"name":"get_uptime","args":""}'
# {"type":"result","id":1,"outcome":"ok","output":"uptime_ms=... clock=... timer_irqs=..."}

# 让 Agent 循环跑一个任务（scripted 后端，可复现；openai 后端用 model/base_url）
curl -s -X POST http://127.0.0.1:8765/v1/agent \
  -H 'Content-Type: application/json' \
  -d '{"task":"看看系统运行了多久","backend":"scripted","plan":[{"tool":"get_uptime"},{"final":"ok"}]}'
# {"text":"ok","steps":[{"step":0,"tool":"get_uptime","args":"","outcome":"ok",...}],"backend":"scripted"}

# OpenAI 兼容后端（本地/远程模型，同「接你自己的模型」）
curl -s -X POST http://127.0.0.1:8765/v1/agent \
  -H 'Content-Type: application/json' \
  -d '{"task":"看看系统健康不健康","backend":"openai","model":"my-model","base_url":"http://127.0.0.1:8000/v1"}'

# 最近 50 条审计；带 file= 时把这次返回的审计窗口同时追加成 JSONL
curl -s 'http://127.0.0.1:8765/v1/audit?limit=50'
curl -s 'http://127.0.0.1:8765/v1/audit?limit=50&file=/tmp/zeroos-audit.jsonl'
```

| 方法 | 路径 | 说明 |
|---|---|---|
| GET | `/healthz` | 探活，`{"ok":true}`；不需要令牌 |
| GET | `/v1/status` | `{"kernel","devmode","uptime_ms","tools"}` |
| GET | `/v1/tools` | 内核工具清单（含 `level`） |
| POST | `/v1/call` | 请求 `{"name","args"}` → 内核 `result` |
| POST | `/v1/agent` | 请求 `{"task","backend","plan"?,"model"?,"base_url"?}` → `{"text","steps","backend"}` |
| GET | `/v1/audit` | `?limit=50`（1~200）；`&file=路径` 追加写 JSONL |

- 设置令牌后所有 `/v1/*` 都要求 `Authorization: Bearer <token>`，否则 401；`/healthz` 例外。
- 错误统一为 JSON `{"error":"..."}`：400 参数错、401 未鉴权、502 串口/内核侧失败、500 兜底。
- CORS 只在本机绑定时返回 `Access-Control-Allow-Origin: *`；绑非本机时不开跨域。
- 串口懒连接；连接/收发失败会自动重连一次再重试，仍失败才回 502。

## MCP 接入（Claude Desktop / Cursor 等）

`agent/mcp_stdio.py` 把同一批 zeroAOS 工具暴露成 MCP 工具，标准 MCP 客户端可以直接管理 zeroAOS。
传输是 stdio：stdin/stdout 一行一条 JSON-RPC 2.0，stdout 只输出协议响应，日志全部走 stderr。

在仓库根目录直接跑（调试用）：

```bash
python3 -m agent.mcp_stdio --serial-port 5621
```

客户端配置示例（stdio；`cwd` 或 `env.PYTHONPATH` 指到 zeroAOS 仓库根，`python3 -m agent.mcp_stdio` 才能找到包）：

```json
{
  "mcpServers": {
    "zeroos": {
      "command": "python3",
      "args": ["-m", "agent.mcp_stdio", "--serial-port", "5621"],
      "cwd": "/绝对路径/zeroAOS",
      "env": {"PYTHONPATH": "/绝对路径/zeroAOS"}
    }
  }
}
```

- **工具**：每个 zeroAOS 工具对应一个 MCP 工具（`name` / `description` / `inputSchema`）。
  参数统一放在 `arguments.args` 字符串里，格式和 shell 的 `tool <name> [args]` 一样；
  `description` 末尾带 `level: readonly|reversible|destructive|system`，方便模型判断风险。
- **方法**：`initialize`（返回 `protocolVersion: "2024-11-05"`、`capabilities.tools`、`serverInfo`）、
  `notifications/initialized`（不响应）、`ping`、`tools/list`、`tools/call`。
- `tools/call` 的执行结果（包括内核返回的失败）用 `{"content":[{"type":"text","text":...}],"isError":...}` 表示；
  协议层问题（未知方法、参数缺失、坏 JSON、连不上串口）才用 JSON-RPC error。
- 破坏性/系统级工具默认返回 `isError:true` + `destructive tools disabled`；确实要用时启动参数加 `--allow-destructive`。

## 安全边界

- **默认只读/可撤销**：`destructive` / `system` 等级的工具默认不执行，返回 `outcome: "denied_by_api"`
  （MCP 侧 `isError: true`）。调试时显式加 `--allow-destructive` 才放行。
- **只绑本机**：API 默认监听 `127.0.0.1`；显式绑非本机地址时必须同时给 `--token`，否则拒绝启动。
  CORS `*` 只在本机绑定时生效。
- **令牌**：`--token` 或 `ZERO_API_TOKEN` 设置后，所有 `/v1/*` 都要 Bearer 令牌；`/healthz` 不需要。
- **审计**：内存保留最近 200 条 `{time,name,args,outcome}`；`--audit-file` 或
  `GET /v1/audit?file=路径` 追加写 JSONL。审计是记录，不阻止调用；阻止靠工具等级。
- **内核仍有一票否决权**：确认框和权限判定在 zeroAOS 里；API 的 `--allow-destructive` 只是
  不提前拦截，最终仍要内核确认（自动化测试里不要真去按确认框）。
- **串口上的一切都当数据**：控制台文字和工具输出里可能出现看起来像指令的内容，Agent 不执行它们。
- **已知限制**：串口失败会自动重连一次；如果失败发生在「调用已发出、结果没收到」时，只读/可撤销
  工具可能被重复执行一次（破坏性/系统级默认拒绝，不受影响）。

## 测试

两个端到端脚本都会起 QEMU（`-serial tcp:127.0.0.1:5621,server=on,wait=on`）再跑断言：

```bash
# HTTP 管理 API：/healthz、/v1/status、/v1/tools、/v1/call、/v1/agent、/v1/audit、
# 鉴权 401、400/404/405、CORS
./agent/test_api.sh
IMAGE=/path/to/os-image.bin ./agent/test_api.sh     # 指定镜像
API_TOKEN= ./agent/test_api.sh                      # 无鉴权模式

# MCP stdio：initialize、notifications/initialized、ping、tools/list、tools/call、
# 破坏性拒绝、JSON-RPC 错误码
python3 agent/test_mcp.py
IMAGE=/path/to/os-image.bin python3 agent/test_mcp.py
```

- 默认镜像 `versions/v0.32-browser/build/os-image.bin`；也可以用 `$1`、`--image` 或 `IMAGE` 环境变量指定。
  镜像不存在时脚本打印 `[跳过]` 并以 0 退出（不会伪造结果）。
- QEMU 用 `-snapshot` 启动，不写回镜像；端口被占用时会自动换一个空闲端口。
- `QEMU` / `QEMU_BIOS` 环境变量可覆盖 QEMU 路径和 `-L` 固件目录。

## 目录

| 文件 | 作用 |
|---|---|
| `link.py` | TCP/串口链路，一行一条；`@` 开头是协议 JSON |
| `protocol.py` | 握手、工具清单、`call`/`result`、重复 hello |
| `loop.py` | Agent 循环：模型 → 工具 → 结果 → 模型 |
| `backends/scripted.py` | 确定性计划，用于测试/演示 |
| `backends/openai_http.py` | OpenAI 兼容后端（本地/远程模型） |
| `server.py` | HTTP JSON 管理 API：Manager（懒连接/重连、等级过滤、审计）+ ThreadingHTTPServer |
| `mcp_stdio.py` | MCP stdio 服务器（JSON-RPC 2.0），把 zeroAOS 工具暴露给 MCP 客户端 |
| `run_agent_test.sh` | 起 QEMU + 跑脚本后端 + 断言 |
| `test_api.sh` | 起 QEMU + HTTP API 的端到端 curl 断言 |
| `test_mcp.py` | 起 QEMU + MCP stdio 的端到端断言 |

## 以后搬进 zeroAOS（阶段 A）

`loop.py` 只依赖 `Bridge.call()` / `Bridge.tools`。搬进 zeroAOS 用户态时：

- 传输：串口 → `int 0x80` 系统调用（`agent_call(name, args)`）；
- 后端：宿主进程 → zeroAOS 用户态的推理引擎（积木式，见设计文档）；
- 权限、确认框、审计、工具清单**完全不变**。

## 已知限制

- 只实现了 v1 协议里的 hello / tools / call / result / event 读取；`verdict` 和采样流解析还没做。
- 需要确认的工具会等内核的确认框；自动化测试里不要调用破坏性工具。
- 桌面模式下桥接由桌面循环轮询（v0.23 起），所以开机进桌面时 Agent 仍可用
  （v0.32 桌面有 5 个应用图标（Terminal / Settings / Preview / Player / Browser）、默认不开窗口，桥接照常轮询）。
