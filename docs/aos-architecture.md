# zeroAOS 架构（AOS = 操作系统本身是 Agent）

> 对应 2026-11-29 的白板草图。核心判断有两条：
> 1. **顶层 Agent 是「人」的入口**：用户对它说明意图，它负责规划，并把「调度硬件 / 进一步优化」的指令下给系统
> 2. **第二层 Agent 就是操作系统本身**：调度、内存、驱动、资源优化都是它；它不是挂在 OS 旁边的服务

## 一、分层图

```
                        ┌──────────────────┐
                        │       用户        │
                        └────────┬─────────┘
                    自然语言 / 意图陈述 │（也可以直接点应用）
                        ┌────────▼─────────┐
                        │   顶层 Agent      │   理解意图、拆任务、决定"让系统做什么"
                        │ （用户侧模型）     │   可查询硬件信息、下达调度/优化指令
                        └────────┬─────────┘
                指令 / 查询（串口协议 v1、工具层）
                        ┌────────▼─────────┐
                        │     应用程序      │   能力与界面：Terminal / Settings / 以后的 Files
                        │   （App 层）      │   用户直接操作它们；Agent 也可以调它们暴露的能力
                        └────────┬─────────┘
                系统调用 / 内核接口
                        ┌────────▼─────────┐
                        │  OS Agent         │   ★ 第二层 Agent = 操作系统本身
                        │（内核：调度/内存/  │   汇报硬件、执行资源调度与优化
                        │  IO/驱动/存储）    │
                        └────────┬─────────┘
                        ┌────────▼─────────┐
                        │       硬件        │
                        │ 帧缓冲/键盘/鼠标/ │
                        │ ATA/网卡/USB/串口 │
                        └──────────────────┘
```

## 二、两层 Agent 的分工

| | 顶层 Agent | OS Agent（= 操作系统） |
|---|---|---|
| 位置 | 用户侧（宿主机模型 / 会话） | 内核里 |
| 职责 | 理解用户意图、规划任务、解释结果、把指令转成系统可执行的动作 | 调度 CPU / 内存 / IO，管理驱动与设备，执行资源优化，汇报硬件状态 |
| 权限 | **不能直接碰硬件**；只能通过工具层（权限 / 确认 / 审计） | 是唯一能直接操作硬件的层 |
| 回答什么 | "用户想干什么、下一步做什么" | "硬件现在什么状态、资源怎么分、哪里可以优化" |

一句话：**顶层 Agent 负责"想"，OS Agent 负责"做和调度"**；应用程序是两者共同使用的能力与界面。

## 三、代码映射（v0.28）

| 层 | 代码 |
|---|---|
| 顶层 Agent（宿主） | `agent/` 下的 Python 脚本（模型循环、工具调用） |
| 顶层 Agent 进入内核的入口 | `bridge.c`（串口协议 v1）+ `agent_service.c`（应用登记 / 统一请求） |
| 应用程序 | `wm.c`（桌面/窗口）、`term.c`（终端）、`settings.c`（设置） |
| **OS Agent** | **`os_agent.c`**：`report`（硬件/资源状态）、`optimize`（资源优化判断）、`policy`（阈值），`os_agent_tick()` 每秒做一次决策 |
| OS 原语 | `sched.c`、`pmm.c`、`heap.c`、`paging.c`、`net.c`、`ata.c`、`persist.c` |
| 硬件驱动 | `gfx.c`、`keyboard.c`、`mouse.c`、`usb.c`、`pci.c`、`virtio_net.c` |
| 统一权限入口 | `tools.c`：`tools_invoke()` 是上层（含两层 Agent）改系统的唯一通道 |

## 四、接口

| 接口 | 用途 |
|---|---|
| `os_agent_directive("report"/"optimize"/"policy", out)` | 顶层 Agent / 用户查询硬件、请求优化判断 |
| `os_agent_tick()` | OS Agent 自己每秒看一次资源状态，记录需要优化的时机 |
| 工具 `os_agent`（`tools_invoke`） | 顶层 Agent 调 OS Agent 的标准方式（权限 / 审计统一） |
| `agent_register_app` / `agent_request` | 应用 → 顶层 Agent → OS 的受控请求通道（v0.28 骨架） |
| `tools_invoke(tool, args, caller, out)` | 任何 Agent 修改系统的唯一入口 |

命令行可观察：
```
zeroAOS> aos report
os_agent report: uptime_ms=... free_pages=... total_pages=... heap_used=... disks=...

zeroAOS> tool os_agent optimize
os_agent optimize: free_pages=... heap_used_pct=... advice=none
```

## 五、实现状态

| 能力 | 状态 |
|---|---|
| 顶层 Agent ⇄ 内核：协议 v1 + 工具层 + 权限/确认/审计 | ✅ 已有 |
| 应用登记到 Agent、经 Agent 请求（`agent_request`） | 🟡 v0.28 骨架 |
| **OS Agent：汇报硬件 / 资源状态** | ✅ v0.28（`aos report`、工具 `os_agent`） |
| **OS Agent：优化判断（阈值/建议）** | 🟡 v0.28（判断 + 建议；真正的回收/调频/配额动作后续做） |
| OS Agent 自动执行优化（内存回收、调度配额、刷新率、设备电源） | ⬜ v0.29+ |
| 内核内模型推理（顶层 Agent 真在 guest 里跑） | ⬜ 长期路线，见 `agent-design.md` |
| GPU 显示后端（virtio-gpu） | ⬜ 显示后端接口先留好，驱动后续做 |

## 六、和旧文档的关系

- 模型 / 工具 / 权限 / 路线图：[`agent-design.md`](agent-design.md)
- 桥接协议字段：[`agent-bridge-protocol.md`](agent-bridge-protocol.md)
- 持久化（设置 / 图标）：[`persistence-design.md`](persistence-design.md)
