# zeroAOS（零度系统）

zeroAOS is an experimental, community-driven operating system project currently in its early bootloader stage (V0.0.1). Built from the ground up with a focus on minimalism and transparency, it invites developers and tech enthusiasts to explore, suggest, and iterate on its core code. Our goal is to evolve this experimental build into a robust, stable release through open collaboration.

zeroAOS（零度系统） 是一个处于实验阶段（V0.0.1）的半开源操作系统项目。我们从最底层的引导层代码（Bootloader）开始构建，致力于打造一个极简、透明的系统内核。在正式版发布之前，我们向所有开发者开放，欢迎任何人提出建议并参与代码的修改与迭代，共同见证从零到一的突破。

> **项目阶段**：整体处于 **V0.0.1**（早期）；引导层与内核已推进到 **v0.32**。
> 每一版的源码、上游原始压缩包、测试结果和原始串口日志都留档在 [`versions/`](versions/)。
>
> **Wiki**：每个子系统的实现详解、测试方法与路线图 → <https://github.com/Holmes-2011/zeroAOS/wiki>

---

# 技术文档 —— x86 引导层 + 最小内核

一个从零写的 32 位 x86 裸机项目：**512 字节引导扇区 + 用 C 写的内核**，
带串口调试输出、IDT 异常处理、PIC 重映射、PIT 时钟中断、PS/2 键盘输入、屏幕文字输出、内核命令行，内存管理（物理页分配、分页、内核堆）、浮点 / SSE2 和数学函数、ATA 硬盘驱动、文件系统（flat namespace，v0.31；v0.31.1 起能 `exec` 文件并暴露成 5 个工具）、桌面应用（Terminal / Settings / Preview / Player / **Browser**，v0.32 加本地浏览器），以及感知层（计数器、采样、事件日志）。

**当前版本：v0.32（新增第 5 个桌面应用 Browser：`aos://home` / `aos://about` 内置页 + `fs://name` 文件系统页，HTML 子集（h1/h2/p/li/a/实体）、78 字符行宽、最多 8 个链接，键盘 h/r/j/k/空格/1-8 + 鼠标点 H/R 与链接；`fs_seed_demo()` 增加 `home.html` / `about.html`；并修掉鼠标移动时的黑色拖影/花屏——根因是壁纸缓存局部 blit 把区域刷黑，改为整屏重绘 `full_redraw()`）**
长期方向：把项目自己训练的模型和 Agent 整个放进 zeroAOS 本机运行。设计与路线图见 [`docs/agent-design.md`](docs/agent-design.md)。
每一版的源码、上游原始压缩包、测试结果和原始串口日志都留档在 [`versions/`](versions/)。

---

## 代码来源与署名

