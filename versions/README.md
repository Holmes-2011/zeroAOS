# zeroAOS 版本档案

这个目录按版本存放 zeroAOS 的**源码 + 上游原始压缩包 + 测试结果**，一个版本一个文件夹。

当前版本是 `v0.32-browser/`；工程根目录只放 `README.md` 和 `LICENSE`，其余目录是历史版本快照。

---

## 版本总表

| 目录 | 上游版本号 | 新增内容 | 源码齐全 | 启动测试 | 结论 |
|---|---|---|---|---|---|
| `v0.0.1-bootloader/` | V0.0.1 | 项目起点：只有引导层 | 只有 `boot.asm` | **2×2 对照实验** | ❌ **原版会三重故障重启** |
| `v0.1-hello/` | 未标注 | 文本模式打印 Hello | 只有 `kernel.c` | **10/10** | ✅ 能跑（修了两个缺陷之后） |
| `v0.2-serial/` | v0.2 | COM1 串口调试输出 | 只有 `kernel.c` | 通过 | ✅ 能跑 |
| `v0.3-idt/` | v0.3 | IDT 异常处理 | **齐全**（含上游 zip） | **50/50**（修后） | ✅ 能跑 |
| `v0.4-nosource/` | v0.4 | 补齐校验 + 去掉多余 sti | **未收到源码** | 未测 | ⚠️ 只有说明，没有文件 |
| `v0.5-pic/` | v0.5 | PIC 重映射 + IRQ 入口 | **齐全**（含上游 zip） | 通过 | ✅ 能跑，但查出 4 处错误码分类错误 |
| `v0.5.1/` | —（本地修正版） | 修掉那 4 处 + 引导层/构建修正 | 齐全 | **32/32 向量 + 回归全过 + 60 秒浸泡** | ✅ 上一版快照 |
| `v0.6-pit/` | —（本地新增） | PIT 定时器 100 Hz + IRQ0 计数 | 齐全 | **pc 10/10、q35 10/10，10.5 秒 10 次 tick** | ✅ 上一版快照 |
| `v0.6.1/` | —（本地修正版） | 内存上限检查、`.bss` 清零、`cld`、伪中断、可移植构建 | 齐全 | **pc 10/10、q35 10/10 + 2 组对照实验** | ✅ 上一版快照 |
| `v0.7-keyboard/` | —（本地新增） | PS/2 键盘（IRQ1）+ 行输入回显 | 齐全 | **pc 10/10、q35 10/10（sendkey 自动按键）+ 压力测试 + 2 组对照实验** | ✅ 上一版快照 |
| `v0.8-shell/` | —（本地新增） | 屏幕文字输出 + 内核命令行 | 齐全 | **pc 10/10、q35 10/10（22 项检查，含显存核对）+ 16/64/128 MB + 2 组对照实验** | ✅ 上一版快照 |
| `v0.9-memory/` | —（本地新增） | 内核搬到 1MB + 物理页分配 + 分页 + 内核堆 | 齐全 | **pc 10/10、q35 10/10（31 项检查）+ 4MB~4GB 共 7 种配置 + 6 组对照实验** | ✅ 上一版快照 |
| `v0.10-float/` | —（本地新增） | FPU / SSE2 + 数学函数 + 速度实测 | 齐全 | **pc 10/10、q35 10/10（43 项检查）+ 486 / Pentium / Pentium III + 3 组对照实验** | ✅ 上一版快照 |
| `v0.10.1/` | —（本地修正版） | 时钟改用 TSC + 堆归还内存 | 齐全 | **pc 10/10、q35 10/10（45 项检查）+ 486 / Pentium / Pentium III + 时钟新旧对比** | ✅ 上一版快照 |
| `v0.11-disk/` | —（本地新增） | 块设备接口 + ATA PIO 硬盘驱动 | 齐全 | **pc 10/10（57 项）、q35 10/10（52 项）+ 64MB 全盘校验 + 143GB 处 LBA48 + 3 组对照实验** | ✅ 上一版快照 |
| `v0.12-telemetry/` | —（本地新增） | 感知层：计数器 + 采样 + 事件日志 + 按需分页 | 齐全 | **pc 10/10（73 项）、q35 10/10（68 项）+ 486 / Pentium III / 4MB / 128MB / 4GB + 3 组对照实验** | ✅ 上一版快照 |
| `v0.13-tools/` | —（本地新增） | 工具层：登记 + 权限 + 确认框 + 审计 | 齐全 | **pc 10/10（100 项）、q35 10/10（95 项）+ 486 / Pentium III / 4MB / 4GB + 4 组对照实验** | ✅ 上一版快照 |
| `v0.13.1/` | —（本地修正版） | 工具层复审修正 4 处（1 处复测撤回） | 齐全 | **pc 10/10、q35 10/10 + 模拟用户 10 轮（80 次确认框）** | ✅ 上一版快照 |
| `v0.13.2/` | —（本地修正版） | 全量复审 + 8 组压力测试，修 14 处 | 齐全 | **pc 10/10（104 项）、q35 10/10 + 2MB~4GB + 8 组对照实验 + 模拟用户 10 轮** | ✅ 上一版快照 |
| `v0.14-bridge/` | —（本地新增） | 串口桥接协议内核侧 | 齐全 | **协议 35/35；pc 140 / q35 135 项；486 / 2MB / 4GB；5 组对照实验** | ✅ 上一版快照 |
| `v0.15-highhalf/` | —（本地新增） | 高半内核：0 ~ 3GB 留给用户态 | 齐全 | **pc 140 / q35 135 项；486 / 2MB / 1GB / q35 4GB；模拟用户 10 轮；`memtest` 26/26** | ✅ 上一版快照 |
| `v0.15.1/` | —（本地修正版） | 新增 `shutdown`：ACPI 关机 | 齐全 | **pc / q35 全绿（含 shutdown 阶段）；ACPI 真实断电** | ✅ 上一版快照 |
| `v0.16-usermode/` | —（本地新增） | 用户态：ring 3 + int 0x80 系统调用 | 齐全 | **pc 151 / q35 146 / 486 146 / 2MB 147；用户态 7 项断言；模拟 10 轮** | ✅ 上一版快照 |
| `v0.17-sched/` | —（本地新增） | 抢占式调度：后台任务 + 命令行同时跑 | 齐全 | **pc 160 / q35 155 / 486 155 / 2MB 156；调度器 9 项断言；模拟 10 轮** | ✅ 上一版快照 |
| `v0.18-gfx/` | —（本地新增） | 图形模式：VBE 1024×768×32 + 帧缓冲控制台 | 齐全 | **pc 157 / q35 152 / 486 152 / 2MB 153；图形 3 项断言（像素校验）** | ✅ 上一版快照 |
| `v0.19-mouse/` | —（本地新增） | 桌面：鼠标 + 窗口 | 齐全 | **pc 160 / q35 155；桌面 3 项断言（拖动坐标 + 像素）** | ✅ 上一版快照 |
| `v0.20-usb/` | —（本地新增） | USB 平板：UTM 可用的绝对指针 | 齐全 | **pc 163（含 3 项 USB）/ q35 155（USB 跳过）；QMP 绝对坐标拖动** | ✅ 上一版快照 |
| `v0.20.1/` | —（本地修正版） | 双缓冲合成桌面 + 三重退出 | 齐全 | **pc 163/163；拖动无中间帧；ESC / Exit / q 退出** | ✅ 上一版快照 |
| `v0.20.2/` | —（本地修正版） | 桌面自启（AUTO_DESKTOP=1） | 齐全 | **默认构建 163/163；自启镜像开机进桌面、ESC 回 shell** | ✅ 上一版快照 |
| `v0.21-net/` | —（本地新增） | virtio-net + ARP/IPv4/ICMP/UDP/DNS | 齐全 | **pc 166/166（含 3 项网络）；ping 网关、DNS 解析** | ✅ 上一版快照 |
| `v0.22.1/` | —（本地修正版） | 拖动顺滑：场景/精灵预渲染 | 齐全 | **pc 166/166；拖动后 win0=190,146；截图无残影** | ✅ 上一版快照 |
| `v0.23-agent/` | —（本地新增） | 宿主侧 Agent 循环 + 可插拔后端 | 齐全 | **pc 166/166；Agent 脚本后端全部通过；桌面模式可调用** | ✅ 上一版快照 |
| `v0.24-api/` | —（本地新增） | 图形终端 + HTTP 管理 API + MCP | 齐全 | **内核 166/166；API 18/18；MCP 14/14；GUI 3/3** | ✅ 上一版快照 |
| `v0.25-settings/` | —（本地新增） | 设置 app + 桌面应用化 + 观感：内核 10 键设置表 / `settings` 命令与工具；设置 app 四页签（主题 / 开发者 / API / 控件）、桌面小部件（RTC 时钟 / 系统状态）；Terminal / Settings 变成桌面图标（单击启动、`x` 关闭）；渐变+网格+柔光背景、圆角图标与窗口、柔化阴影、渐变任务栏；长按图标 450ms 拖动、16px 吸附 | 齐全 | **pc 182/182；q35 171/171；2MB 178/178；1GB 182/182；q35 4GB 171/171；486 174/174；GUI 18/18；API 18/18；MCP 14/14** | ✅ 上一版快照 |
| `v0.25.1/` | —（本地优化版） | 内核扩容 + 设置键盘导航 + 时钟 24h / 时区：`KERNEL_SECTORS` 256 → 384（内核上限 128 KB → 192 KB）；`keyboard.c` 把方向键以 0x81~0x84 放进字符缓冲区，设置 app 键盘导航（←/→ 切页签、↑/↓ 选行、回车/空格切值、`r` 恢复默认、Tab 换页、ESC 关窗，鼠标保留）；时钟控件按 `clock_24h` / `clock_tz` 显示（12 / 24 小时制、7 个固定时区、跨天自动进位），设置键 10 → 12 | 齐全 | **pc 182/182；q35 171/171；2MB 178/178；1GB 182/182；q35 4GB 171/171；486 174/174；GUI 21/21；API 18/18；MCP 14/14** | ✅ 上一版快照 |
| `v0.26-persist/` | —（本地新增） | 持久化第一版：ATA PIO 写盘 + 启动盘 LBA 1000 配置扇区——`ata.c` 加 `WRITE SECTORS`（`0x30` / 扩展 `0x34`）+ `FLUSH CACHE`（`0xE7`）；`blockdev.c` / `.h` 加 `write` 指针、`blockdev_write()` / `blockdev_writable()`；新增 `persist.c` / `persist.h`（magic `"zeroAOS1"` + version + checksum + 12 个设置值 + 2 个图标坐标，共 512 B）；开机 `persist_init()` 读回、`settings_restore()` 恢复（不记事件、不触发保存），进桌面恢复图标坐标；`settings_set()` / `settings_reset()` / 拖完图标后落盘；没有可写启动盘或校验不通过时静默退回内存模式。审计日志落盘与完整文件系统留 v0.27 | 齐全 | **pc 182/182；q35 171/171；2MB 178/178；1GB 182/182；q35 4GB 171/171；486 174/174；GUI 21/21；持久化 7/7；API 18/18；MCP 14/14** | ✅ 上一版快照 |
| `v0.27-desktop/` | —（本地优化版） | 桌面观感 v2：`wm.c` 壁纸缓存（背景渐变 / 96px 网格 / 右上柔光开机算一次，存进 3 MB 缓冲，之后每帧只做 blit）+ 桌面图标 4×4 超采样抗锯齿 + 图标鼠标悬停反馈；`gfx.c` 行 / 精灵拷贝从 `memcpy` 改 32 位字循环；其余（设置 / 应用模型 / 持久化）同 v0.26 | 齐全 | 待复核（`TEST-RESULTS.md` 目前是 v0.26 内容的复制，数字待重跑） | ✅ 上一版快照 |
| `v0.28-macos/` | —（本地新增） | AOS 双层 Agent + macOS 观感 + 4 个基础应用：新增 `agent_service.c` / `.h`（顶层 Agent 服务层：应用登记 + `agent_request()` 统一入口 → `tools_invoke()`）、`os_agent.c` / `.h`（OS Agent：`report` / `optimize` / `policy` + `os_agent_tick()` 每秒资源观察，优化仍只是判断与建议）、`speaker.c` / `.h`（PIT 通道 2 扬声器）；窗口加 macOS 交通灯（红关 / 黄最小化 / 绿最大化）、标题居中、窗口圆角改 4×4 超采样 AA；桌面应用 2 → 4（Terminal / Settings / Preview / Player —— Preview 3 张程序化图片 + 左右翻页，Player 3 首 PC 扬声器旋律 + 播放 / 暂停 / 切歌 / 进度条）；持久化扇区版本 1 → 2、图标坐标 2 → 4；沿用 v0.27 的 3 MB 壁纸缓存与 `gfx.c` 32 位字行拷贝（整屏重绘约 150ms → 86ms）；新命令 `agent` / `aos`、新工具 `os_agent`（工具 14 → 15） | 齐全 | pc 186/186；q35 175/175；2MB 182/182；1GB 186/186；q35 4GB 175/175；486 178/178；GUI 10/10；持久化 7/7；API 18/18；MCP 14/14 | ✅ 上一版快照 |
| `v0.29-gpu/` | —（本地新增） | virtio-gpu 2D 显示后端（UTM 里 virtio-vga 花屏根治）：新增 `virtio_gpu.c` / `.h` —— 支持 **legacy + modern virtio-pci** 两条路径（modern 走 capability 列表的 common / notify / device 区域、ack `VIRTIO_F_VERSION_1`、`queue_desc` / `queue_driver` / `queue_device` + `queue_enable`、按 `queue_notify_off × notify_off_multiplier` 通知）；命令序列 `GET_DISPLAY_INFO` / `RESOURCE_CREATE_2D`（`B8G8R8X8_UNORM`）/ `RESOURCE_ATTACH_BACKING`（每页 4KB）/ `SET_SCANOUT` / `TRANSFER_TO_HOST_2D` / `RESOURCE_FLUSH`；`gfx.c` 的 `gfx_gpu_start()` 把双缓冲后台缓冲 attach 成 GPU 资源，`gfx_present()` / `gfx_present_all()` 改走 `virtio_gpu_flush()`，`gfx_front_pixel()` / `gfx_front_fill()` 在 GPU 模式下写后台缓冲，另加 `gfx_front_flush()`；`wm.c` 进桌面时调用 `gfx_gpu_start()`；没有 virtio-gpu 时回退 VBE LFB；新增 `test-gpu.sh`（4 项）；绘制仍是 CPU 逐像素（2D only，无 virgl / 3D） | 齐全 | **GPU 5/5；pc 186/186；q35 175/175；2MB 182/182；1GB 186/186；q35 4GB 175/175；486 178/178；GUI 10/10；持久化 7/7；API 18/18；MCP 14/14** | ✅ 上一版快照 |
| `v0.30-mem/` | —（本地优化版） | 内存支持从 768MB 扩到 4GB - 1MB（32 位非 PAE 页表上限）：`pmm.h` 的 `PHYS_LIMIT` `0x30000000` → `0xFFF00000`，新增 `PHYS_WINDOW`（直接映射窗口仍 768MB）与低地址分配器 `pmm_alloc_low_page()` / `pmm_low_pages()`；`pmm.c` 的 E820 裁剪与 `max_addr` 上限抬到 4GB - 1MB、位图按 4GB 规模准备（最大约 128KB），`pmm_alloc_page()` 从整张位图分配（可能返回 768MB 以上的页）；`paging.c` 的直接映射只映射到 `min(pmm_max_addr, 768MB)`，页目录 / 页表改用 `pmm_alloc_low_page()`；`memtest.c` / `demand.c` 这些要用 `P2V()` 的调用者改用低地址页；`heap.c` 堆扩张、`gfx.c` 后台 / 合成缓冲仍走 `paging_map()`，因此可以用 768MB 以上的物理页；启动日志新增 `memory: PMM supports up to 4GB - 1MB, direct map window 768MB`；`mem` 显示真正统计到的可用页数（32MB≈7.8k 页、1GB≈26 万页、q35 4GB≈52 万页）；`test-boot.sh` 的 E820 对账上限改到 4GB - 1MB | 齐全 | **pc 186/186；q35 175/175；2MB 182/182；1GB 186/186；q35 4GB 175/175；486 178/178；pc 2GB 186/186；GUI 24/24；持久化 7/7；API 18/18；MCP 14/14** | ✅ 上一版快照 |
| `v0.31-fs/` | —（本地新增） | 最小文件系统（flat namespace + 连续块分配）：新增 `fs.c` / `.h`（magic `"zeroAOSf"`，启动盘 LBA 400 起 600 扇区：超级块 LBA 400、32 个 inode × 64 字节 LBA 401..404、数据块位图 LBA 405、数据区 594 块 × 512B ≈ 297KB LBA 406..999；文件按连续块分配，写文件先释放旧块再找一段够长的连续空闲块；文件名最长 31 字节且不能含空格 / `/` / `\`；API `fs_init` / `fs_format` / `fs_list` / `fs_create` / `fs_write_file` / `fs_read_file` / `fs_delete` / `fs_exists` / `fs_info`）；`fscmd.c` / `.h` 注册 `ls` / `cat` / `write` / `rm` / `mkfs` / `fsinfo`；`kernel.c` 在 `persist_init()` 之后调 `fs_init()`，超级块无效时自动格式化并打印 `fs: no valid superblock, formatting`，可用时打印 `fs ready (600 sectors, 32 inodes)`；没有可写 `ata0`（q35 AHCI）时文件系统不可用；新增 `test-fs.sh`（9 项，同一镜像两次启动验证文件还在）；没有子目录 / 权限 / 时间戳 / journal / fsck | 齐全 | **pc 186/186；q35 175/175；2MB 182/182；1GB 186/186；486 178/178；FS 9/9；GUI 24/24；持久化 7/7；API 18/18；MCP 14/14；GPU 5/5** | ✅ 上一版快照 |
| `v0.31.1/` | —（本地优化版） | 文件系统增强 + exec 用户态程序 + App 读文件 + UTM 黑屏修复：`fs.c` 新增 `fs_seed_demo()`（首次格式化后自动写入 `hello.bin` 534B（ring 3 flat binary）/ `demo.img` 9220B（4B 头 u16 宽 64、高 48 + 64×48 RGB 日落图）/ `song.txt` 63B（8 行 `freq dur`），已存在 `hello.bin` 则跳过；`mkfs` 后重新 `fs_init()` 会再次 seeding）；`builtin_tools.c` 新增 5 个文件系统工具 `fs_list` / `fs_read`（只读）、`fs_write`（可撤销）、`fs_delete`（破坏性）、`fs_info`（只读），**工具 15 → 20**；`shell.c` 新增 `exec <file>`：从文件系统读 flat binary（8KB 缓冲）→ `sched_spawn()` 进 ring 3 后台执行；`wm.c` 新增 `load_app_files()`：读 `demo.img` / `song.txt`，Preview 第 1 张图 / Player 第 1 首曲优先用文件内容（标签 `demo.img` / `song.txt`，读不到回退内置内容）；`gfx.c` 在 GPU 模式下同时把脏区镜像到 VBE LFB（修 UTM 里 virtio-vga 黑屏，先在 v0.31-fs 验证）；`test-fs.sh` 扩到 14 项（seeding / exec / 工具读写 / 重启持久化），`test-apps.sh` 预览项改核对 `demo.img` 太阳颜色；`test-boot.sh` 的 20 个工具仍通过原来的 `-ge 14` 检查 | 齐全 | **pc 186/186；q35 175/175；2MB 182/182；1GB 186/186；486 178/178；FS 14/14；GUI 24/24；持久化 7/7；API 18/18；MCP 14/14；GPU 5/5** | ✅ 上一版快照 |
| `v0.32-browser/` | —（本地新增） | Browser 应用 + 鼠标移动花屏修复：新增 `browser.c` / `.h`（本地页面浏览器）——`aos://home` / `aos://about` 内置页，`fs://name` 从文件系统读；HTML 子集 `h1` / `h2` / `p` / `li` / `a` / `br` + `&lt;` `&gt;` `&amp;` `&quot;` `&nbsp;`；行宽 78 字符、最多 64 行 / 8 个链接；URL 栏 + H/R 按钮；键盘 `h` / `r` / `j` / `k` / 空格 / `1-8`，鼠标点按钮 / 链接；串口 `browser: open <url> (<n> lines, <m> links)`；`fs.c` 的 `fs_seed_demo()` 增加 `home.html` / `about.html`（seeding 列表变成 hello.bin / demo.img / song.txt / home.html / about.html）；`wm.c` 的 `N_WINS` / `N_ICONS` 4 → 5：第 5 个图标 Browser（地球 sprite，默认 x=448, y=620）、第 5 个窗口（660×500，打开时加载 `aos://home`）、任务栏第 5 个按钮；**鼠标移动花屏修复**：不再做小矩形局部重绘（壁纸缓存局部 blit 会把区域刷黑），改为 `full_redraw()` 整屏重绘；图标位置仍只恢复前 4 个（`PERSIST_ICONS=4`）；新增 `test-browser.sh`（5 项），`test-fs.sh` 的 seeding 断言改为 5 个文件 | 齐全 | **pc 186/186；FS 14/14；Browser 5/5；GUI 24/24；持久化 7/7；API 18/18；MCP 14/14；GPU 5/5** | ✅ **当前版本** |
| `experiments/` | — | 不属于版本线的独立实验 | — | — | — |

