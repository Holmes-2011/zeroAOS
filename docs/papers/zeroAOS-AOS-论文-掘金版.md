# AOS：以操作系统为智能体的操作系统架构设计与实现

**作者**：Holmes-2011（Zero Singularity）¹　**通讯作者**：待补充
**单位**：¹ 待补充　**日期**：2026-11-29

---

## 摘要

大语言模型（LLM）智能体正在改变人与计算机的交互方式，但当前绝大多数智能体都作为**应用层外挂**存在：它们通过截图、API 或命令行与操作系统交互，既看不到系统内部真实的资源状态，也无法在调度、内存、I/O、设备层面做细粒度优化。本文提出 **AOS（Agentic Operating System）**：一种**操作系统本身即智能体**的分层架构。AOS 的主干顺序是 **用户 → 应用程序 → 操作系统 → 硬件**，其中**操作系统本身就是第二层 Agent（OS Agent）**，用户侧还有一个**顶层 Agent** 接入用户与应用程序之间；顶层 Agent 负责理解用户意图与任务规划，OS Agent 负责资源调度、硬件管理与系统优化，两者通过受控接口协作，应用程序则是双方共同使用的能力与界面。为验证该架构，本文在 32 位 x86 裸机环境上实现了原型系统 **zeroAOS**：它包含自研内核、图形桌面与四个基础应用（终端、设置、预览、播放器）、工具权限层（四级权限、物理确认框、审计日志）、宿主 Agent 桥接协议，以及可查询/可优化硬件资源的 OS Agent 模块。自动化测试覆盖六种 QEMU 机器/内存配置共 186 项检查，并完成桌面、设置、持久化等专项测试。实验表明，AOS 的两层 Agent 结构在保持"人类最终控制权"的前提下，为操作系统级的智能调度与优化提供了可实现的工程路径。本文的定位是这一架构可行性的**最小工程证明**，而非完整实现：意图理解由宿主侧 LLM 承担，内核内的 OS Agent 目前以资源观测与优化建议为主，调度与回收等闭环动作尚未实现。

**关键词**：智能操作系统；LLM 智能体；操作系统架构；人机交互；权限与审计；zeroAOS

**Abstract.** Large language model (LLM) agents are changing how people interact with computers, yet most of them remain external add-ons: they drive applications through screenshots, APIs or shells, with little visibility into the operating system's internal state and almost no ability to schedule or optimize resources. This paper proposes **AOS (Agentic Operating System)**, a layered architecture in which **the operating system itself is an agent**. AOS is organized as a vertical chain **user → applications → operating system → hardware**, where **the operating system itself is the second-layer agent (OS agent)** and a **top-level agent** attaches between the user and applications. The top-level agent understands user intent and plans tasks; the OS agent (the OS itself) schedules resources, manages hardware and performs optimization; applications provide the shared capabilities and interfaces. Both agents interact only through a single controlled entry (the tool layer), preserving least privilege, human-in-the-loop confirmation and auditability. We implement a bare-metal prototype, **zeroAOS**, on 32-bit x86: a self-contained kernel, a graphical desktop with four basic applications (Terminal, Settings, Preview, Player), a four-level tool permission system with kernel-drawn confirmation dialogs and an audit ring, a serial bridge for host-side agents, persistent settings/icon storage, and an OS-agent module that reports and reasons about hardware resources. Automated tests cover 186 checks across six QEMU machine/memory/CPU configurations, and dedicated suites validate the desktop, settings, persistence and basic applications. The prototype shows that the two-layer agent architecture is implementable while keeping ultimate control in human hands, and it offers a concrete engineering path toward operating systems that can be instructed, explained and optimized in natural language. The prototype is best read as a *minimum engineering proof* of the architecture's feasibility rather than a complete realization: intent understanding is performed by a host-side LLM, and the in-kernel OS agent currently observes and advises instead of executing closed-loop actions such as page reclaim or re-scheduling.

**Keywords:** agentic operating system; LLM agents; OS architecture; human–computer interaction; permission and audit; zeroAOS

---

## 1 引言