| 部分 | 来源 |
|---|---|
| **v0.1 ~ v0.5 的上游源码** | 由 **Claude Chat** 编写。原始压缩包完整保存在 `versions/v0.3-idt/upstream-source.zip` 和 `versions/v0.5-pic/upstream-source.zip`，未做改动 |
| **v0.5.1 的修正** | 本地修正（共 5 项，详见下方"版本记录"）：17/21/29/30 号异常的错误码分类、引导层补 `cli`、镜像补零兼容 AHCI、macOS 原生构建、测试脚本跨平台 |
| **v0.6 的 PIT 定时器** | 本地新增：`pit.c`/`pit.h`（通道 0，100 Hz）、IRQ0 计数、`elf_to_bin.py` 替代会卡住的 `zig objcopy` |
| **v0.6.1 的底层修正** | 本地修正：内存上限检查、`.bss` 清零、中断入口 `cld`、伪中断处理、可移植构建 + GitHub Actions |
| **v0.7 的键盘驱动** | 本地新增：`keyboard.c`/`keyboard.h`（IRQ1、扫描码第 1 套、Shift / Caps Lock）、行输入回显、`sendkey` 自动按键测试 |
| **v0.8 的屏幕和命令行** | 本地新增：`vga.c`（80×25 文字模式、滚屏、光标）、`console.c`（屏幕 + 串口）、`shell.c`（`help` / `clear` / `echo` / `uptime` / `mem` / `version`）、显存快照测试 |
| **v0.9 的内存管理** | 本地新增：引导扇区改 LBA 读盘 + E820 + 内核搬到 1MB；`pmm.c`（物理页）、`paging.c`（分页，第 0 页不映射）、`heap.c`（`kmalloc` / `kfree`）、`memtest` 自检 |
| **v0.10 的浮点** | 本地新增：`cpu.c`（CPUID、开启 FPU/SSE2）、`kmath.c`（数学函数）、`kstring.c`、`mathtest` / `bench`；核心代码与浮点代码分开编译 |
| **v0.10.1 的修正** | 本地修正：`time.c`（开机时间改用 TSC，满负荷时不再变慢）、堆释放时归还末尾多余的页 |
| **v0.11 的硬盘驱动** | 本地新增：`blockdev.c`（块设备接口）、`ata.c`（ATA PIO，支持 LBA48）、`disks` / `diskread` / `diskcheck` / `diskbench`、`gen_testdisk.py` |
| **v0.13 的工具层** | 本地新增：`tools.c`（工具登记、4 级权限、审计）、`confirm.c`（内核绘制的确认框，只认物理键盘）、`builtin_tools.c`（11 个工具，含诊断和故障注入）、`tools` / `tool` / `devmode` / `audit` / `sleep` |
| **v0.12 的感知层** | 本地新增：`telemetry.c`（计数器、100 毫秒采样、事件日志）、`demand.c`（按需分页区）、`metrics` / `events` / `telstream` |
| **v0.14 的桥接协议** | 本地新增：`serial.c` 接收、`kjson.c`、`bridge.c`（hello / call / result / event / verdict）、`get_intuition`、`bridge_test.py` |
| **v0.15 的高半内核** | 本地新增：`link.ld` 链接到 `0xC0100000`（加载地址仍是 1MB）、`entry.asm` 临时页表 + 跳到高地址、`paging.c` 的 `P2V` / 768MB 直接映射窗口；堆挪到 `0xF0000000`、按需分页区挪到 `0xF8000000`；`memtest` 26 项 |
| **v0.15.1 的关机** | 本地新增：`shutdown` 命令写 ACPI PM1a_CNT（`0x604`）让宿主机断电，QEMU 的 `pc` / `q35` 都能关；关不掉时退化成停机并说明。`outw` 加进 `io.h` |
| **v0.16 的用户态** | 本地新增：`gdt.c`（ring 3 段 + TSS）、`usermode.c`（用户页、`int 0x80`、故障恢复）、`userprog.asm` / `userfault.asm`（内嵌程序）、`run` 命令 |
| **v0.17 的调度器** | 本地新增：`sched.c`（任务表、轮转、抢占、僵尸回收、FXSAVE）、`sched_asm.asm`（`switch_to`）、`userloop.asm`（后台 tick 任务）、`jobs` / `kill` |
| **v0.18 的图形模式** | 本地新增：boot 阶段 VBE 1024×768×32、`gfx.c`（LFB 映射、文字控制台、矩形 / 圆 / 渐变）、`gfx` 命令；`docs/images/v0.18-gfx.png` |
| **v0.19 的桌面** | 本地新增：`mouse.c`（PS/2 鼠标 IRQ12）、`wm.c`（两个窗口、指针、拖动、焦点）、开机背景、`desktop` / `wminfo`、`docs/images/v0.19-desktop.png` |
| **v0.20 的 USB 平板** | 本地新增：`pci.c`（配置空间）、`usb.c`（UHCI + 枚举 + HID 平板）、绝对指针优先、`docs/images/v0.20-usb-mouse.png` |
| **v0.20.1 的合成桌面** | 本地新增：`gfx.c` 双缓冲 / 裁剪 / 脏区 present；`wm.c` 窗口阴影、标题栏、任务栏、Exit 按钮、60 秒空闲退出；`docs/images/v0.20.1-desktop.png` |
| **v0.20.2 的桌面自启** | `AUTO_DESKTOP=1` 编译开关：开机直接 `wm_run()`，ESC / Exit 回 shell；`docs/images/v0.20.2-autodesktop.png` |
| **v0.21 的联网** | 本地新增：`virtio_net.c`（legacy virtio-net）、`net.c`（ARP/IPv4/ICMP/UDP/DNS）、`net` / `ping` / `dns` 命令 |
| **v0.22.1 的顺滑拖动** | 拖动时预渲染“无窗场景 + 窗口精灵”，移动只做 `memcpy`；透明文字；`docs/images/v0.22.1-drag.png` |
| **v0.23 的 Agent 循环** | 宿主侧 `agent/`：协议 v1 客户端、scripted / OpenAI 兼容后端、桌面模式轮询桥接；`docs/images/v0.23-agent.png` |
| **v0.24 的终端 + API** | `term.c` 终端窗口、`console_set_sink()`、`shell_exec_line()`；`agent/server.py`（HTTP `/v1/*`）+ `agent/mcp_stdio.py`（MCP）；`docs/images/v0.24-terminal.png` |
| **v0.25：设置 + 桌面应用化 + 观感** | 本地新增：`settings.c` / `settings.h`（10 键设置表：主题 / 开发者 / API / 控件四类，改设置记 `EV_SETTINGS`）、`settings` 命令 + `settings` 工具（工具 13 → 14）；桌面小部件（RTC 时钟 / 系统状态）、强调色、背景网格、遥测流开关、UDP API 总开关；`wm.c` 桌面改成应用启动器（Terminal / Settings 两个桌面图标，单击启动、`x` 关闭、任务栏第二入口）；桌面观感重做（渐变 + 96px 网格 + 柔光背景、圆角渐变图标、8px 圆角窗口 + 12 层柔化阴影、渐变任务栏）；长按图标 450ms 拖动、松手吸附 16px 网格；`gfx.c` 新增 `gfx_get_draw_pixel()` |
| **v0.25.1：内核扩容 + 键盘导航 + 时钟设置** | 本地优化：`Makefile` 的 `KERNEL_SECTORS` 256 → 384（内核上限 128 KB → **192 KB**，引导层读盘缓冲区上限 1150 扇区，镜像仍补零到 512 KB）；`keyboard.c` / `.h` 把方向键以 0x81~0x84 特殊码放进字符缓冲区；`wm.c` 设置 app 加键盘导航（←/→ 切页签、↑/↓ 选行、回车/空格切值、`r` 恢复默认、Tab 换页、ESC 关窗），时钟控件按 `clock_24h` / `clock_tz` 显示（12 小时制或 24 小时制、7 个固定时区、跨天自动进位）；`settings.c` / `.h` 设置键 10 → **12** |
| **v0.26：持久化（ATA 写 + 配置扇区）** | 本地新增：`persist.c` / `persist.h`（启动盘 `ata0` 的 **LBA 1000** 保留扇区，8B magic `"zeroAOS1"` + 版本 + checksum + 12 个设置值 + 2 个图标坐标，共 512 B）；`ata.c` 加 PIO 写（`WRITE SECTORS` `0x30` / 扩展 `0x34` + `FLUSH CACHE` `0xE7`）；`blockdev.c` / `.h` 加 `write` 函数指针、`blockdev_write()` / `blockdev_writable()`；`settings.c` 加 `settings_restore()`（恢复不记事件、不触发保存），`settings_set()` / `settings_reset()` 和 `wm.c` 拖完图标后自动落盘；没有可写启动盘 / 校验不通过时静默退回内存模式 |
| **v0.27：桌面观感 v2** | 本地优化：`wm.c` 壁纸缓存（背景的渐变 / 96px 网格 / 右上柔光开机算一次，存进 3MB 缓冲，之后每帧只做 blit）；桌面图标 4×4 超采样抗锯齿 + 鼠标悬停反馈；`gfx.c` 行 / 精灵拷贝从 `memcpy` 改 32 位字循环；其余（设置 / 应用模型 / 持久化）同 v0.26 |
| **v0.28：AOS 双层 Agent + macOS 观感 + 4 个基础应用** | 本地新增：`agent_service.c` / `.h`（顶层 Agent 服务层：应用登记 + `agent_request()` 统一入口 → `tools_invoke()`）、`os_agent.c` / `.h`（OS Agent：`report` / `optimize` / `policy` + `os_agent_tick()` 每秒决策）、`speaker.c` / `.h`（PIT 通道 2 扬声器）；`wm.c` 窗口加 macOS 交通灯（红关 / 黄最小化 / 绿最大化）、标题居中、窗口圆角改 **4×4 超采样 AA**，桌面应用 **2 → 4**（新增 Preview：3 张程序化图片、Player：3 首 PC 扬声器旋律）；`persist.c` 扇区版本 1 → 2、图标坐标 2 → 4；沿用 v0.27 的 3MB 壁纸缓存与 `gfx.c` 32 位字行拷贝；新命令 `agent` / `aos`、新工具 `os_agent`（工具 14 → 15） |
| **v0.29：virtio-gpu 2D 显示后端** | 本地新增：`virtio_gpu.c` / `.h`（virtio-gpu 2D 驱动：**legacy + modern virtio-pci** 两条路径；`GET_DISPLAY_INFO` / `RESOURCE_CREATE_2D`（`B8G8R8X8_UNORM`）/ `RESOURCE_ATTACH_BACKING`（每页 4KB）/ `SET_SCANOUT` / `TRANSFER_TO_HOST_2D` / `RESOURCE_FLUSH`）；`gfx.c` 的 `gfx_gpu_start()` 把双缓冲后台缓冲 attach 成 GPU 资源，`gfx_present()` / `gfx_present_all()` 改走 `virtio_gpu_flush()`，`gfx_front_pixel()` / `gfx_front_fill()` 在 GPU 模式下写后台缓冲，另加 `gfx_front_flush()`；`wm.c` 进桌面时调用 `gfx_gpu_start()`；没有 virtio-gpu 时回退 VBE LFB；新增 `test-gpu.sh`（4 项） |
| **v0.30：内存支持扩到 4GB - 1MB** | 本地优化：`pmm.h` 的 `PHYS_LIMIT` `0x30000000`（768MB）→ `0xFFF00000`（4GB - 1MB，32 位非 PAE 页表的物理地址上限），新增 `PHYS_WINDOW`（直接映射窗口，仍是 768MB）与低地址分配器 `pmm_alloc_low_page()` / `pmm_low_pages()`；`pmm.c` 的 E820 裁剪与 `max_addr` 上限抬到 4GB - 1MB，位图按 4GB 规模准备（最大约 128KB），`pmm_alloc_page()` 从整张位图分配（可能返回 768MB 以上的页）；`paging.c` 的直接映射只映射到 `min(pmm_max_addr, 768MB)`，页目录 / 页表改用 `pmm_alloc_low_page()`；`memtest.c` / `demand.c`（要用 `P2V()` 直接访问）改用低地址页；`heap.c` 堆扩张、`gfx.c` 后台 / 合成缓冲仍走 `paging_map()`，因此可以用 768MB 以上的物理页；启动日志新增 `memory: PMM supports up to 4GB - 1MB, direct map window 768MB`；`test-boot.sh` 的 E820 对账上限改到 4GB - 1MB |
| **v0.31：最小文件系统** | 本地新增：`fs.c` / `fs.h`（flat namespace 文件系统，启动盘 **LBA 400 起 600 扇区**：超级块 `"zeroAOSf"` + 版本 + 布局参数 + checksum，401..404 放 32 个 inode × 64 字节，405 数据块位图，406..999 数据区 594 块 × 512B ≈ 297KB；API `fs_init` / `fs_format` / `fs_list` / `fs_create` / `fs_write_file` / `fs_read_file` / `fs_delete` / `fs_exists` / `fs_info`，文件按**连续块**分配）；`fscmd.c` / `fscmd.h` 注册 `ls` / `cat` / `write` / `rm` / `mkfs` / `fsinfo`；`kernel.c` 在 `persist_init()` 之后调 `fs_init()`，启动日志新增 `fs ready (600 sectors, 32 inodes)`（超级块无效时先打印 `fs: no valid superblock, formatting` 并自动格式化）；新增 `test-fs.sh`（9 项，两次启动验证文件还在） |
| **v0.31.1：文件系统增强 + exec + App 读文件 + UTM 黑屏修复** | 本地新增：`fs.c` 的 `fs_seed_demo()`（首次格式化后自动写入 `hello.bin` 534B（ring 3 flat binary）/ `demo.img` 9220B（4B 头 u16 宽 64、高 48 + RGB 日落图）/ `song.txt` 63B（8 行 `freq dur`），已存在 `hello.bin` 则跳过，`mkfs` 后会重新 seeding）；`builtin_tools.c` 新增 5 个文件系统工具 `fs_list` / `fs_read`（只读）、`fs_write`（可撤销）、`fs_delete`（破坏性）、`fs_info`（只读），**工具 15 → 20**；`shell.c` 新增 `exec <file>`（从文件系统读 flat binary → `sched_spawn()` 进 ring 3 后台执行）；`wm.c` 新增 `load_app_files()`（读 `demo.img` / `song.txt`），Preview 第 1 张图、Player 第 1 首曲优先用文件内容与 `demo.img` / `song.txt` 标签；`gfx.c` 在 GPU 模式同时把脏区镜像到 VBE LFB（修 UTM 里 virtio-vga 黑屏，先在 v0.31-fs 验证）；`test-fs.sh` 扩到 14 项（seeding / exec / 工具读写 / 重启持久化），`test-apps.sh` 预览项改核对 `demo.img` 太阳颜色（255, 226, 150） |
| **v0.32：Browser 应用 + 鼠标移动花屏修复** | 本地新增：`browser.c` / `browser.h`（本地页面浏览器：`aos://home` / `aos://about` 内置页，`fs://name` 从文件系统读，HTML 子集 `h1` / `h2` / `p` / `li` / `a` / `br` + `&lt;` `&gt;` `&amp;` `&quot;` `&nbsp;`，78 字符行宽，最多 8 个链接，URL 栏 + H / R 按钮，键盘 `h` / `r` / `j` / `k` / 空格 / `1-8`，鼠标点按钮 / 链接；串口 `browser: open <url> (<lines> lines, <links> links)`）；`fs.c` 的 `fs_seed_demo()` 增加 `home.html` / `about.html`（seeding 列表变成 hello.bin / demo.img / song.txt / home.html / about.html）；`wm.c` 的 `N_WINS` / `N_ICONS` 4 → 5：第 5 个图标 Browser（地球 sprite，默认 x=448, y=620）、第 5 个窗口（660×500，打开时 load `aos://home`），任务栏第 5 个按钮；**鼠标移动花屏修复**：不再做小矩形局部重绘（壁纸缓存局部 blit 会把区域刷黑），改为 `full_redraw()` 整屏重绘；图标位置仍只恢复前 4 个；新增 `test-browser.sh`（5 项：打开 aos://home / 解析链接 / 按 1 跳 fs://home.html / 地址栏像素 / 链接像素），`test-fs.sh` 的 seeding 断言改为 5 个文件 |
| **版本档案 / 测试脚本 / 测试记录** | 本地整理 |

## 作者与协作者

- **项目作者**：Holmes-2011（Zero Singularity）
- **AI 协作者**：DeepSeek Harness（deepseek-flash）、Claude（Anthropic）
- 完整名单见 [`AUTHORS`](AUTHORS)

> 本项目在 **macOS（Apple Silicon）** 上开发和测试，**没有使用任何 Kali / Linux 虚拟机**。
> 上游 README 曾建议"去 Kali 里编译"，实测没必要 —— 每一步在 macOS 上都有对应替代。

---

## 架构分层（v0.28 起）

zeroAOS 的分层顺序是 **用户 → 应用程序 → 操作系统 → 硬件**，两个 Agent 在左侧接入：

- **顶层 Agent** 是「人」的入口：接在「用户 ↔ 应用程序」之间，理解用户意图、做规划，把指令下给系统
- **应用程序**（Terminal / Settings / 以后的 Files）是能力与界面，人和 Agent 都可以用
- **第二层 Agent 就是操作系统本身（OS Agent，`os_agent.c`）**：接在「应用程序 ↔ 操作系统」之间，调度 CPU / 内存 / IO、管理驱动、汇报硬件、执行资源优化判断
- 所有上层改系统的动作都必须经过工具层 `tools_invoke()`（权限 / 确认框 / 审计统一），两层 Agent 都不例外