> **目录约定**：仓库根目录只有 `README.md` 和 `LICENSE`，**所有源码都在 `versions/` 下**。
> 当前版本是 `versions/v0.32-browser/` —— 要编译就进这个目录跑 `make`。
> 其余目录是历史版本快照，用来追溯每一版改了什么、测过什么。

> **关于版本号**：上游 README 里写的 v0.1 是"清屏+停机、无任何输出"，
> 而 `v0.1-hello/` 里这份是**打印 Hello** 的更早草稿，版本号没有标注。
> 两者内容不同，我按时间顺序把它放在最前面，特此说明。
>
> `v0.0.1-bootloader/` 则是 **GitHub 仓库推送前的原始状态**，
> 它验证了一件事：这个缺陷**不是推测出来的，是能实测复现的** ——
> 详见 [`v0.0.1-bootloader/TEST-RESULTS.md`](v0.0.1-bootloader/TEST-RESULTS.md) 里的 2×2 对照实验。

---

## 测试环境（所有版本共用）

| 项目 | 值 |
|---|---|
| 宿主机 | macOS 26.6.2，Apple Silicon (arm64) |
| 模拟器 | QEMU 10.0.2（封装自 UTM.app 内置的框架） |
| 默认机型 | `-M pc`（i440FX + PIIX，1996） |
| 兼容机型 | `-M q35`（Q35 + ICH9，2009，AHCI） |
| 内存 | 默认 32 MB（各版本另跑 2MB / 128MB / 1GB / q35 4GB 等配置） |
| 编译 | clang 21.0.0（`--target=i386-unknown-none`）+ NASM 3.02 + Zig 0.16.0 的 LLD |

