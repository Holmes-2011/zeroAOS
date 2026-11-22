# v0.25 测试记录

## 本版内容

1. **设置 app（10 个键，四个页签）**
   - Theme：背景主题 / 强调色 / 终端文字颜色 / 窗口阴影 / 背景网格
   - Developer：空闲退出 / 遥测流开关（有真实副作用）
   - API：内核 UDP API 总开关（关掉后 UDP 与终端 `api` 都返回 `api_disabled`）
   - Widgets：桌面时钟小部件（CMOS RTC，UTC）/ 系统状态小部件（空闲页 / 堆 / 工具数 / 运行时长）
   - 三个入口读写同一份表：命令行 `settings`、桌面 Settings 应用、工具层 `settings`（工具 13 → 14）；
     每次修改记 `EV_SETTINGS` 事件；设置只存在内存，重启回默认。
2. **桌面应用化**：开机只有 Terminal / Settings 两个桌面图标，单击启动、标题栏 `x` 关闭、
   任务栏按钮作第二入口；`wminfo` 报告 visible / focus / icons。
3. **观感重做**：渐变 + 96px 网格 + 柔光背景，圆角渐变图标，8px 圆角窗口 + 12 层柔化阴影，
   渐变任务栏 + 圆角按钮；全部整数 alpha 混合，不依赖 GPU / 浮点。
4. **长按拖动图标**：按住 450ms 进入拖动（白色亮框），松手吸附 16px 网格；短按仍启动应用。
5. **品牌**：项目从 zeroOS 改名 **zeroAOS**（提示符 `zeroAOS>`、启动日志、文档、测试脚本全同步）。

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

### 设置 / 桌面 / 控件 / 长按拖动（真实 QEMU + 绝对指针 + 帧缓冲像素）

| 测试项 | 结果 |
|---|---|
| `test-gui.sh`：开机进桌面 / ESC 无效 / Exit 关机 / 两个圆角图标 / 开机没终端窗口 / 点图标开 Terminal / 点图标开 Settings | ✅ **7/7** |
| `test-settings.sh`：桌面图标启动 / Theme 改背景（像素 (2,31,79)）与终端绿字 / Widgets 页开统计关时钟（像素核对）/ reset 恢复 10 键默认 / 长按拖动吸附 (224,304) | ✅ **11/11** |
| 控件：时钟小部件默认在（RTC 时间数字像素）、统计小部件默认关 | ✅ |
| API 开关：`api=off` 后 `api status` 返回 `api_disabled`，reset 后恢复 | ✅ |
| 遥测流：`telstream` 开关有真实副作用（串口 T,... 行） | ✅ |

### 管理 API / MCP 回归

| 测试 | 结果 |
|---|---|
| `agent/test_api.sh`（HTTP `/v1/*`，18 项） | ✅ **18/18** |
| `agent/test_mcp.py`（MCP stdio，14 项） | ✅ **14/14** |

## 复现命令

```bash
cd versions/v0.25-settings
make
./test-boot.sh                                  # 以及 MACHINE=q35 / MEM=2 / MEM=1024 / MACHINE=q35 MEM=4096 / CPU=486
./test-gui.sh                                   # AUTO_DESKTOP=1，单独构建到 build-autostart/
./test-settings.sh                              # 设置四页签 + 控件 + 长按拖动

cd ../..
IMAGE=versions/v0.25-settings/build/os-image.bin ./agent/test_api.sh
IMAGE=versions/v0.25-settings/build/os-image.bin python3 agent/test_mcp.py
```

## 实现要点

| 模块 | 做法 |
|---|---|
| 设置表 | `settings.c` 一张 `defs[]` + `vals[]`（10 键 / 四类）；值接受名字或序号；`settings_set` 里做副作用（遥测流） |
| API 开关 | `netapi_exec()` 开头查 `settings_get(SET_API)`，关掉时统一返回 `api_disabled` |
| 设置 app | 四个页签 + 每页若干行（标签 + 可点的值按钮）+ 页脚 reset；页签 / 行 / reset / 关闭都走 `settings_click()` |
| 桌面控件 | 时钟：CMOS 0x70/0x71 读 RTC（BCD / 24h 判断），画在右上；统计：空闲页 / 堆 / 工具数 / uptime，画在左上 |
| 强调色 | `accent_color()` 同时用在窗口标题栏、任务栏按钮、设置页签 / 值按钮 |
| 半透明 | `mix()` + `gfx_get_draw_pixel()` 整数 alpha 混合；圆角用逐行 `isqrt` 内缩 / 四角遮罩 |
| 长按拖动 | 按下记图标/时间；100Hz 时钟中断让主循环醒来，450ms 后进入拖动；松手吸附 16px 网格 |
| 测试盘 | 8 字节 magic 从 `zeroOSdk` 改为 `zeroAOSd`（改名后必须仍是 8 字节，否则 sector 对不上） |

## 已知限制

- **设置和图标位置只在内存**：重启回默认。没有文件系统，持久化留给 v0.26 文件系统那一版。
- **GPU 加速不可用**：guest 是裸机 32 位 x86，跑在 Apple Silicon 的 QEMU TCG 里；跨架构没有硬件虚拟化，
  也没有 virtio-gpu / virgl 驱动。所有绘制都是 CPU 写帧缓冲；柔光 / 阴影按像素算，窗口多了会变慢。
- 桌面只有两个应用图标；不能重命名 / 多列排布，没有开始菜单。
- 长按拖动只对图标生效；`AUTO_DESKTOP=1` 桌面不能 ESC 退出。
- 486 CPU 模型下 USB 平板阶段无法测（v0.24 已存在）；USB 在默认 CPU 模型上全绿。
- v0.24 的限制仍在：终端 94×32 定长、不是 xterm；桌面模式下确认框不可见；管理 API / MCP 需要串口 TCP。