详细的「两层 Agent」分工、代码映射和实现状态见 [`docs/aos-architecture.md`](docs/aos-architecture.md)；
模型 / 工具 / 权限的细节见 [`docs/agent-design.md`](docs/agent-design.md)。

## 目录结构

```
README.md                项目说明（就是本文件）
AUTHORS                  作者与协作者名单
LICENSE                  Apache-2.0
release-notes/           每个版本的 Release 说明文字
.github/workflows/       推送 v* 标签时自动创建 Release；每次推送自动编译 + QEMU 启动测试
docs/                    设计文档（AOS 分层见 aos-architecture.md；Agent 设计与路线图、桥接协议、持久化设计等）
docs/papers/             论文：zeroAOS-AOS-论文.md + .docx + 4 张插图（架构 / 工具流 / 桌面 / 应用）
versions/                版本档案：每一版的源码 + 上游原包 + 测试结果 + 串口日志
├── v0.29-gpu/                ← virtio-gpu 2D 显示后端
├── v0.30-mem/                ← 内存支持扩到 4GB - 1MB
├── v0.31-fs/                 ← 最小文件系统
├── v0.31.1/                  ← 上一版：文件系统增强 + exec + App 读文件
└── v0.32-browser/            ← 当前版本，要编译就进这个目录
```

**当前版本的源码在 `versions/v0.32-browser/`**，里面这些文件：

```
boot.asm        16 位汇编：BIOS 入口 -> LBA 读盘 -> 要 E820 内存地图 -> 开 A20 -> 保护模式 -> 把内核复制到 1MB
entry.asm       32 位汇编，只有几行：关中断 + 把控制权交给 C 函数 kmain()
kernel.c        中断/异常分发 + 内核入口 kmain()
serial.c / .h   COM1 串口输出（调试日志、自动测试都靠它）
idt.c / idt.h   中断描述符表（IDT），256 项，注册 0~47 号门
isr.asm         0~31 号异常 + 0~15 号 IRQ 的入口桩，以及 idt_flush（lidt 指令）
pic.c / pic.h   8259 PIC 重映射：硬件中断号从 0~15 挪到 32~47，避开 CPU 异常号
pit.c / pit.h   8253/8254 PIT 定时器：通道 0 设成 100 Hz，每次 IRQ0 让 tick 加一
keyboard.c / .h PS/2 键盘驱动：IRQ1 读扫描码 → 翻译成字符 → 环形缓冲区（v0.25.1 方向键以 0x81~0x84 特殊码入缓冲区）
vga.c / vga.h   屏幕文字输出：80×25、16 色、硬件光标、写满自动上滚
console.c / .h  同一份文字同时写屏幕和串口
shell.c / .h    内核命令行：读一行 → 查命令表执行（v0.31 加 ls / cat / write / rm / mkfs / fsinfo；v0.31.1 加 exec <file>：从文件系统读 flat binary 进 ring 3）
settings.c / .h 系统设置：12 个键的键值表（主题 / 开发者 / API / 控件四类）+ 校验 + EV_SETTINGS 事件 + 遥测流等副作用（v0.25；v0.25.1 加 clock_24h / clock_tz；v0.26 改完立即落盘，另加 settings_restore() 供开机恢复）
pmm.c / .h      物理页分配：按 E820 地图，用位图管理每一页 4KB（v0.30 起位图覆盖到 4GB - 1MB，分配可以拿到 768MB 以上的页；低地址分配器 pmm_alloc_low_page() 只从直接映射窗口里给）
paging.c / .h   分页：内核高半区 + 物理内存直接映射窗口（768MB），低 3GB 不映射（抓空指针）（v0.30 起直接映射封顶 768MB，页目录 / 页表改用 pmm_alloc_low_page()）
heap.c / .h     内核堆 kmalloc / kfree（0xF0000000 起，按需映射）
memtest.c / .h  内存自检（memtest 命令；v0.30 起自检分配的页改走低地址分配器，保证 P2V 可访问）
telemetry.c / .h 感知层：各子系统的计数器、每 100 毫秒采样一次、事件日志（v0.12）
demand.c / .h   按需分页区：第一次访问时才分配物理页，缺页不再停机（v0.12；v0.30 起分配低地址页，缺页处理里要 P2V 清零）
telcmd.c / .h   metrics / events / telstream 命令（v0.12）
tools.c / .h    工具层：工具登记、权限判定、开发者模式、审计日志（v0.13）
confirm.c / .h  内核绘制的确认框：只认物理键盘的 y / n，弹框前清空键盘缓冲区（v0.13）
builtin_tools.c 内置工具：查询、诊断（heap_check / pmm_check）、设置（settings）、故障注入（v0.13；v0.25 加 settings；v0.31.1 加 5 个文件系统工具 fs_list / fs_read / fs_write / fs_delete / fs_info，工具 15 → 20）
toolcmd.c / .h  tools / tool / devmode / audit / agent 命令（v0.13；v0.28 加 agent）
agent_service.c / .h  顶层 Agent 服务层：应用登记 + 统一请求入口（走工具层）（v0.28）
os_agent.c / .h  OS Agent：操作系统本身作为第二层 Agent，汇报硬件 / 资源优化判断 / 策略（v0.28）
speaker.c / .h  PC 扬声器：PIT 通道 2 方波发声（v0.28，Player 用）
stack.c / .h    内核栈水位和溢出检测（v0.13.2）
kjson.c / .h    协议用的最小 JSON 子集（v0.14）
bridge.c / .h   串口桥接协议：宿主机 Agent 的 hello / call / verdict，内核的 welcome / result / event（v0.14）
bridge_test.py  扮演宿主机走一遍协议（test-boot.sh 第二阶段自动跑）
boot_info.h     引导扇区留给内核的信息（E820 地图的位置）
cpu.c / .h      CPUID；支持的话开启 FPU + SSE2
time.c / .h     开机时间：用 TSC 计时（开机时校准），没有 TSC 时数时钟中断
blockdev.c / .h 块设备接口：所有硬盘驱动的统一入口（v0.26 加 write 指针 + blockdev_write() / blockdev_writable()）
ata.c / .h      ATA（IDE）硬盘驱动，PIO 方式，支持 LBA48（v0.26 加 PIO 写 + FLUSH CACHE）
persist.c / .h  持久化：启动盘 LBA 1000 的配置扇区（magic / 版本 / checksum + 12 个设置 + 2 个图标坐标），开机读回、改完落盘（v0.26；v0.28 扇区版本升到 2、图标坐标扩到 4 个；v0.31 文件系统用 LBA 400..999，与 LBA 1000 不重叠）
fs.c / .h       最小文件系统：flat namespace（一个根目录）+ 连续块分配，启动盘 LBA 400 起 600 扇区（超级块 "zeroAOSf" / 32 个 inode / 数据块位图 / 594 个数据块），API fs_init / fs_format / fs_list / fs_create / fs_write_file / fs_read_file / fs_delete / fs_exists / fs_info（v0.31）；v0.31.1 加 fs_seed_demo()（首次格式化后写入 hello.bin 534B / demo.img 9220B / song.txt 63B）；v0.32 再增加 home.html / about.html 两个浏览器演示页
fscmd.c / .h    文件系统命令：ls / cat / write / rm / mkfs / fsinfo（v0.31；v0.31.1 的 mkfs 会重新 fs_init 并再次 seeding）
disktest.c / .h disks / diskread / diskcheck / diskbench 命令
gen_testdisk.py 生成测试硬盘（每个扇区的内容都能按扇区号校验）
kstring.c / .h  memset / memcpy 等基本函数
kmath.c / .h    数学函数（sqrtf、expf、logf、sinf……），用 SSE2 编译
floattest.c     mathtest 命令；bench.c：bench 命令；simd_test.asm：验证中断不破坏 XMM
mathref.h       数学函数的参考值（由 gen_mathref.py 生成）
elf_to_bin.py   把 kernel.elf 转成纯二进制（替代会卡住的 zig objcopy）
io.h            端口读写公共函数（inb / outb）
link.ld         内核链接到 0xC0100000（高半区），加载地址仍是物理 0x100000（即 1MB）
gdt.c / .h      GDT（ring 0 / ring 3 段 + TSS）和 TSS 的 esp0（v0.16）
sched.c / .h    调度器：任务表、轮转、抢占、僵尸回收、FXSAVE/FXRSTOR（v0.17）
sched_asm.asm   switch_to：保存 / 恢复内核栈和 callee-saved 寄存器（v0.17）
usermode.c / .h 用户页、int 0x80 系统调用、ring 3 故障恢复、run 的实现（v0.16）
usermode_asm.asm user_enter / gdt_flush（v0.16；v0.17 起任务结束走 sched_exit）
userprog.asm / userfault.asm / userloop.asm 内嵌的 ring 3 演示程序 / 故意缺页 / 后台 tick 循环（v0.16~v0.17）
gfx.c / .h      VBE 帧缓冲：LFB 映射、8×16 文字、矩形 / 圆 / 渐变（v0.18）；v0.25 加 gfx_get_draw_pixel() 读当前绘制目标（桌面时是后台缓冲）；v0.27 行 / 精灵拷贝改 32 位字循环（TCG 下比 rep movsb 快）；v0.29 加 virtio-gpu 后端（后台缓冲 attach 成 GPU 资源 + 脏区 TRANSFER / FLUSH，没有 virtio-gpu 时回退 VBE LFB）；后台 / 合成缓冲走 paging_map()，所以 v0.30 起分配可以得到 768MB 以上的物理页；v0.31.1 在 GPU 模式下同时把脏区镜像到 VBE LFB（修 UTM 里 virtio-vga 黑屏，先在 v0.31-fs 验证）
check_ppm.py    测试用：读 QEMU screendump 的 PPM，逐像素校验（v0.18）
count_pixels.py 测试用：统计一张截图里某个颜色范围内的像素个数（v0.25 起，纯标准库）
mouse.c / .h    PS/2 鼠标：aux 通道、IRQ12、3 字节包（v0.19）
pci.c / .h      PCI 配置空间、按 class 找控制器（v0.20）
usb.c / .h      UHCI + USB 枚举 + HID 平板绝对坐标（v0.20）
virtio_gpu.c / .h virtio-gpu 2D 显示后端：legacy + modern virtio-pci，后台缓冲 attach 成 GPU 资源，TRANSFER_TO_HOST_2D + RESOURCE_FLUSH 扫描输出（v0.29）
wm.c / .h       桌面与应用窗口：桌面图标、指针、拖动、焦点、应用开 / 关（v0.19；v0.25 加 Settings，v0.25 桌面应用化，v0.25 观感重做 + 图标拖动；v0.25.1 设置 app 键盘导航 + 时钟 24h / 时区；v0.26 图标位置开机从启动盘恢复、拖完落盘；v0.27 壁纸缓存 + 图标悬停；v0.28 应用 2 → 4（Terminal / Settings / Preview / Player）、macOS 交通灯 + 标题居中 + 4×4 超采样 AA 圆角、窗口最小化 / 最大化、PC 扬声器播放器 + 进度条；v0.29 进桌面时调用 gfx_gpu_start() 把后台缓冲交给 virtio-gpu 扫描输出；v0.31.1 新增 load_app_files()：读 demo.img / song.txt 给 Preview 第 1 张图 / Player 第 1 首曲用；v0.32 应用 4 → 5（新增 Browser，地球图标 + 660×500 窗口），鼠标移动改为 full_redraw() 整屏重绘（修掉局部重绘刷黑的花屏））
browser.c / .h  本地页面浏览器：aos://home / aos://about 内置页 + fs://name 文件系统页；HTML 子集 h1/h2/p/li/a/br + &lt; &gt; &amp; &quot; &nbsp; 实体；78 字符行宽、最多 64 行 / 8 个链接；URL 栏 + H/R 按钮；键盘 h/r/j/k/空格/1-8，鼠标点按钮 / 链接（v0.32）
userbin.asm     用 incbin 把两个用户程序嵌进内核（v0.16）
Makefile        拼出可启动镜像 build/os-image.bin（KERNEL_SECTORS=384，内核上限 192 KB）
test-boot.sh    自动化引导测试（macOS / Linux 双平台可用；v0.25 兼容 UTM 装在 ~/Applications；v0.30 的 E820 对账上限改到 4GB - 1MB）
test-gui.sh     桌面 / 应用窗口的端到端测试（图标 → 启动 Terminal / Settings、ESC、Exit；QEMU + 帧缓冲像素校验；v0.25 核对圆角图标像素；v0.28 核对 4 个应用图标）
test-settings.sh 设置 app 端到端测试（四页签切换 / 改值 / 控件开关 / reset / 长按拖动图标，真机像素 + 串口核对；v0.25；v0.25.1 加键盘导航：方向键切页 / 选行、回车切值、ESC 关窗；v0.28 核对 4 个图标位置）
test-persist.sh 持久化端到端测试：同一块启动盘重启两次，第一次改设置 + 拖图标，第二次核对设置和图标坐标都读回来了（v0.26；v0.28 核对 4 个图标坐标）
test-fs.sh      文件系统端到端测试：同一镜像重启两次——自动格式化 / seeding（v0.32 起 5 个文件）、write / ls / cat / fsinfo / rm、exec hello.bin、tool fs_list / fs_read / fs_write，第二次核对文件还在、内容是最新的（14 项，v0.32）
test-browser.sh Browser 端到端测试：自动构建 AUTO_DESKTOP 镜像，点桌面第 5 个图标打开 `aos://home`、核对串口 `browser: open` 与链接数、按 `1` 跳转 `fs://home.html`、截图像素核对地址栏与蓝色链接，共 5 项（v0.32）
test-apps.sh    基础应用端到端测试：Preview（点图标后窗口出现 + demo.img 文件画面太阳像素）/ Player（空格开始播放 + 窗口出现），单独一台 QEMU（v0.28；v0.31.1 预览项改核对 demo.img 太阳颜色）
test-gpu.sh     virtio-gpu 端到端测试：`-vga none -device virtio-vga` 启动，核对 modern PCI 初始化 / host display / 图标像素 / Exit 像素，共 4 项（v0.29）
```

引导层两个汇编文件（`boot.asm` + `entry.asm`）去掉注释后合计 277 行，只做"把 CPU 从 16 位
带到 32 位"这件事。v0.16 时所有 `.asm` 加起来约 590 行：除了引导层，还有中断入口桩
`isr.asm`（104 行）、SSE 测试 `simd_test.asm`（28 行），以及 v0.16 起内嵌的两个 ring 3 用户程序
`userprog.asm` / `userfault.asm` 和用户态切换垫片 `usermode_asm.asm`。
以后的功能（内存管理、进程、文件系统……）都可以在 `kernel.c` 里用纯 C 写。

## 为什么不能 100% 用 C 写

x86 开机时 CPU 处于 **16 位实模式**，BIOS 只做一件事：把磁盘第一个 512 字节的扇区
（"引导扇区"）加载到内存地址 `0x7c00`，然后直接跳过去执行——此时没有栈约定、
没有 C 运行时初始化、甚至没人替你设好段寄存器。这个阶段 C 编译器帮不上忙，
所以行业里所有引导层（包括 GRUB、Linux 的 boot.S、Windows 的 bootmgr）都是
先用一小段汇编做"开机自检 + 切换到保护模式"，然后再跳进真正的高级语言代码。

## 在哪里编译

**就在这台 Mac 上编译，不需要 Kali 虚拟机、不需要 Homebrew、不需要 sudo。**

macOS 自带的是 clang 而不是 GNU gcc，而且 Apple 的 `ld` 只能生成 Mach-O，
做不出 i386 的 ELF 内核——这两点以前确实很折腾。现在工具链已经配好放在
`~/Documents/Harness WorkSpace/c-dev-apps/toolchain/`，每一步都有对应：

| 原来的做法（Linux） | 这台 Mac 上的替代 |
|---|---|
| `nasm` | 工作区里的 NASM 3.02 |
| `gcc -m32 -ffreestanding` | 系统自带 clang + `--target=i386-unknown-none` |
| `ld -m elf_i386` | Zig 内置的 **LLD**（`zig ld.lld`） |
| `objcopy -O binary` | `elf_to_bin.py`（几十行 Python，`zig objcopy` 曾经卡住） |
| `qemu-system-i386` | UTM 内置的 QEMU（封装成 `toolchain/qemu-i386`） |

**没有这套工具链也能编译**（v0.6.1 起）：Makefile 找不到它时会自动改用系统里的
`nasm` / `clang` / `ld.lld` / `qemu-system-i386`。Linux 上装好这几个包直接 `make` 即可：

```bash
sudo apt-get install nasm clang lld qemu-system-x86 python3
```

## 编译 + 运行

```bash
cd zeroAOS/versions/v0.32-browser
make                 # 生成 build/os-image.bin（默认从命令行启动）
make AUTO_DESKTOP=1  # 生成开机直接进桌面的镜像
make run    # 用 QEMU 启动它
```

如果一切正常，QEMU 窗口里只有一句欢迎语和一个命令行提示符——
直接开机，不做开机动画/logo 这些"杂七杂八"的东西，启动日志也只走串口：

```
zeroAOS v0.32
Type 'help' for a list of commands.