## 测试方法

| 判据 | 说明 |
|---|---|
| **启动成功** | 串口依次打出该版本的全部预期行，且**只启动一次**（没有重启循环） |
| **停止状态** | CPU 停在 `HLT=1`，`EIP` 落在内核的 hlt 循环里（不是 BIOS） |
| **失败识别** | 成功的启动约 0.13 秒命中；失败的会跑满超时。两者耗时差 40 倍，不会混淆 |

> **重要**：所有"失败"结论都经过对照实验验证 —— 用**已知会失败**的样本
> （补零前的 21KB 镜像 + `q35`）喂给同一个测量脚本，确认它报 0/10，
> 才能相信它对正常样本报 100% 是真的。

## 版本档案怎么复现

| 文件 | 怎么来的 |
|---|---|
| `serial-output.txt` | 用该版本自己的源码重新构建并启动后抓取的串口输出。**早期版本**（内核 ≤ 40 扇区、只有 `kernel` / `idt` / `pic` 等少数模块）可以用 `./build-and-test.sh <版本目录名>` 重建；**v0.13 之后**模块数到 30+、内核预留 192 KB，该脚本跑不了，请用该版本目录里的 `./test-boot.sh` |
| `boot-test.log` / `bridge-test.log` | `./test-boot.sh` 跑完留下的串口日志与协议日志 |
| `TEST-RESULTS.md` | 该版本的测试记录：改了什么、测了什么、结论如何、证据文件在哪 |