操作系统是人与硬件之间的抽象层。自 UNIX 以来，操作系统主要通过**命令、系统调用与图形界面**把硬件能力暴露给人和程序 [1,2]。人要学会使用工具，程序要针对接口编程。大语言模型出现后，这一格局出现新的可能：模型可以直接理解自然语言意图，并调用工具完成多步任务 [3,4]。然而，现有智能体与操作系统的结合方式仍停留在"外部操作者"层面：

1. **应用层智能体**：如 OS-Copilot/FRIDAY [5]、Claude Computer Use [6] 等，靠截图、点击、命令行驱动应用，系统内部状态对它们不透明；
2. **智能体运行时**：如 AIOS [7] 把 LLM 服务、上下文、内存管理抽象成"智能体操作系统内核"，但其管理对象是**智能体进程**，而不是**硬件与操作系统资源**；
3. **把模型塞进应用**：如操作系统内置助手，通常只提供问答/文档能力，无法参与调度、内存、I/O 与设备管理。

本文的核心观点是：**智能体不应只是操作系统之上的一个应用，操作系统本身就应当成为智能体**。用户向"顶层 Agent"陈述意图（例如"把系统调到更省电、但保证终端流畅"），顶层 Agent 负责把意图翻译成对系统的指令；而真正执行调度/优化/硬件管理的，是**操作系统这个第二层 Agent**——它掌握系统全貌，能做出应用层智能体做不到的资源级决策。

本文的贡献如下：

1. **提出 AOS 双层 Agent 架构**：顶层 Agent（用户侧）+ OS Agent（操作系统本身），明确两层职责、接口与"人类最终控制"原则；
2. **实现原型 zeroAOS**：在 32 位 x86 裸机上实现完整内核、图形桌面、四个基础应用、工具权限层、宿主桥接、持久化存储与 OS Agent 模块；
3. **给出安全机制**：以 `tools_invoke()` 为唯一受控入口，四级权限、内核绘制且只认物理键盘的确认框、审计日志、开发者模式，保证"Agent 可以申请，但不能伪造人类同意"；
4. **完成系统化评估**：六种 QEMU 配置 186 项自动化检查、GUI/持久化/管理 API/MCP 测试，以及若干性能优化实测。

在展开设计之前，需要先界定主张与验证的边界。AOS 主张的是架构方向——操作系统本身承担 Agent 职责；zeroAOS 验证的是这一方向上的一条最小工程路径：内核内的 OS Agent 负责资源观测与策略判断，意图理解由宿主侧 LLM 经受控桥接完成。把 LLM 直接放进内核是长期路线，不在本文的验证范围之内。

---

## 2 相关工作

### 2.1 操作系统抽象与保护

UNIX 以"一切皆文件"与进程抽象奠定了现代操作系统的基础 [1]；微内核与 exokernel 讨论了机制与策略分离、最小化内核接口 [8,9]。保护机制方面，Saltzer 与 Schroeder 提出的最小权限、完全仲裁等原则 [10] 仍是本文权限设计的依据；Lampson 关于系统设计"提示"的论述 [2] 提醒我们：好的抽象应当让常见操作简单、让错误难以发生。AOS 继承"机制在内核、策略可协商"的思想，把"策略"的一部分交给 Agent，把"最终否决权"保留给人和内核。

### 2.2 LLM 智能体与工具调用

ReAct [3] 把推理与行动交错进行；Toolformer [4] 让模型学习调用外部工具；MemGPT [11] 把 LLM 的上下文管理类比为"操作系统管理内存"；Generative Agents [12] 展示了多智能体的社会行为；Voyager [13] 在开放世界中持续学习技能。这些工作说明"模型 + 工具 + 记忆"是智能体的基本构件，但都假设操作系统是外部环境，而非智能体本身。

### 2.3 面向计算机的智能体

OS-Copilot/FRIDAY [5] 面向通用计算机任务，能操作浏览器、终端、文件与第三方应用，在 GAIA 基准上取得显著提升；Claude Computer Use [6] 通过视觉+动作接口控制计算机；AutoGPT 类项目 [14] 以循环方式自主分解任务。这些系统的共同点是**从外部观察并操作 GUI**，受限于屏幕分辨率、延迟与不可见状态。AOS 试图把 Agent 放进系统内部：OS Agent 直接读取调度器、内存、设备状态，并以系统调用/驱动级动作执行优化。