zeroAOS> _
```

**在 QEMU 的窗口里**（不是终端里）打命令：

| 命令 | 作用 |
|---|---|
| `help` | 列出所有命令 |
| `clear` | 清屏 |
| `echo ...` | 原样打印后面的文字 |
| `uptime` | 开机多久了（TSC 计时），并列出时钟中断次数 |
| `mem` | BIOS 内存地图、空闲页数、分页和堆的状态（v0.30 起统计真正可用的页数，不再被 768MB 截断） |
| `memtest` | 自检：物理页、分页、堆、按需分页、采样、低地址不映射共 26 项 |
| `cpu` | 处理器型号和特性，浮点是否开启 |
| `mathtest` | 浮点自检：数学函数精度、特殊值、中断不破坏 XMM 寄存器，共 12 项 |
| `bench` | 实测矩阵运算速度，估算 1B / 3B 模型每个词要多久 |
| `disks` | 列出硬盘（目前只支持 ATA/IDE） |
| `diskread <盘> <扇区>` | 显示一个扇区开头的内容 |
| `diskcheck <盘> <起始> <数量>` | 校验测试硬盘上的图案 |
| `diskbench <盘> <MB>` | 测读盘速度，估算读 1 / 1.5 / 3 GB 要多久 |
| `metrics` | 感知层：各计数器的累计值、最近 1 秒的速率、CPU 忙碌比例 |
| `events` | 最近的重要事件（溢出、非法释放、按需缺页……） |
| `telstream on\|off` | 每 100 毫秒往串口输出一行采样（采集数据用） |
| `tools` | 列出所有工具和权限等级（v0.31.1 起共 **20** 个；v0.25 加 `settings`，v0.28 加 `os_agent`，v0.31.1 加 `fs_list` / `fs_read` / `fs_write` / `fs_delete` / `fs_info`） |
| `tool <名字> [参数]` | 通过工具层调用一个工具：按等级直接执行 / 弹确认框 / 拒绝，并写审计 |
| `aos report\|optimize\|policy` | 把操作系统当 Agent 用：汇报硬件 / 资源状态、资源优化判断（阈值 + 建议）、当前策略（v0.28） |
| `agent` / `agent call <工具> [参数]` | AOS Agent 服务层：查看分层、登记的应用和请求数；`agent call` 经 Agent 请求入口走工具层（权限 / 审计不变，v0.28） |
| `devmode on\|off` | 开发者模式（解锁系统级工具；打开要过确认框） |
| `audit` | 工具调用的审计日志 |
| `settings` / `settings get <key>` / `settings set <key> <value>` / `settings reset` | 查看 / 修改系统设置（12 个键：背景 / 强调色 / 终端色 / 阴影 / 网格 / 空闲退出 / 遥测流 / UDP API / 时钟控件 / 时钟 24 小时制 / 时区 / 状态控件；v0.26 起改完立即写入启动盘 LBA 1000，重启后保留） |
| `ls` | 列出文件系统根目录的文件（每行 `name size`；空目录打印 `(empty)`，v0.31） |
| `cat <file>` | 打印文件内容（不可见字符打成 `.`；一次最多显示 8KB，v0.31） |
| `write <file> <text>` | 创建 / 覆盖文件，内容为 `<text>` 原样（v0.31） |
| `rm <file>` | 删除文件（v0.31） |
| `mkfs` | 格式化文件系统（清空 inode + 位图，v0.31） |
| `fsinfo` | 文件系统信息：`fs: blocks=594 used=<n> files=<m>`（v0.31） |
| `sleep <毫秒>` | 等一会儿（期间敲的键会排队） |
| `run` | 在后台起一个 ring 3 程序（`run loop` 跑 2 秒 tick 循环，`run fault` 故意缺页） |
| `exec <file>` | 从文件系统读 flat binary（如 seeding 出来的 `hello.bin`）→ 后台 ring 3 执行，`jobs` 能看到任务（v0.31.1） |
| `gfx` | 画一个帧缓冲演示（渐变 / 矩形 / 圆） |
| `desktop` | 进入桌面：**五个**应用图标（Terminal / Settings / Preview / Player / **Browser**），单击图标启动应用，长按图标可拖动（松手吸附 16px 网格）；Browser 打开后显示本地页（`aos://home` / `fs://home.html` 等，键盘 h/r/j/k/空格/1-8）；窗口标题栏是 macOS 交通灯（红关 / 黄最小化 / 绿最大化），设置窗口可用键盘操作（方向键切页 / 选行、回车切值、`r` 恢复默认、ESC 关窗），ESC 回命令行 |
| `net` | 显示 MAC / IP / 网关 / 链路 |
| `ping <ip>` | ICMP echo，打印往返时间 |
| `dns <name>` | 解析 A 记录并打印 IP |
| `wminfo` | 打印窗口坐标、可见位图（前 4 个窗口的 4 位）、焦点、设置改动次数、背景主题、5 个图标坐标（测试用；Browser 第 5 个） |
| `jobs` | 列出后台任务和状态 |
| `kill <id>` | 杀掉一个后台任务 |
| `shutdown` | 关机：写 ACPI PM1a_CNT 让宿主机断电；真机关不掉时退化成停机 |
| `version` | 内核版本（v0.32） |