> 当前版本（`v0.32-browser/`）请直接 `cd versions/v0.32-browser && make && ./test-browser.sh`；
> Browser 测试会自己构建 `AUTO_DESKTOP=1` 镜像：点桌面第 5 个图标打开 `aos://home`、核对串口
> `browser: open` 与链接数、按 `1` 跳到 `fs://home.html`、再用截图像素核对地址栏和蓝色链接（5 项）；
> 文件系统 `test-fs.sh` 用同一镜像重启两次，核对 seeding（5 个文件）/ 写 / `ls` / `cat` / `fsinfo` / `rm` /
> `exec hello.bin` / `tool fs_list` / `tool fs_read` / `tool fs_write` 和「重启后文件还在」（14 项）；
> 基础应用另跑 `./test-apps.sh`（预览核对 `demo.img` 太阳像素、播放器核对 `song.txt` 旋律）；
> 内核全量仍跑 `./test-boot.sh`（内存对账可用 `MEM=1024 ./test-boot.sh`、`MACHINE=q35 MEM=4096 ./test-boot.sh`）；
> 显示后端另跑 `./test-gpu.sh`（`-vga none -device virtio-vga`；v0.31.1 起 GPU 模式同时镜像到 VBE LFB）；
> 持久化本身另跑 `./test-persist.sh`（同一块盘两次启动，只恢复前 4 个图标位置）。