### 2.4 与代表性系统的对比

| 系统 | Agent 位置 | 管理对象 | 能否操作系统资源 | 安全机制 |
|---|---|---|---|---|
| OS-Copilot / FRIDAY [5] | 应用层 | GUI/应用 | 间接（模拟操作） | 依赖宿主 OS |
| Claude Computer Use [6] | 应用层 | 屏幕/鼠标键盘 | 间接 | 依赖宿主 OS |
| AIOS [7] | 智能体内核 | LLM 请求/上下文 | 否（运行在传统 OS 上） | 访问控制（智能体级） |
| **AOS（本文）** | **操作系统本身 + 用户侧** | **CPU/内存/IO/设备** | **是（内核级）** | **工具层权限/确认/审计** |

### 2.4 "智能体操作系统"

AIOS [7] 提出把 LLM 服务从智能体应用中隔离到内核，提供调度、上下文、内存、存储与访问控制等服务，显著提升多智能体并发效率；但其"内核"运行在传统操作系统之上，管理的是 LLM 请求与智能体进程，不直接管理硬件。AOS 与其互补：AIOS 关注"智能体如何高效共享模型资源"，AOS 关注"操作系统如何作为智能体管理硬件并接受人类指令"。

---

## 3 AOS 架构

### 3.1 分层模型

AOS 的层次顺序严格按图 1：**用户 → 应用程序 → 操作系统 → 硬件**，四层之间是双向箭头；
两个 Agent 在左侧接入这条主干：

- **顶层 Agent** 连接「用户」与「应用程序」：接收用户的自然语言意图，转成应用/系统可执行的动作；
- **第二层 Agent 就是操作系统本身（OS Agent）**：连接「应用程序」与「操作系统」，
  负责调度、内存、I/O、驱动与资源优化；
- 应用程序仍是用户与 Agent 共同使用的能力与界面层。