屏幕上的所有内容也会同步写到串口，`make run` 的终端里能看到一模一样的一份。
终端里还会先打出**二十一行**启动日志：

```
zeroAOS kernel v0.32: entered protected mode, kmain() started
zeroAOS kernel v0.32: IDT installed, CPU exceptions now caught
zeroAOS kernel v0.32: PIT at 100 Hz, IRQ0 enabled
zeroAOS kernel v0.32: PS/2 keyboard on IRQ1 enabled
zeroAOS kernel v0.32: PS/2 mouse on IRQ12 enabled
zeroAOS kernel v0.32: FPU + SSE2 enabled
zeroAOS kernel v0.32: clock source: TSC
zeroAOS kernel v0.32: physical memory manager ready
zeroAOS kernel v0.32: memory: PMM supports up to 4GB - 1MB, direct map window 768MB
zeroAOS kernel v0.32: paging: higher-half kernel at 0xC0100000, low 3GB unmapped
zeroAOS kernel v0.32: graphics: 1024x768x32 via VBE
zeroAOS kernel v0.32: user mode: ring 3 segments + TSS ready
zeroAOS kernel v0.32: kernel heap ready at 0xF0000000
zeroAOS kernel v0.32: telemetry sampling every 100 ms
zeroAOS kernel v0.32: ATA disks found: 1
zeroAOS kernel v0.32: shell ready on screen and COM1
zeroAOS kernel v0.32: persist: no saved state (first boot)
zeroAOS kernel v0.32: fs ready (600 sectors, 32 inodes)
zeroAOS kernel v0.32: settings ready (12 keys, loaded from disk if present)
zeroAOS kernel v0.32: agent bridge listening on COM1 (protocol v1)
zeroAOS kernel v0.32: tool layer ready, developer mode off
```

`fs ready` 那行是 v0.31 新增的。新盘第一次开机在它前面还会多一行
`fs: no valid superblock, formatting`（表示自动格式化了文件系统），同一块盘第二次开机
就没有这行；v0.31.1 起，第一次 seeding 时在 `fs ready` 后面还会多一行
`fs: seeded demo files (hello.bin, demo.img, song.txt, home.html, about.html)`（v0.32 起多了两个浏览器演示页；盘上已有 `hello.bin` 时不再打印）。
没有可写启动盘（例如 `q35` 的 AHCI 盘）时不会打印 `fs ready`，
`ls` / `fsinfo` 回 `fs: not ready`，其余文件命令返回失败信息。

`persist:` 那一行会随启动盘状态变：

| 情况 | 这一行长什么样 |
|---|---|
| 新盘 / 第一次开机（或上次保存校验不通过） | `persist: no saved state (first boot)` |
| 同一块盘第二次开机起，读回成功 | `persist: loaded settings + icon positions from disk` |
| 没有可写启动盘（例如 `q35` 的 AHCI 盘） | `persist: no writable boot disk, settings stay in RAM` |
| 读扇区失败 | `persist: cannot read saved state` |

进桌面（`desktop` 命令或 `AUTO_DESKTOP=1` 镜像）时，如果 QEMU 是 `-device virtio-vga` /
`-device virtio-gpu`，会再用 **virtio-gpu 2D** 接管扫描输出，串口多出三行：

```
gpu: host display 1280x800
gpu: modern queue size 64
gpu: virtio-gpu 2D ready (modern PCI) 1024x768
```

没有 virtio-gpu（例如普通 `-vga std`）时不打印这三行，显示继续走 VBE LFB，行为与 v0.28 一致。
`test-gpu.sh` 就是按这三行里的关键字 + 截图像素做的断言。

判断方法：

- 一行都没出现 → 没进到 `kmain`，问题在 boot 这边（GDT / 保护模式切换）
- 只出现第一行、没有第二行 → 卡在 `idt_install()` 附近
- 停在 `physical memory manager ready` 或 `paging: higher-half` 之前 → 内存初始化的问题（E820 地图、页表），用 `make shot` 看屏幕上的异常信息
- 启动日志（二十一行）都出现了、打字没反应 → 确认焦点在 QEMU 窗口里；仍不行就是键盘中断（IRQ1）的问题
- 启动日志都有、终端里有命令输出、但屏幕上没有 → 问题在 `vga.c`（显存写入）

**挂一块测试硬盘**：`make run` 只挂启动盘。想试硬盘命令，先生成测试盘，再手动启动 QEMU：

```bash
python3 gen_testdisk.py build/testdisk.img 64
```

然后在 QEMU 命令里加上 `-drive format=raw,file=build/testdisk.img,index=1`，进系统后 `disks`、`diskcheck ata1 0 131072`。
`./test-boot.sh` 会自动生成并挂上测试盘。

### 画面看不到怎么办：`make shot`

`make run` 的画面是让 macOS 的「屏幕共享」去连 QEMU 的 VNC 端口。如果屏幕共享
连不上（或者你根本不想开窗口），用这个：

```bash
make shot
```

它会**绕开所有 VNC 客户端**：直接让 QEMU 自己把显存渲染成图片，转成 PNG 存到
`build/screen.png`，然后用「预览」打开。同时终端里会打印 CPU 状态、`0xB8000`
的屏幕文字、以及 COM1 串口输出。

### 验证 IDT 真的生效

在 `kernel.c` 的 `kmain()` 里，把那行 `int $0x0` 的注释取消、重新编译运行，
终端会多打印一行：

```
zeroAOS kernel: CPU exception -> Division By Zero at EIP 0x0000131A
system halted.
```

（v0.8 起屏幕上也会用红字显示同样的内容）

然后安全停机，而不是像以前那样 QEMU 窗口直接静默重启（没有 IDT 的情况下
触发异常会变成三重故障）。

## 版本记录

- **v0.1** — 直接开机 → 清屏 → 停机，屏幕保持纯黑，无任何画面或文字
- **v0.2** — 新增串口（COM1）调试输出，不影响屏幕观感，仅在终端可见，用于验证内核是否正常运行到哪一步
- **v0.3** — 新增 IDT 异常处理（`idt.c`/`idt.h`/`isr.asm`），捕获 0~31 号 CPU 异常并打印到串口后安全停机，
  不再因为未处理的异常导致虚拟机静默三重故障重启
- **v0.4** — 上游修了两处正确性：① Makefile 补齐/校验 `kernel.bin` 到 `KERNEL_SECTORS` 大小；
  ② `boot.asm` 去掉多余的 `sti`，整个实模式阶段保持中断关闭（**这一版没有收到源码**）
- **v0.5** — 新增 PIC 重映射（`pic.c`/`pic.h`）+ IRQ0~15 入口，把硬件中断号挪到 32~47 避开 CPU 异常号；
  新增 `io.h`；附带上游自带的 `test-boot.sh`
- **v0.5.1** — 本地修正版：修掉 17/21/29/30 号异常的错误码分类；
  引导层补 `cli`；镜像补零到 512 KB 兼容 AHCI；Makefile 改成 macOS 原生；
  `test-boot.sh` 改成跨平台
- **v0.6** — 新增 PIT 定时器（`pit.c`/`pit.h`）：通道 0 设成 100 Hz，解除 IRQ0 屏蔽并 `sti`，
  每 100 个 tick 往串口打一行 `timer tick`；`elf_to_bin.py` 替代会卡住的 `zig objcopy`；
  `test-boot.sh` 改成必须等到 tick 出现才算通过
- **v0.6.1** — 底层修正，运行行为不变：构建时检查内存上限（含 `.bss`）；`entry.asm` 清零 `.bss`；
  中断入口 `cld`；处理 IRQ7/15 伪中断；`KERNEL_SECTORS` 只维护一处；构建可移植 + GitHub Actions 自动测试
- **v0.7** — 新增 PS/2 键盘驱动（IRQ1）：Shift / Caps Lock / 退格 / 回车，字符回显到串口，回车打印整行；
  去掉每秒一行的 `timer tick`；测试改用 QEMU `sendkey` 自动按键
