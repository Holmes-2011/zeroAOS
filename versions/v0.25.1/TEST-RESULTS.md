# v0.25.1 测试记录

## 本版内容（小优化版，基于 v0.25）

1. **内核容量扩容**：`KERNEL_SECTORS` 256 → 384（内核上限 **131,072 → 196,608 字节**，即 128KB → 192KB）。
   `boot.asm` 的 0x10000 读盘缓冲区最多支持 1150 扇区，384 安全；镜像仍补零到 512KB
   （兼容 AHCI/SATA 只要 ≥ 原镜像大小即可）。v0.25 的内核 127,560 字节 / 旧上限 131,072 字节（只剩 3,512 字节）；v0.25.1 内核 130,072 字节 / 新上限 196,608 字节。
2. **设置 app 键盘导航**：设置窗口获得焦点时
   - `←/→`（或 Tab）切换 Theme / Developer / API / Widgets 四个页签
   - `↑/↓` 在当前页选择行（选中的行左侧有强调色竖条）
   - `Enter / Space` 切换选中项的值
   - `r` 恢复默认，`ESC` 关闭设置窗口（再按 ESC 才退出桌面）
   鼠标操作与之前完全一样。
3. **时钟控件新增 24 小时制 / 时区**（设置 10 键 → **12 键**）：
   `clock_24h`（off/on，默认 on）、`clock_tz`（UTC / UTC+1 / UTC+3 / UTC+5:30 / UTC+8 / UTC-5 / UTC-8，默认 UTC）；
   时钟小部件按偏移显示时间，跨天会自动进位日期；12 小时制显示 AM/PM。
4. **键盘驱动**：方向键（PS/2 扩展键 0x48/0x50/0x4B/0x4D）现在会放进字符缓冲区（KEY_UP/DOWN/LEFT/RIGHT 特殊码），
   命令行 / 终端遇到会忽略，不影响原有输入。

## 测试结果

### 内核全量（六配置串行，每次单实例）

| 配置 | 命令 | 结果 |
|---|---|---|
| `-M pc`（默认，32MB） | `./test-boot.sh` | ✅ **182/182** |
| `-M q35` | `MACHINE=q35 ./test-boot.sh` | ✅ **171/171** |
| `-M pc -m 2` | `MEM=2 ./test-boot.sh` | ✅ **178/178** |
| `-M pc -m 1024` | `MEM=1024 ./test-boot.sh` | ✅ **182/182** |
| `-M q35 -m 4096` | `MACHINE=q35 MEM=4096 ./test-boot.sh` | ✅ **171/171** |
| `-M pc -cpu 486` | `CPU=486 ./test-boot.sh` | ✅ **174/174**（USB 阶段按 v0.24 已有限制跳过） |

### GUI / 设置 app（真实 QEMU + 绝对指针 + 帧缓冲像素）

| 测试项 | 结果 |
|---|---|
| `test-gui.sh`：开机进桌面 / ESC 无效 / Exit 关机 / 桌面图标 / 点图标开 Terminal / 点图标开 Settings | ✅ **7/7** |
| `test-settings.sh` 鼠标流程：Theme 改背景（像素 (2,31,79)）/ 终端绿字 / Widgets 页（时钟关、统计开）/ reset / 长按拖动吸附 (224,304) | ✅ **11/11** |
| `test-settings.sh` 键盘导航：方向键切页 3 次 / ↓ 选到 Stats 行 / Enter 打开统计控件 / ESC 关窗退出；串口 `settings` 显示 `widget_stats = on` | ✅ **3/3** |

### 管理 API / MCP 回归

| 测试 | 结果 |
|---|---|
| `agent/test_api.sh`（HTTP `/v1/*`，18 项） | ✅ **18/18** |
| `agent/test_mcp.py`（MCP stdio，14 项） | ✅ **14/14** |

## 复现命令

```bash
cd versions/v0.25.1
make
./test-boot.sh                                  # 以及 MACHINE=q35 / MEM=2 / MEM=1024 / MACHINE=q35 MEM=4096 / CPU=486
./test-gui.sh
./test-settings.sh                              # 含第二个 QEMU 实例的键盘导航测试

cd ../..
IMAGE=versions/v0.25.1/build/os-image.bin ./agent/test_api.sh
IMAGE=versions/v0.25.1/build/os-image.bin python3 agent/test_mcp.py
```

## 实现要点

| 模块 | 做法 |
|---|---|
| 内核扩容 | `Makefile: KERNEL_SECTORS=384`；boot.asm 读盘循环与 0x10000→1MB 拷贝都按这个数字算 |
| 键盘方向键 | 扩展键前缀 0xE0 后按 0x48/0x50/0x4B/0x4D 放 KEY_UP/DOWN/LEFT/RIGHT（0x81~0x84）进字符环 |
| 设置键盘 | `settings_key()`：方向键改页/行、Enter/Space 切值、`r` reset、Tab 换页、ESC 关窗；选中行画强调色竖条 |
| 时钟 | `clock_now()`：RTC(UTC)+`clock_tz` 偏移（分钟），跨天用 `month_days()` 进位；`clock_24h` 决定 12/24 小时显示 |

## 已知限制

- 设置 / 图标位置仍然只在内存，重启回默认（v0.26 文件系统那一版做持久化）。
- 键盘导航只在设置窗口获得焦点时生效；终端获得焦点时方向键会被忽略（还没有历史命令）。
- `clock_tz` 只是固定偏移，没有 DST；RTC 是 UTC，QEMU 的 RTC 可能按宿主本地时间设置。
- 其他已知限制继承 v0.25：GPU 不可用（TCG，无 virtio-gpu/virgl）、桌面只有两个应用图标、
  终端 94×32 定长、`AUTO_DESKTOP=1` 不能 ESC 退出、486 CPU 模型下 USB 阶段无法测。
