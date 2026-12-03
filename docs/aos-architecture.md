# zeroAOS 架构（AOS = 操作系统本身是 Agent）

> 对应 2026-11-29 的白板草图。核心判断有两条：
> 1. **顶层 Agent 是「人」的入口**：用户对它说明意图，它负责规划，并把「调度硬件 / 进一步优化」的指令下给系统
> 2. **第二层 Agent 就是操作系统本身**：调度、内存、驱动、资源优化都是它；它不是挂在 OS 旁边的服务

## 一、分层图（严格按白板草图的顺序）

主干是 **用户 → 应用程序 → 操作系统 → 硬件** 四层双向箭头；两个 Agent 在左侧接入：

```
                          ┌──────────┐
                          │   用户    │
                          └────┬─────┘
                自然语言/意图 │ 直接操作
   ┌──────────┐      ┌────────▼─────────┐
   │ 顶层 Agent │◄────►│     应用程序      │  Terminal / Settings / Preview / Player
   │（用户侧）  │      └────────┬─────────┘
   └──────────┘               │ 受控调用（权限/确认/审计）
   ┌──────────┐      ┌────────▼─────────┐
   │ 第二层 Agent│◄───►│     操作系统      │  ★ 第二层 Agent = 操作系统本身
   │（=操作系统）│      └────────┬─────────┘
   └──────────┘               │ 驱动/设备
                      ┌────────▼─────────┐
                      │      硬件         │
                      └──────────────────┘
```

- **顶层 Agent**：接在「用户 ↔ 应用程序」之间，把用户意图转成应用/系统可执行的动作；
- **第二层 Agent = 操作系统本身**：接在「应用程序 ↔ 操作系统」之间，负责调度、内存、I/O、驱动与优化；
- 应用程序是用户与 Agent 共同使用的能力与界面。

## 二、两层 Agent 的分工

| | 顶层 Agent | OS Agent（= 操作系统） |
|---|---|---|
| 位置 | 用户与应用之间（宿主机模型/会话） | 就是操作系统层 |
| 职责 | 理解用户意图、规划任务、解释结果、把指令转成系统可执行的动作 | 调度 CPU / 内存 / IO，管理驱动与设备，执行资源优化，汇报硬件状态 |
| 权限 | **不能直接碰硬件**；只能通过工具层（权限 / 确认 / 审计） | 是唯一能直接操作硬件的层 |
| 回答什么 | "用户想干什么、下一步做什么" | "硬件现在什么状态、资源怎么分、哪里可以优化" |

一句话：**顶层 Agent 负责"想"，OS Agent 负责"做和调度"**；应用程序是两者共同使用的能力与界面。

## 三、代码映射（v0.32）

| 层 | 代码 |
|---|---|
| 顶层 Agent（宿主） | `agent/` 下的 Python 脚本（模型循环、工具调用） |
| 顶层 Agent 进入内核的入口 | `bridge.c`（串口协议 v1）+ `agent_service.c`（应用登记 / 统一请求） |
| 应用程序 | `wm.c`（桌面/窗口；v0.31.1 起 Preview / Player 读 `demo.img` / `song.txt`；v0.32 起桌面第 5 个应用 **Browser**）、`term.c`（终端）、`settings.c`（设置） |
| **OS Agent** | **`os_agent.c`**：`report`（硬件/资源状态）、`optimize`（资源优化判断）、`policy`（阈值），`os_agent_tick()` 每秒做一次决策 |
| OS 原语 | `sched.c`、`pmm.c`（v0.30 起管理到 4GB - 1MB）、`heap.c`、`paging.c`（直接映射窗口仍 768MB）、`net.c`、`ata.c`、`persist.c`、`fs.c`（v0.31 最小文件系统，LBA 400..999；v0.31.1 加 `fs_seed_demo()`，v0.32 加 `home.html` / `about.html`）、`fscmd.c`、`browser.c`（v0.32 本地页面渲染） |
| 硬件驱动 | `gfx.c`、`keyboard.c`、`mouse.c`、`usb.c`、`pci.c`、`virtio_net.c` |
| 显示后端 | **`virtio_gpu.c`**：virtio-gpu 2D（legacy + modern virtio-pci），guest 后台缓冲 attach 成 GPU 资源，`TRANSFER_TO_HOST_2D` + `RESOURCE_FLUSH` 扫描输出；没有 virtio-gpu 时 `gfx.c` 回退 VBE LFB |
| 统一权限入口 | `tools.c`：`tools_invoke()` 是上层（含两层 Agent）改系统的唯一通道；v0.31.1 起工具共 20 个，含 `fs_list` / `fs_read` / `fs_write` / `fs_delete` / `fs_info` |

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
| OS Agent 自动执行优化（内存回收、调度配额、刷新率、设备电源） | ⬜ v0.33+ |
| 内存管理上限（PMM 到 4GB - 1MB） | ✅ v0.30（`pmm.c` 位图覆盖 4GB，`pmm_alloc_page()` 可拿 768MB 以上的页；直接映射窗口仍 768MB，`paging.c` 直接映射封顶，`pmm_alloc_low_page()` 给页表 / `P2V()` 用户） |
| 最小文件系统（flat namespace + 连续块分配） | ✅ v0.31（`fs.c` / `fs.h`：启动盘 LBA 400 起 600 扇区，32 inode / 594 数据块 ≈ 297KB；`fscmd.c` 提供 `ls` / `cat` / `write` / `rm` / `mkfs` / `fsinfo`；无子目录 / 权限 / 时间戳 / journal / fsck；审计日志尚未落盘） |
| 文件系统增强 + exec + App 读文件 | ✅ v0.31.1（`fs_seed_demo()` seeding `hello.bin` / `demo.img` / `song.txt`；5 个文件系统工具，工具 15 → 20；`exec <file>` 从文件系统读 flat binary 进 ring 3；Preview 第 1 张 / Player 第 1 首读文件；`gfx.c` GPU 模式镜像到 VBE LFB 修 UTM 黑屏） |
| Browser 应用（本地页面） | ✅ v0.32（`browser.c` / `.h`：`aos://home` / `aos://about` + `fs://name`，HTML 子集 h1/h2/p/li/a/br + 实体，78 列 / 最多 8 链接，URL 栏 + H/R + 键盘 + 鼠标；无网络 / TCP，无 CSS / JS；演示页 `home.html` / `about.html` 由 seeding 写入） |
| 鼠标移动花屏修复 | ✅ v0.32（不再做小矩形局部重绘，改为 `full_redraw()` 整屏重绘；脏矩形优化留 v0.32.1） |
| 内核内模型推理（顶层 Agent 真在 guest 里跑） | ⬜ 长期路线，见 `agent-design.md` |
| GPU 显示后端（virtio-gpu 2D） | ✅ v0.29（`virtio_gpu.c`：legacy + modern virtio-pci；后台缓冲 attach 成 GPU 资源，TRANSFER_TO_HOST_2D + RESOURCE_FLUSH；2D only，无 virgl / 3D；无 GPU 时回退 VBE LFB） |

## 六、和旧文档的关系

- 模型 / 工具 / 权限 / 路线图：[`agent-design.md`](agent-design.md)
- 桥接协议字段：[`agent-bridge-protocol.md`](agent-bridge-protocol.md)
- 持久化（设置 / 图标）：[`persistence-design.md`](persistence-design.md)