---

## 各版本的完整测试记录

- [`v0.1-hello/TEST-RESULTS.md`](v0.1-hello/TEST-RESULTS.md)
- [`v0.0.1-bootloader/TEST-RESULTS.md`](v0.0.1-bootloader/TEST-RESULTS.md)
- [`v0.1-hello/TEST-RESULTS.md`](v0.1-hello/TEST-RESULTS.md)
- [`v0.2-serial/TEST-RESULTS.md`](v0.2-serial/TEST-RESULTS.md)
- [`v0.3-idt/TEST-RESULTS.md`](v0.3-idt/TEST-RESULTS.md)
- [`v0.4-nosource/TEST-RESULTS.md`](v0.4-nosource/TEST-RESULTS.md)
- [`v0.5-pic/TEST-RESULTS.md`](v0.5-pic/TEST-RESULTS.md)
- [`v0.5.1/TEST-RESULTS.md`](v0.5.1/TEST-RESULTS.md)
- [`v0.14-bridge/TEST-RESULTS.md`](v0.14-bridge/TEST-RESULTS.md)
- [`v0.15-highhalf/TEST-RESULTS.md`](v0.15-highhalf/TEST-RESULTS.md)
- [`v0.15.1/TEST-RESULTS.md`](v0.15.1/TEST-RESULTS.md)
- [`v0.16-usermode/TEST-RESULTS.md`](v0.16-usermode/TEST-RESULTS.md)
- [`v0.17-sched/TEST-RESULTS.md`](v0.17-sched/TEST-RESULTS.md)
- [`v0.18-gfx/TEST-RESULTS.md`](v0.18-gfx/TEST-RESULTS.md)
- [`v0.19-mouse/TEST-RESULTS.md`](v0.19-mouse/TEST-RESULTS.md)
- [`v0.20-usb/TEST-RESULTS.md`](v0.20-usb/TEST-RESULTS.md)
- [`v0.20.1/TEST-RESULTS.md`](v0.20.1/TEST-RESULTS.md)
- [`v0.20.2/TEST-RESULTS.md`](v0.20.2/TEST-RESULTS.md)
- [`v0.21-net/TEST-RESULTS.md`](v0.21-net/TEST-RESULTS.md)
- [`v0.22.1/TEST-RESULTS.md`](v0.22.1/TEST-RESULTS.md)
- [`v0.23-agent/TEST-RESULTS.md`](v0.23-agent/TEST-RESULTS.md)
- [`v0.24-api/TEST-RESULTS.md`](v0.24-api/TEST-RESULTS.md)
- [`v0.25-settings/TEST-RESULTS.md`](v0.25-settings/TEST-RESULTS.md)
- [`v0.25.1/TEST-RESULTS.md`](v0.25.1/TEST-RESULTS.md)
- [`v0.26-persist/TEST-RESULTS.md`](v0.26-persist/TEST-RESULTS.md)
- [`v0.27-desktop/TEST-RESULTS.md`](v0.27-desktop/TEST-RESULTS.md)
- [`v0.28-macos/TEST-RESULTS.md`](v0.28-macos/TEST-RESULTS.md)
- [`v0.29-gpu/TEST-RESULTS.md`](v0.29-gpu/TEST-RESULTS.md)
- [`v0.30-mem/TEST-RESULTS.md`](v0.30-mem/TEST-RESULTS.md)
- [`v0.31-fs/TEST-RESULTS.md`](v0.31-fs/TEST-RESULTS.md)
- [`v0.31.1/TEST-RESULTS.md`](v0.31.1/TEST-RESULTS.md)
- [`v0.32-browser/TEST-RESULTS.md`](v0.32-browser/TEST-RESULTS.md)
- [`experiments/TEST-RESULTS.md`](experiments/TEST-RESULTS.md)

