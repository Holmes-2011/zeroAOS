# v0.24 测试记录

## 本版内容

1. **终端-first 图形界面**：`term.c` + `console_set_sink()` + `shell_exec_line()`；桌面里一个 Terminal 窗口。
2. **管理 API**：`agent/server.py`（HTTP JSON）+ `agent/mcp_stdio.py`（MCP stdio）。

## 测试结果

| 测试项 | 结果 |
|---|---|
| `-M pc` 内核全套（默认构建） | ✅ **166/166** |
| GUI：开机直接进桌面 | ✅ |
| GUI：ESC 不再退回文本模式 | ✅ |
| GUI：Exit 关机 | ✅ |
| GUI：`ESC` 回文本模式 | ✅ |
| GUI：终端底色 + 文字渲染 | ✅ |
| 内核 UDP API（status/tools/call） | ✅ 手工验证 |
| 终端 `api status`（GUI 内输入） | ✅ 串口回显 JSON |
| 拖动合成帧（拖动中截图：新位置有窗口、旧位置已还原） | ✅ |
| 管理 API（18 项） | ✅ **18/18** |
| MCP stdio（14 项） | ✅ **14/14** |

### 复现命令

```bash
# 内核
cd versions/v0.24-api && make && ./test-boot.sh

# 管理 API（会自己起 QEMU + HTTP 服务）
cd ../.. && IMAGE=versions/v0.24-api/build/os-image.bin ./agent/test_api.sh

# MCP
IMAGE=versions/v0.24-api/build/os-image.bin python3 agent/test_mcp.py

# GUI（先 build AUTO_DESKTOP=1 的镜像）
cd versions/v0.24-api
rm -rf build && make AUTO_DESKTOP=1
GUI_IMAGE=build/os-image.bin ./test-gui.sh
```

## 实现要点

| 模块 | 做法 |
|---|---|
| 终端输出 | `console_set_sink(term_putc)` 拦截；串口仍写，测试/协议不受影响 |
| 终端输入 | 桌面键盘事件 → 行编辑 → `shell_exec_line()` |
| 重绘 | 终端按脏行重绘，只 `gfx_present` 变化的那几行 |
| API 安全 | 默认绑 127.0.0.1、Bearer token、destructive/system 默认拒绝、审计日志 |
| MCP | JSON-RPC 2.0，stdio，`tools/list` + `tools/call` |

## 已知限制

- 终端 94×32 定长、单色、无回看/复制粘贴，不是 xterm。
- MCP 只有 tools，没有 resources/prompts。
- 桌面模式下确认框不可见，破坏性工具暂不在桌面用。
- UTM 的串口没暴露成 TCP，API/MCP 目前连本地 QEMU 的 `-serial tcp:`。