- **v0.8** — 屏幕文字输出（80×25、滚屏、光标）+ 内核命令行（`help` / `clear` / `echo` / `uptime` / `mem` / `version`）；
  屏幕和串口同步输出；异常信息显示在屏幕上；测试直接读显存核对屏幕内容
- **v0.9** — 内存管理：引导扇区改用 LBA 读盘、要 E820 内存地图、把内核搬到 1MB；物理页分配、
  分页（第 0 页不映射，空指针直接报错）、内核堆 `kmalloc` / `kfree`；`memtest` 自检；禁用 SSE 代码生成
- **v0.10** — 开启 FPU / SSE2，数学函数，`cpu` / `mathtest` / `bench`；核心代码与浮点代码分开编译；
  核心代码按 486 生成指令（修正：v0.6 ~ v0.9 实际要求 Pentium Pro 以上）
- **v0.10.1** — 开机时间改用 TSC（满负荷时数中断会丢，实测最多慢 19%）；堆释放时归还末尾多余的页
- **v0.11** — 块设备接口 + ATA PIO 硬盘驱动（支持 LBA48），只读；`disks` / `diskread` / `diskcheck` / `diskbench`；
  QEMU 里读盘约 7–8 MB/s。AHCI / NVMe 以后加
- **v0.12** — 感知层：中断、键盘、堆、物理页、缺页、CPU 空闲时间等 18 个计数器，时钟中断里每 100 毫秒采样一次，
  事件日志；按需分页区（缺页现场补页、不再停机）；`metrics` / `events` / `telstream`
- **v0.13** — 工具层：11 个工具、4 级权限、内核绘制的确认框（只认物理键盘、丢弃提前敲好的键、20 秒超时）、
  开发者模式、审计日志；`heap_check` / `pmm_check` 诊断；`inject_fault` 故障注入。Agent 以后只能通过这一层做事
- **v0.13.1** — 复审修正：`spin` 参数越界读、故障注入后 `memtest` 误报、确认框文字截断等 4 处（另 1 处复测后撤回）
- **v0.13.2** — 全量复审 + 8 组压力测试，修 14 处：堆扩张失败吞页、页表不回收、Ctrl 组合键漏字符、遥测流粘连、
  引导扇区验证 A20、栈哨兵与水位（`stack_check`）等
- **v0.14** — 桥接协议内核侧：串口接收（IRQ4，115200）、最小 JSON、hello / call / confirm / result / event / verdict；
  串口调用走同一个工具层，确认框只认物理键盘；`bridge_test.py` 扮演宿主机走 35 步协议
- **v0.15** — 高半内核：内核搬到 `0xC0100000`，物理内存映射到 `0xC0000000` 起（窗口 768MB），0 ~ 3GB 留给用户态；
  堆挪到 `0xF0000000`、按需分页区挪到 `0xF8000000`；`memtest` 26 项（新增低地址不再映射、显存经窗口可达）
- **v0.15.1** — 新增 `shutdown`：写 ACPI PM1a_CNT 让宿主机断电（QEMU pc / q35 实测都能关），ACPI 不可用时退化成停机；`io.h` 新增 `outw`
- **v0.16** — 用户态：GDT 加 ring 3 段 + TSS，`int 0x80` 系统调用（exit / write / getkey / uptime / tool / sleep）；用户页带 USER 位、指针校验；
  ring 3 里缺页 / 非法指令只杀程序、回 shell；`run` / `run fault` 跑内嵌的 ring 3 程序
- **v0.17** — 抢占式调度：每个任务独立 8KB 内核栈 + 16MB 虚拟窗口，30ms 时间片轮转；
  shell 等键盘时让出 CPU、有按键立刻回来；FXSAVE/FXRSTOR 浮点上下文；`run` 变后台任务，新增 `jobs` / `kill`
- **v0.18** — 图形模式：boot 用 VBE 切 1024×768×32，内核映射 LFB，文字控制台画到帧缓冲；
  `gfx` 命令演示渐变 / 矩形 / 圆；测试用 `screendump` 抓帧缓冲逐像素校验
- **v0.19** — 桌面：PS/2 鼠标（IRQ12）+ 两个窗口，拖动 / 焦点 / ESC 回命令行；
  开机默认画深色渐变背景，不再黑底文字；`desktop` / `wminfo` 命令
- **v0.20** — USB 平板：PCI 找 UHCI、端口复位与枚举、HID 中断 IN 读绝对坐标；
  桌面优先用绝对指针（UTM 的 usb-tablet），PS/2 作回退
- **v0.20.1** — 双缓冲合成：桌面画后台缓冲、按脏区拷前台，拖动不再闪；
  窗口阴影 / 标题栏 / 任务栏 / Exit 按钮；ESC、q、Exit、60 秒空闲四路退出，不会被锁在桌面
- **v0.20.2** — `AUTO_DESKTOP=1`：开机直接进桌面，退出即 shell；默认构建仍从命令行开始
- **v0.21** — 第一次联网：legacy virtio-net + ARP / IPv4 / ICMP / UDP / DNS；
  `net`、`ping <ip>`、`dns <name>`；还没有 TCP/TLS，不能浏览网页
- **v0.22.1** — 拖动顺滑：预渲染无窗场景 + 窗口精灵，拖动只做内存拷贝；
  标题文字透明背景，窗口周围不再有背景残影
- **v0.23** — 宿主侧 Agent 循环接进协议 v1：`agent/` 可握手、拿工具清单、
  调用工具（scripted / OpenAI 兼容后端）；桌面模式下桥接也由桌面循环轮询
- **v0.24** — 终端-first 图形界面：开机进桌面，命令行变成 Terminal 窗口；
  管理 API（HTTP `/v1/*`）+ MCP stdio，AI 可列/调工具、跑 Agent 循环
- **v0.25** — 设置 app + 桌面应用化 + 观感重做：
  内核 10 键设置表，设置 app 分 Theme / Developer / API / Widgets 四个页签（主题、强调色、网格、
  开发者选项、UDP API 开关、时钟 / 系统状态小部件）+ `settings` 命令 / 工具（工具 13 → 14）；
  桌面变成应用启动器——开机只有 Terminal / Settings 两个圆角图标，单击启动、`x` 关闭、任务栏作第二入口；
  观感重做：渐变 + 96px 网格 + 柔光背景，圆角渐变图标 + 标签阴影，8px 圆角窗口 + 12 层柔化阴影，
  渐变任务栏；长按图标 450ms 拖动、松手吸附 16px 网格（短按仍启动）；
  设置与图标位置只在内存，重启回默认；版本串统一 v0.25
- **v0.25.1** — 小优化版：内核扩容 + 设置键盘导航 + 时钟 24h / 时区：
  `KERNEL_SECTORS` 256 → 384（内核上限 128 KB → **192 KB**；v0.25 的内核真实体积 127,560 字节，
  这一版 130,072 字节，离旧的 131,072 字节上限只剩 1,000 字节）；引导层读盘缓冲区上限 1150 扇区，384 安全，镜像仍补零到 512 KB；
  设置 app 加键盘导航（←/→ 切页签、↑/↓ 选行、回车 / 空格切值、`r` 恢复默认、Tab 换页、ESC 关设置窗口，
  鼠标操作保留）；时钟控件新增 24 小时制 / 时区（`clock_24h` / `clock_tz`，设置共 12 键，时区
  UTC / UTC+1 / UTC+3 / UTC+5:30 / UTC+8 / UTC-5 / UTC-8，跨天自动进位）；版本串统一 v0.25.1
- **v0.26** — 持久化第一版：ATA 写盘 + 启动盘配置扇区，不再"重启回默认"：
  `ata.c` 加 PIO 写（`WRITE SECTORS` `0x30` / 扩展 `0x34`，写完发 `FLUSH CACHE` `0xE7`）；
  `blockdev.c` / `.h` 加 `write` 函数指针和 `blockdev_write()` / `blockdev_writable()`；
  新增 `persist.c` / `persist.h`——启动盘 `ata0` 的 **LBA 1000** 保留扇区存 **512 字节**配置
  （8B magic `"zeroAOS1"` + 版本 + checksum + 12 个设置值 + 2 个图标 x/y）；
  开机 `persist_init()` 校验后逐键恢复（`settings_restore()`，不记事件、不再触发保存），
  进桌面时恢复图标坐标；`settings_set()` / `settings_reset()` / 拖完图标自动落盘；
  没有可写启动盘或校验不通过时静默退回内存模式。审计日志落盘、完整文件系统留 v0.27
- **v0.27** — 桌面观感 v2：`wm.c` 加壁纸缓存——背景的渐变 / 96px 网格 / 右上柔光开机算一次，
  存进 **3 MB** 缓冲，之后每帧只做 blit；桌面图标 4×4 超采样抗锯齿 + 鼠标悬停反馈；
  `gfx.c` 行 / 精灵拷贝从 `memcpy`（`rep movsb`）改成 32 位字循环
- **v0.28** — AOS 双层 Agent + macOS 观感 + 4 个基础应用：
  架构上把系统分成「顶层 Agent（意图 / 规划）→ 应用程序 → OS Agent（操作系统本身）」——
  新增 `agent_service.c` / `.h`（应用登记 + `agent_request()` 统一入口 → `tools_invoke()`）、
  `os_agent.c` / `.h`（`report` / `optimize` / `policy` + `os_agent_tick()` 每秒资源观察、
  优化仍只是判断与建议）、`speaker.c` / `.h`（PIT 通道 2 扬声器）；
  桌面窗口改成 macOS 风格：交通灯（红关 / 黄最小化 / 绿最大化）、标题居中、窗口圆角改 4×4 超采样 AA；
  基础应用 2 → 4，新增 **Preview**（3 张程序化图片，左右翻页 / 方向键）和 **Player**
  （3 首内置旋律，空格播放 / 暂停、切歌、进度条）；持久化扇区升到版本 2，图标坐标 2 → 4；
  沿用 v0.27 的 3 MB 壁纸缓存与 32 位字行拷贝（整屏重绘约 150ms → 86ms，TCG）；
  新命令 `agent` / `aos`、新工具 `os_agent`（工具 14 → 15）；版本串统一 v0.28