![图 1　AOS 分层：用户 → 应用程序 → 操作系统（本身即第二层 Agent）→ 硬件；顶层 Agent 与 OS Agent 在左侧接入](https://cdn.jsdelivr.net/gh/Holmes-2011/zeroAOS@main/docs/papers/fig-architecture.png)

**图 1　AOS 分层（顺序与白板草图一致：用户 / 应用程序 / 操作系统 / 硬件；左侧两个 Agent）**

### 3.2 两层 Agent 的职责划分

| 维度 | 顶层 Agent | 第二层 Agent（OS Agent = 操作系统本身） |
|---|---|---|
| 位置 | 用户与应用之间（宿主机模型/会话） | 就是「操作系统」这一层 |
| 输入 | 用户自然语言、上下文、应用状态 | 资源计数器、调度器状态、设备状态、上层指令 |
| 输出 | 任务计划、系统指令、解释 | 调度/内存/IO/设备动作、状态报告、优化建议 |
| 权限 | 不能直接访问硬件；只能经受控入口 | 唯一能直接操作硬件的层 |
| 失败影响 | 任务失败，可重试/回滚 | 系统级影响，需要审计与保护 |

形式化地，AOS 可表示为六元组 \( \mathcal{A} = (U, A, O, H, T, \Pi) \)：
用户 \(U\)、应用程序集合 \(A\)、**OS Agent \(O\)（即操作系统本身）**、硬件 \(H\)、
顶层 Agent \(T\)、受控入口策略 \(\Pi\)。主干顺序是 \(U \to A \to O \to H\)，两条 Agent 回路为：

- **意图回路**：\(U \to T \to \Pi \to A/O \to H\)，用户意图经顶层 Agent 翻译为受控动作；
- **观察回路**：\(H \to O \to \Pi \to T \to U\)，OS Agent 采集硬件/资源状态，经顶层 Agent 解释给用户。

两条回路都**不绕过 \(\Pi\)**：所有会改变系统状态的动作必须经过唯一的受控入口。

### 3.3 设计原则

1. **单一受控入口**：任何 Agent（顶层或应用）都不能直接写硬件/改内核状态，只能调用受控工具；
2. **最小权限与分级授权**：工具按只读、可撤销、破坏性、系统级四级授权，默认模式与开发者模式策略不同；
3. **人类最终控制**：破坏性/系统级操作必须由人通过物理键盘确认，Agent 不能代替人确认；
4. **可解释与可审计**：每次调用记录调用者、工具、参数、结果、模式，形成审计日志；
5. **OS 提供真实状态**：OS Agent 直接读取计数器与资源状态，不依赖截图或猜测。

---

## 4 系统实现：zeroAOS

### 4.1 总体实现

zeroAOS 是一个 32 位 x86 裸机操作系统原型，使用 C 与 NASM 编写，不依赖任何宿主运行时。系统从 BIOS 启动，进入保护模式后由自研内核接管：分页（高半区内核 + 物理内存直接映射）、物理页分配、内核堆、中断/异常、PIT 时钟、PS/2 键鼠、USB、virtio-net（ARP/IPv4/ICMP/UDP/DNS）、ATA PIO 读写、VBE 1024×768×32 图形、窗口管理器、命令行与四个图形应用。

### 4.2 内核与硬件层

- **引导**：16 位实模式读盘、E820 内存地图、A20、进入保护模式，把内核搬到 1MB；
- **内存**：位图管理 4KB 物理页；内核高半区映射；按需分页区；`kmalloc/kfree`；
- **调度**：100Hz PIT，环形 3 用户态任务，支持 `run/jobs/kill`，缺页任务可被回收；
- **存储**：ATA PIO 读 + 写 + FLUSH CACHE；启动盘 LBA 1000 保留扇区用于持久化；
- **图形**：VBE 线性帧缓冲，双缓冲合成，图标/壁纸缓存与 4×4 超采样抗锯齿；
- **网络**：virtio-net 驱动 + 最小协议栈（ARP/IPv4/ICMP/UDP/DNS），可被宿主 API/MCP 调用。

### 4.3 工具层与安全机制

工具层是 AOS 的"受控入口"（图 2）。每个工具登记名称、说明、参数、权限等级与执行函数；调用统一走 `tools_invoke(name, args, caller, out)`：

```
tools_invoke(tool, args, caller):
    if tool 未知: return UNKNOWN
    if level(tool) == SYSTEM and not devmode: return DENIED_POLICY
    if needs_confirm(tool):                       # DESTRUCTIVE / SYSTEM
        answer = kernel_confirm_dialog()          # 内核绘制，只认物理键盘
        if answer != YES: return DENIED_USER
    outcome = tool.run(args)                      # 真正执行
    audit_log(tool, args, caller, level, outcome, devmode)
    return outcome
```

![图 2　工具调用的统一受控流程（tools_invoke）](https://cdn.jsdelivr.net/gh/Holmes-2011/zeroAOS@main/docs/papers/fig-tools-flow.png)

**图 2　工具调用的统一受控流程**

审计环形缓冲记录最近 64 条调用（工具名、调用者、参数前缀、结果、模式），`audit` 命令可查。确认框由内核绘制，只读取物理键盘的 y/n，且弹框前清空键盘缓冲，避免"预输入 y"攻击。开发者模式打开也需要确认，关闭立即生效。

### 4.4 顶层 Agent 接入

宿主侧 Agent（Python 脚本）通过 COM1 上的桥接协议 v1 与内核通信：`hello` 握手、`call` 调用工具、`result` 返回结果、`event` 推送事件。内核端的 `agent_service.c` 为应用提供登记与统一请求入口；命令行 `agent` 可观察分层、登记的应用与请求计数。由此，无论是宿主模型还是内核内应用，改变系统的路径都收敛到工具层。

### 4.5 OS Agent（操作系统作为第二层 Agent）

`os_agent.c` 实现 OS Agent 的核心能力：

- **`report`**：汇报运行时长、空闲物理页、总页数、堆已用/映射字节、磁盘数；
- **`optimize`**：读取资源快照，按阈值判断内存压力（空闲页 < 256）与堆压力（使用率 > 80%），给出优化建议并记录决策；
- **`policy`**：输出当前策略阈值与决策周期；
- **`os_agent_tick()`**：主循环每秒执行一次资源观察，记录需要优化的时机。

OS Agent 同时以工具 `os_agent` 暴露给顶层 Agent，调用同样经过权限与审计。例如：

```
zeroAOS> aos report
os_agent report: uptime_ms=2832 free_pages=7780 total_pages=7792 heap_used=0 heap_mapped=4096 disks=1

zeroAOS> tool os_agent optimize
os_agent optimize: free_pages=7780 heap_used_pct=0 advice=none
```

### 4.6 应用层

![图 3　zeroAOS 桌面：四个基础应用 + 时钟控件 + 任务栏](https://cdn.jsdelivr.net/gh/Holmes-2011/zeroAOS@main/docs/papers/fig-desktop.png)



当前 zeroAOS 提供四个基础应用，作为"人与 Agent 共用的能力与界面"：

| 应用 | 能力 | 说明 |
|---|---|---|
| Terminal | 命令行、运行工具、查看状态 | 所有内核命令的图形入口 |
| Settings | 主题/开发者/API/控件四页签、12 个设置键、键盘导航 | 修改即落盘（LBA 1000） |
| Preview | 内置图片查看（日落/山景/抽象），左右翻页 | 演示应用层"能力"如何被 Agent/人共用 |
| Player | PC 扬声器旋律播放器（3 首内置曲目，播放/暂停/切歌） | 不依赖声卡，验证硬件抽象的最小闭环 |

![图 4　Preview 与 Player 两个基础应用同时打开](https://cdn.jsdelivr.net/gh/Holmes-2011/zeroAOS@main/docs/papers/fig-apps.png)

桌面支持图标长按拖动、吸附网格、位置持久化；窗口支持拖动、最小化、最大化、macOS 风格交通灯与抗锯齿圆角。

### 4.7 持久化

系统在启动盘 LBA 1000 保留一个 512 字节扇区，存放 magic、版本、校验和、12 个设置值与 4 个图标坐标。开机在 `settings_init()` 之后读取并恢复；设置修改、恢复默认、拖动图标后立即写回（ATA PIO 写 + FLUSH CACHE）。不可写启动盘或校验失败时静默退回内存模式。

---

## 5 评估

### 5.1 实验环境

原型在 macOS（Apple Silicon）上的 QEMU 10.x 中运行，宿主通过 UTM 提供的 QEMU 二进制启动；测试脚本用 QEMU monitor 的 `sendkey`、QMP 绝对指针与帧缓冲截图像素断言完成自动化。六种配置：`-M pc`（32MB）、`-M q35`、`-M pc -m 2`、`-M pc -m 1024`、`-M q35 -m 4096`、`-M pc -cpu 486`。

### 5.2 功能与兼容性

| 测试 | 内容 | 结果 |
|---|---|---|
| 内核全量（pc） | 引导/中断/内存/分页/堆/磁盘/网络/工具/设置/Agent/OS Agent/桌面/持久化 等 186 项检查 | 全部通过 |
| 六配置矩阵 | 上述用例在六种机器/内存/CPU 配置下重跑 | pc 186/186、q35 175/175、2MB 182/182、1GB 186/186、q35+4GB 175/175、486 178/178（486 的 USB 阶段按已知限制跳过） |
| GUI + 基础应用 | 桌面/图标/窗口/任务栏 7 项 + 预览/播放器 3 项 | 10/10 |
| 设置 | 鼠标 11 项 + 键盘导航 3 项 | 14/14 |
| 持久化 | 同一镜像重启两次，设置与图标位置保持 | 7/7 |
| 管理 API / MCP | 宿主 HTTP `/v1/*` 18 项；MCP stdio 14 项 | 18/18、14/14 |

### 5.3 性能

| 指标 | 数值 | 说明 |
|---|---|---|
| 启动到命令行提示符 | 约 6.1 s | QEMU TCG，32MB 内存；含 VBE、USB、网络初始化 |
| 内核镜像 | 147,108 字节（上限 196,608） | 32 位保护模式内核（含驱动、桌面、Agent） |
| 可引导镜像 | 512 KB | 补零以兼容 AHCI/SATA |
| 整屏重绘 | 约 150 ms → 86 ms | 壁纸缓存 + 32 位字拷贝优化前后（TCG） |
| 壁纸缓存 | 3 MB | 渐变/网格/柔光只算一次，之后 blit |
| 图标抗锯齿 | 4×4 超采样 | 一次性生成 sprite，绘制时按 alpha 混合 |

### 5.4 案例：一次"意图 → 建议"观察回路

用户对顶层 Agent 说"系统有点卡，看看内存"。顶层 Agent 调用工具 `os_agent`（`optimize`），OS Agent 读取资源快照并返回"空闲页/堆使用率/建议"；若超过阈值，建议关闭窗口或运行 `heap_check`。整个调用在审计日志中留下"caller=agent、tool=os_agent、outcome=ok"的记录。该案例说明 AOS 的观察回路与受控入口是可工作的，尽管当前优化动作仍以"建议"为主（见 6.2 局限）。需要指出，该案例只覆盖观察回路（H → O → Π → T → U）的前半段：OS Agent 读取状态并给出建议，真正的执行动作尚未进入链路，意图回路的执行端是后续工作。

### 5.5 安全性观察

- 默认模式下，系统级工具（故障注入等）直接拒绝；破坏性工具必须人工确认；
- 预输入 y 的攻击被"弹框前清空键盘缓冲"阻断（测试中连续预输入 3 个 y 被丢弃并记录事件）；
- 所有工具调用（含 Agent 与命令行）都进入同一审计环形缓冲，可追溯。

---

## 6 讨论

### 6.1 与已有工作的区别

**与 AIOS [7] 的区别**：AIOS 把 LLM 服务放进"智能体内核"，管理智能体进程与上下文；AOS 把**操作系统本身**作为 Agent，管理 CPU/内存/IO/设备。两者可以叠加：AIOS 负责"模型资源调度"，AOS 负责"硬件资源调度"。

**与 OS-Copilot [5]、Computer Use [6] 的区别**：后者从外部操作 GUI，受限于可见状态与动作空间；AOS 的 OS Agent 拥有系统内部状态与内核级动作，能进行调度、内存回收等外部智能体无法完成的优化。

**与"AI PC"产品思路的区别**：工业界多在应用层加入助手；AOS 把 Agent 作为系统架构的一等公民，并配套权限/审计/确认机制。

### 6.2 局限

1. **原型规模小**：内核约 15 万字节，功能覆盖有限；评估以功能正确性为主，缺少大规模用户研究；
2. **OS Agent 的优化动作仍以"判断 + 建议"为主**：内存回收、调度配额、刷新率/功耗策略等真正动作尚未实现。这意味着"操作系统作为 Agent 进行资源调度"这一核心主张目前只被验证到"可观测、可建议"，尚未被验证到"可执行、可闭环"；若长期停留在建议层面，它与传统 OS 中一个带自然语言界面的监控工具之间的区别就难以成立。这是本文最主要的未完成项；
3. **无 GPU 加速**：运行在 QEMU TCG 下，无 virtio-gpu/virgl 驱动，图形均为 CPU 渲染；未来可通过显示后端接口接入 virtio-gpu；
4. **无完整文件系统**：仅有一个配置扇区，应用无法读写文件（预览/播放器目前用内置内容）；
5. **未在真实硬件验证**：BIOS/ACPI/驱动兼容性仅在 QEMU 中验证；
6. **LLM 不在内核内**：顶层 Agent 运行在宿主，通过串口桥接；内核内推理是长期路线。

### 6.3 安全与伦理

让 Agent 参与系统调度意味着更大的能力与风险。AOS 的原则是：**Agent 只能申请，不能批准**；破坏性操作必须人类确认；所有动作可审计；默认拒绝系统级操作。未来还需要形式化的策略语言、能力（capability）模型与回滚机制，以支撑真实部署。

---

## 7 结论与展望

本文提出并实现了 AOS：一种把操作系统本身作为第二层 Agent 的分层架构，并给出顶层 Agent、受控入口、OS Agent 与应用程序的分工与接口。zeroAOS 原型验证了该架构在裸机环境中的可实现性：两层 Agent 通过统一工具层协作，既能利用系统内部状态做资源观察与优化判断，又能保持人类最终控制与完整审计。需要强调，本文验证的是 AOS 的架构可行性而非其完整形态："操作系统本身即智能体"在 zeroAOS 中体现为内核内的 OS Agent 模块与统一受控入口，意图理解仍在宿主侧，闭环执行尚未实现。用"最小工程证明"而非"完整实现"来描述该原型，更符合它在本文中的作用。

后续工作包括：（1）让 OS Agent 真正执行内存回收、调度配额与功耗/刷新策略；（2）实现最小文件系统，使应用具备真实内容；（3）接入 virtio-gpu 显示后端；（4）在真实 x86 硬件上验证；（5）把顶层 Agent 的推理逐步下沉到系统内，并研究多 Agent 协作与形式化安全策略。

---

## 参考文献

[1] Ritchie D M, Thompson K. The UNIX Time-Sharing System. Communications of the ACM, 1974, 17(7): 365–375.

[2] Lampson B W. Hints for Computer System Design. In: Proceedings of the 9th ACM Symposium on Operating Systems Principles (SOSP), 1983: 33–48.

[3] Yao S, Zhao J, Yu D, et al. ReAct: Synergizing Reasoning and Acting in Language Models. In: International Conference on Learning Representations (ICLR), 2023. arXiv:2210.03629.

[4] Schick T, Dwivedi-Yu J, Dessì R, et al. Toolformer: Language Models Can Teach Themselves to Use Tools. In: Advances in Neural Information Processing Systems (NeurIPS), 2023. arXiv:2302.04761.

[5] Wu Z, Han C, Ding Z, et al. OS-Copilot: Towards Generalist Computer Agents with Self-Improvement. arXiv:2402.07456, 2024.

[6] Anthropic. Introducing Computer Use, a New Claude 3.5 Sonnet, and Claude 3.5 Haiku. 2024. https://www.anthropic.com/news/3-5-models-and-computer-use

[7] Mei K, Zhu X, Xu W, et al. AIOS: LLM Agent Operating System. arXiv:2403.16971, 2024（COLM 2025）.

[8] Engler D R, Kaashoek M F, O'Toole J. Exokernel: An Operating System Architecture for Application-Level Resource Management. In: Proceedings of the 15th ACM Symposium on Operating Systems Principles (SOSP), 1995: 251–266.

[9] Liedtke J. On µ-Kernel Construction. In: Proceedings of the 15th ACM Symposium on Operating Systems Principles (SOSP), 1995: 237–250.

[10] Saltzer J H, Schroeder M D. The Protection of Information in Computer Systems. Proceedings of the IEEE, 1975, 63(9): 1278–1308.

[11] Packer C, Wooders S, Lin K, et al. MemGPT: Towards LLMs as Operating Systems. arXiv:2310.08560, 2023.

[12] Park J S, O'Brien J, Cai C J, et al. Generative Agents: Interactive Simulacra of Human Behavior. In: Proceedings of the 36th Annual ACM Symposium on User Interface Software and Technology (UIST), 2023.

[13] Wang G, Xie Y, Jiang Y, et al. Voyager: An Open-Ended Embodied Agent with Large Language Models. arXiv:2305.16291, 2023.

[14] Significant Gravitas. AutoGPT: An Autonomous GPT-4 Experiment. GitHub, 2023.

[15] Anthropic. Model Context Protocol. 2024. https://modelcontextprotocol.io

[16] Microsoft. Copilot+ PCs. 2024. https://www.microsoft.com/windows/copilot-plus-pcs

[17] zeroAOS 项目仓库. https://github.com/Holmes-2011/zeroAOS

---

## 附录 A　复现方式

```bash
# 编译并运行当前版本
cd versions/v0.28-macos
make
./test-boot.sh            # 六配置：MACHINE=q35 MEM=2 MEM=1024 等
./test-gui.sh             # 桌面 / 窗口 / 应用
./test-settings.sh        # 设置 / 键盘导航
./test-persist.sh         # 重启后设置与图标保持
```

## 附录 B　Agent 相关命令

```text
zeroAOS> agent                    # 查看分层、登记的应用、请求计数
zeroAOS> agent call <tool> [args] # 应用身份经 Agent 服务调工具（过权限/审计）
zeroAOS> aos report|optimize|policy  # OS Agent：硬件/资源状态、优化判断、策略
zeroAOS> tools / tool <name> / audit / devmode
```