---

## 累计发现并修复的缺陷

| # | 缺陷 | 发现方式 | 出现在 | 影响 |
|---|---|---|---|---|
| 1 | `sti` 之后进保护模式前没有 `cli`，时钟中断 → 三重故障重启 | **2×2 对照实验实测复现**（见 `v0.0.1-bootloader/`） | v0.0.1 起的引导层 | **会崩** —— 原版实测 EIP 在 10 个地址间乱跳，只有 33% 时间在内核里 |
| 2 | 镜像只有 21KB，AHCI 控制器拒绝启动 | 换机型扫描（q35 必失败） | 构建脚本 | **q35/现代硬件上完全启动不了** |
| 3 | 17/21/29/30 号异常被当成"无错误码" | 对照 x86_64 crate 的 IDT 定义 | v0.3 起的 `isr.asm` | 当前无害（异常处理不返回），将来加异常恢复会弹错返回地址 |

### 没有被实测证实的（诚实标注）

| 项目 | 状态 |
|---|---|
| 17 号 #AC 的对齐检查 | **QEMU 未实现该功能**，4 种 CPU 型号都触发不出，无法实测；修正是依规范做的 |
| 串口 0x3F8 的电气时序 | 功能正常，但波特率误差、FIFO 溢出这类**只有真机 + 示波器**能验 |