- **v0.29** — virtio-gpu 2D 显示后端：根治 UTM 里 virtio-vga 的花屏：
  新增 `virtio_gpu.c` / `.h`——支持 **legacy + modern virtio-pci** 两条路径
  （modern 走 capability 列表的 common / notify / device 区域、ack `VIRTIO_F_VERSION_1`、
  `queue_desc` / `queue_driver` / `queue_device` + `queue_enable`、按
  `queue_notify_off × notify_off_multiplier` 通知）；
  `gfx.c` 的 `gfx_gpu_start()` 把双缓冲**后台缓冲 attach 成 GPU 资源**，
  脏区用 `TRANSFER_TO_HOST_2D` + `RESOURCE_FLUSH` 扫描输出，`gfx_present()` /
  `gfx_present_all()` 在 GPU 模式下不再 CPU 拷前台；
  **没有 virtio-gpu 时回退 VBE LFB**，行为与 v0.28 一致；绘制仍是 CPU 逐像素（2D only，无 virgl / 3D）；
  新增 `test-gpu.sh`（4 项：modern 初始化 / host display / 图标像素 / Exit 像素）；版本串统一 v0.29
- **v0.30** — 内存支持从 768MB 扩到 4GB - 1MB：
  `pmm.h` 的 `PHYS_LIMIT` `0x30000000`（768MB）→ `0xFFF00000`（**4GB - 1MB**，32 位非 PAE
  页表能表示的物理地址上限），新增 `PHYS_WINDOW`（直接映射窗口，仍是 **768MB**）和
  低地址分配器 `pmm_alloc_low_page()` / `pmm_low_pages()`；
  `pmm.c` 的 E820 记录裁剪和 `max_addr` 上限抬到 4GB - 1MB，位图按 4GB 规模准备（最大约 **128KB**），
  `pmm_alloc_page()` 从整张位图分配，**可能返回 768MB 以上的页**；
  `paging.c` 的直接映射只映射到 `min(pmm_max_addr, 768MB)`，页目录 / 页表改用 `pmm_alloc_low_page()`；
  `memtest.c` / `demand.c` 这些要用 `P2V()` 的调用者改用低地址页；
  `heap.c` 堆扩张、`gfx.c` 后台 / 合成缓冲仍走 `paging_map()`，所以能用 768MB 以上的物理页；
  启动日志新增 `memory: PMM supports up to 4GB - 1MB, direct map window 768MB`；
  `mem` 命令显示真正统计到的可用页数（32MB≈7.8k 页、1GB≈26 万页、q35 4GB≈52 万页）；
  `test-boot.sh` 的 E820 对账上限改到 4GB - 1MB；版本串统一 v0.30
- **v0.31** — 最小文件系统：flat namespace + 连续块分配：
  新增 `fs.c` / `fs.h`——启动盘 `ata0` 的 **LBA 400 起 600 个扇区**（400..999，约 300KB）
  放文件系统，不碰内核（LBA 1..384）和持久化配置扇区（LBA 1000）：
  **超级块**（magic `"zeroAOSf"` + version 1 + 布局参数 + checksum，一整个扇区）、
  **32 个 inode × 64 字节**（LBA 401..404）、**数据块位图**（LBA 405）、
  **594 个数据块 × 512B ≈ 297KB**（LBA 406..999）；文件按**连续块**分配，写文件先释放旧块
  再找一段够长的连续空闲块；文件名最长 31 字节、不能含空格 / `/` / `\`；
  API `fs_init` / `fs_format` / `fs_list` / `fs_create` / `fs_write_file` / `fs_read_file` /
  `fs_delete` / `fs_exists` / `fs_info`；新增 `fscmd.c` / `fscmd.h` 注册
  `ls` / `cat` / `write` / `rm` / `mkfs` / `fsinfo` 六条命令；
  `kernel.c` 在 `settings_init()` / `persist_init()` 之后调用 `fs_init()`，超级块无效时自动格式化
  并打印 `fs: no valid superblock, formatting`，可用时打印
  `fs ready (600 sectors, 32 inodes)`；没有可写 `ata0`（q35 AHCI）时文件系统不可用；
  新增 `test-fs.sh`（9 项，同一镜像两次启动验证文件还在）；没有子目录 / 权限 / 时间戳 /
  journal / fsck；版本串统一 v0.31
- **v0.31.1** — 文件系统增强 + exec + App 读文件 + UTM 黑屏修复：
  `fs.c` 新增 `fs_seed_demo()`：首次格式化后自动写入 **`hello.bin`**（534B，ring 3 flat binary）、
  **`demo.img`**（9220B：4B 头 u16 宽 64 / 高 48 + 64×48 RGB 日落图，太阳 255,226,150）、
  **`song.txt`**（63B：8 行 `freq dur`）；已存在 `hello.bin` 则跳过，`mkfs` 后会重新 seeding；
  `builtin_tools.c` 新增 5 个文件系统工具 `fs_list` / `fs_read`（只读）、`fs_write`（可撤销）、
  `fs_delete`（破坏性）、`fs_info`（只读），**工具 15 → 20**；
  `shell.c` 新增 `exec <file>`：从文件系统读 flat binary（8KB 缓冲）→ `sched_spawn()` 进 ring 3
  后台执行，成功打印 `[task N] exec <file> started; type 'jobs' to list`；
  `wm.c` 新增 `load_app_files()`：读 `demo.img` / `song.txt`，Preview 第 1 张图、Player 第 1 首曲
  优先用文件内容，标签分别显示 `demo.img` / `song.txt`（读不到回退内置内容）；
  `gfx.c` 在 GPU 模式下同时把脏区镜像到 VBE LFB（修复 UTM 里 virtio-vga 黑屏，
  该修复先在 v0.31-fs 验证）；`test-fs.sh` 扩到 **14 项**（seeding / exec / 工具读写 / 重启持久化），
  `test-apps.sh` 预览项改核对 `demo.img` 太阳颜色；没有子目录 / 权限 / 时间戳 / journal / fsck；
  版本串统一 v0.31.1
- **v0.32（当前）** — Browser 应用 + 鼠标移动花屏修复：
  新增 `browser.c` / `browser.h`（本地页面浏览器）：`aos://home` / `aos://about` 内置页，
  `fs://name` 从文件系统读；HTML 子集 `h1` / `h2` / `p` / `li` / `a` / `br` + 5 个实体，
  行宽 **78** 字符、最多 64 行 / **8** 个链接；URL 栏 + **H**（首页）/ **R**（重载）按钮，
  键盘 `h` / `r` / `j` / `k` / 空格 / `1-8`，鼠标点按钮 / 链接；串口打印
  `browser: open <url> (<lines> lines, <links> links)`；
  `fs.c` 的 `fs_seed_demo()` 增加 `home.html` / `about.html` 两个演示页，seeding 列表变成 5 个文件；
  `wm.c` 的 `N_WINS` / `N_ICONS` 4 → 5：桌面第 5 个图标 Browser（地球 sprite，默认 x=448, y=620）、
  第 5 个窗口（660×500，打开时加载 `aos://home`）、任务栏第 5 个按钮；
  **鼠标移动花屏修复**：不再做小矩形局部重绘（壁纸缓存的局部 blit 会把区域刷黑、形成黑色拖影），
  改为 `full_redraw()` 整屏重绘；图标位置仍只恢复前 4 个（`PERSIST_ICONS=4`）；
  新增 `test-browser.sh`（5 项），`test-fs.sh` 的 seeding 断言改为 5 个文件；版本串统一 v0.32

## 版本档案：`versions/`

**每个版本的源码 + 上游原始压缩包 + 测试结果，都放在一起。**

```
versions/
├── README.md                     ← 版本总表 + 测试方法说明（先看这个）
├── build-and-test.sh             ← 可复用：重建任意版本并抓串口日志
├── v0.1-hello/                   ← 源码 + 截图 + 测试记录
├── v0.2-serial/
├── v0.3-idt/                     ← 含上游原始 zip（7 个文件）
├── v0.4-nosource/                ← 没收到源码，如实标注
├── v0.5-pic/                     ← 含上游原始 zip（9 个文件）
├── v0.5.1/                   ← v0.5.1 快照 + isr.asm.diff
├── v0.6-pit/                 ← v0.6 快照
├── v0.6.1/                   ← v0.6.1 快照
├── v0.7-keyboard/            ← v0.7 快照
├── v0.8-shell/               ← v0.8 快照
├── v0.9-memory/              ← v0.9 快照
├── v0.10-float/              ← v0.10 快照
├── v0.10.1/                  ← v0.10.1 快照
├── v0.11-disk/               ← v0.11 快照
├── v0.12-telemetry/          ← v0.12 快照
├── v0.13-tools/              ← v0.13 快照
├── v0.13.1/                  ← v0.13.1 快照
├── v0.13.2/                  ← v0.13.2 快照
├── v0.14-bridge/
├── v0.15-highhalf/
├── v0.15.1/
├── v0.16-usermode/
├── v0.17-sched/
├── v0.18-gfx/
├── v0.19-mouse/
├── v0.20-usb/
├── v0.20.1/
├── v0.20.2/
├── v0.21-net/
├── v0.22.1/
├── v0.23-agent/
├── v0.24-api/                 ← 终端 + HTTP 管理 API + MCP 快照
├── v0.25-settings/     ← 设置 app（四页签）+ 桌面应用化 + 观感 + 长按拖动快照
├── v0.25.1/            ← v0.25.1 快照：内核扩容到 192 KB + 设置键盘导航 + 时钟 24h / 时区
├── v0.26-persist/      ← v0.26 快照：持久化（ATA 写 + 启动盘 LBA 1000 配置扇区）
├── v0.27-desktop/      ← 桌面观感 v2（壁纸缓存 + 图标悬停）
├── v0.28-macos/        ← AOS 双层 Agent + macOS 观感 + 4 个基础应用
├── v0.29-gpu/          ← virtio-gpu 2D 显示后端（UTM virtio-vga 花屏根治）
├── v0.30-mem/          ← 内存支持扩到 4GB - 1MB（直接映射窗口仍 768MB）
├── v0.31-fs/           ← 最小文件系统（flat namespace + 连续块分配）
├── v0.31.1/            ← 上一版：文件系统增强 + exec + App 读文件 + UTM 黑屏修复
├── v0.32-browser/      ← 当前版本：Browser 应用 + 鼠标移动花屏修复
└── experiments/                  ← 不属于版本线的独立实验（图形模式画圆环）
```

每个版本目录里都有一个 **`TEST-RESULTS.md`**，记录：这一版是什么、测了什么、
结果如何、查出了什么缺陷、证据文件在哪。

`serial-output.txt` 是用该版本**自己的源码**重新构建并启动后抓取的原始串口输出。

复现方式随版本而变：早期版本（内核不超过 40 扇区、只有 `kernel` / `idt` / `pic` 等少数模块）
可以用 `./versions/build-and-test.sh <版本目录名>` 重新构建；v0.13 之后模块数到 30+、内核预留
192 KB，该脚本跑不了，请直接用版本目录里的 `./test-boot.sh`（详见 [`versions/README.md`](versions/README.md)）。

## 兼容性：为什么镜像要补零到 512 KB

`make` 构建出来的 `build/os-image.bin` 实际内容只有约 **197 KB**（512 字节引导扇区 + 补齐到
192 KB 的内核；v0.25.1 实测 197,120 字节，v0.16 时只有约 71 KB 的内核），但**会被补零到 512 KB**。

原因是磁盘控制器的世代差异：

| 控制器 | QEMU 机型 | 对约 197 KB 的镜像 |
|---|---|---|
| **IDE / PATA**（1986） | `-M pc`（i440FX + PIIX，1996） | ✅ 接受 |
| **AHCI / SATA**（现代） | `-M q35`（Q35 + ICH9，2009） | ❌ **拒绝启动** |

AHCI 路径下 SeaBIOS 要按容量推算磁盘几何，盘太小会推算失败，于是它认为
"这不是一块可启动的盘"，**连引导扇区都不载入** —— 表现是静默黑屏，一个报错都没有。
实测阈值：≤256 KB 失败，≥512 KB 成功。

**现代真机和现代虚拟机用的都是 AHCI**，所以这不是冷门机型的怪癖，而是真实的可移植性问题。
补进去的全是零，不影响引导层真正读取的那 384 个扇区（`KERNEL_SECTORS`，见 Makefile）。

> v0.26 起，这片补零区里的 **LBA 1000** 被用作持久化的配置扇区（设置 + 图标位置），
> 详见 [`docs/persistence-design.md`](docs/persistence-design.md)。内核只用前 384 个扇区，
> 所以 1000 这个位置目前是安全的；以后内核涨过 1000 个扇区时要换地址。
> v0.28 起扇区版本升到 **2**、图标坐标 **2 → 4 个**（布局见
> [`release-notes/v0.28.md`](release-notes/v0.28.md)）。
> v0.31 起补零区里的 **LBA 400..999**（600 扇区）被最小文件系统占用，同样依赖
> 「内核只占前 384 个扇区」这个前提；以后内核涨过 400 个扇区时文件系统要换地址。

实测（补零后）：

```
pc    成功 15 / 15
q35   成功 15 / 15
```

至于读盘方式：`boot.asm` 从 v0.9 起已经改成 **LBA 扩展读（`AH=42h`）**，不再依赖柱面 / 磁头 / 扇区几何。
但注意：**这修不了上面这个启动问题** —— AHCI 拒绝启动时引导扇区压根没被执行，里面写什么都无所谓；
补零解决的是"BIOS 肯不肯把这块盘当成可启动的盘"，LBA 解决的是"容量与几何寻址"。两件事互不替代。

## 已修复的问题

### 进保护模式前缺 `cli`（v0.3 之后修复）

原来 `boot.asm` 在 `sti` 之后、进保护模式之前没有关中断。此刻 IDT 寄存器里还是
实模式的中断向量表（基址 0、长度 0x3FF），而保护模式会按"描述符"格式解析它 ——
全是垃圾。上电后第一个时钟中断（IRQ0，约每 55ms 一次）一到就会三重故障重启。

现在 `lgdt [gdt_descriptor]` 之后加了一条 `cli`（地址 0x25，正好在 `mov cr0, eax` 之前）：

```
0x20  lgdt word [0x7caf]
0x25  cli                  ← 新增
0x26  mov eax,cr0
0x2D  mov cr0,eax
0x30  jmp word 0x8:word 0x7cb5
```

> 注意：`cli` 只屏蔽可屏蔽中断。CPU 异常（除零、缺页……）不受 IF 影响，
> 所以在 `idt_install()` 建好 IDT 之前，异常仍然会导致三重故障 —— 这是设计如此。

## 下一步做什么

路线按"一版一个目录 + 测试通过再发布"推进，细节写在设计文档里：

| 顺序 | 内容 | 文档 |
|---|---|---|
| 下一步 | **v0.32.1 分辨率和性能小优化**：分辨率适配、计时精度，以及把鼠标移动的整屏重绘换成真正的脏矩形优化（v0.32 为修花屏先整屏重绘） | [`docs/aos-architecture.md`](docs/aos-architecture.md) |
| 已做 | **v0.32 Browser 应用 + 鼠标移动花屏修复**：第 5 个桌面应用（aos:// / fs:// 本地页、HTML 子集、78 列 / 8 链接、H/R 工具栏、键盘 + 鼠标）、`home.html` / `about.html` 演示页、鼠标移动改整屏重绘修黑色拖影 | [`release-notes/v0.32.md`](release-notes/v0.32.md) |
| 已做 | **v0.31.1 文件系统增强**：首次格式化 seeding（`hello.bin` / `demo.img` / `song.txt`）、5 个 fs 工具（工具 15 → 20）、`exec <file>` 从文件系统进 ring 3、Preview / Player 读文件、GPU 模式镜像到 VBE LFB 修 UTM 黑屏 | [`release-notes/v0.31.1.md`](release-notes/v0.31.1.md) |
| 已做 | **v0.31 最小文件系统**：启动盘 LBA 400 起 600 扇区的 flat namespace，32 inode / 594 数据块 / 连续块分配；`ls` / `cat` / `write` / `rm` / `mkfs` / `fsinfo`；没有子目录 / 权限 / 时间戳 / journal | [`release-notes/v0.31.md`](release-notes/v0.31.md) |
| 已做 | **v0.30 内存支持扩到 4GB - 1MB**：PMM 位图覆盖 4GB、分配可拿到 768MB 以上的物理页；直接映射窗口仍 768MB，新增低地址分配器给页表 / P2V 用户；`mem` 显示真正可用的页数；32 位非 PAE 的上限就是 4GB | [`release-notes/v0.30.md`](release-notes/v0.30.md) |
| 已做 | **v0.29 GPU 显示后端（virtio-gpu 2D）**：guest 后台缓冲 attach 成 GPU 资源，TRANSFER_TO_HOST_2D + RESOURCE_FLUSH 扫描输出，UTM 里 virtio-vga 不再花屏；无 GPU 时回退 VBE LFB | [`release-notes/v0.29.md`](release-notes/v0.29.md) |
| 之后 | **用户态进程管理**：v0.31.1 的 `exec` 已能跑文件系统里的 flat binary；之后补 `fork` / `wait`、按程序配额、任务退出码与回收、更完整的程序加载 | [`docs/aos-architecture.md`](docs/aos-architecture.md) |
| 之后 | **OS Agent 优化动作真正执行 + 文件系统增强**：把 `os_agent_tick()` 的阈值判断变成真正的内存回收 / 调度配额 / 刷新率策略；文件系统补子目录 / 崩溃一致性 / 审计日志落盘 | [`docs/aos-architecture.md`](docs/aos-architecture.md) |
| 之后 | **Agent 搬进 zeroAOS（阶段 A）**：协议从串口换成系统调用；模型推理在用户态运行 | [`docs/agent-bridge-protocol.md`](docs/agent-bridge-protocol.md) |
| 之后 | **64 位（长模式）**：更大地址空间，支持 3B 以上的模型 | 同上 |

短期还可以做的小事：

- GPU / 显示继续补：v0.29 只做 2D（绘制还是 CPU 逐像素），现代 virtio-gpu 的增量刷新（光标 / 窗口拖动）还要统一到同一条 flush 通道；legacy 路径没有实测设备可测
- 内存继续补：v0.30 把 PMM 和可映射分配的上限抬到 4GB 以下；超过 4GB 要 PAE / 64 位，直接映射窗口仍是 768MB，`memtest` 还只验证低地址页、没有专门的高地址自检
- 持久化继续补：设置 / 图标坐标仍占 LBA 1000 一个扇区；审计日志落盘可以接到 v0.31 的文件系统上（现在还没接）；写盘没有原子性 / 双份备份
- 文件系统继续补：v0.31.1 有了 seeding / 5 个 fs 工具 / exec / App 读文件，但仍只有单层目录 + 连续块分配，没有子目录 / 权限 / 时间戳 / journal / fsck；删删写写会碎片化；`cat` 和 `exec` 一次最多读 8KB；只支持启动盘 `ata0`（q35 AHCI 不可用）
- Browser 继续补：v0.32 只支持本地页（`aos://` / `fs://`），没有 TCP / HTTP；HTML 子集无 CSS / JS / 图片 / 表格；图标位置只持久化前 4 个（Browser 图标重启回默认）；鼠标移动目前整屏重绘，待 v0.32.1 做脏矩形优化
- 桌面继续补：应用有五个（含 Browser），但没有开始菜单 / 应用列表；图标能拖动但不能重命名 / 自动排布，窗口还差缩放（分辨率 / 计时精度留 v0.32.1）
- 圆角 / 阴影 / 柔光都是 CPU 逐像素整数 alpha 混合画的；v0.27 起已有 3 MB 壁纸缓存 + 32 位字行拷贝，v0.28 又把窗口圆角改成 4×4 超采样；v0.29 换了显示后端（绘制本身没变），整屏重绘仍约 86ms（TCG），还能再找更省的画法
- 设置窗口的键盘导航只覆盖设置 app，还没有全桌面统一的 Tab / 焦点模型（其他窗口仍只认鼠标）
- 背景主题只管桌面背景、终端颜色只管文字，还不是完整的主题系统
- 把 CI 里的 QEMU / clang 版本固定下来，避免上游升级导致测试结果漂移
- 用户态继续补齐：`fork` / `wait`、按程序单独配额、把工具调用从 ring 3 走完整的审计链
