# v0.26 测试记录

## 本版内容（持久化第一版，基于 v0.25.1）

1. **ATA PIO 写盘**：`ata.c` 新增 `WRITE SECTORS`（`0x30`，48 位寻址 `0x34`）和 `FLUSH CACHE`（`0xE7`）；
   `blockdev` 接口加 `write` 指针、`blockdev_write()` / `blockdev_writable()`（越界 / 只读设备拒绝）。
2. **持久化扇区**：启动盘（ata0）**LBA 1000** 的一块 512 字节保留扇区（512KB 镜像共 1024 扇区，
   内核只占前 384 个）。布局：`magic "zeroAOS1"`(8) + version(4) + reserved(4) + checksum(4)
   + 12 个设置值(48) + 2 个图标 x/y(16) + 补零。
3. **开机读回**：`kmain` 在 `settings_init()` 之后调用 `persist_init()`：读扇区 → 校验 magic/version/checksum
   → `settings_restore()` 写回 12 个键（不记事件、不触发保存）→ 记住图标坐标（进桌面时 `wm_run()` 应用）。
4. **修改即落盘**：`settings_set()` / `settings_reset()` / 拖完图标（`wm.c` 松手 snap 后）调用 `persist_save()`。
   没有可写启动盘、校验不通过时静默退回内存模式，不影响启动。
5. **测试基建**：新增 `test-persist.sh`（同一镜像重启两次）；其余测试脚本启动前清掉 LBA 1000，
   保证从默认设置开始（`test-persist.sh` 自己控制是否清）。

## 测试结果

### 持久化（`test-persist.sh`，两次启动同一镜像副本）

| 测试项 | 结果 |
|---|---|
| 第一次启动：新盘无保存状态 / 设置落盘 / 图标拖动完成 | ✅ |
| 第二次启动：读到保存状态 | ✅ |
| 第二次启动：`bg=ocean`、`accent=green`、`clock_tz=UTC+8` | ✅ |
| 第二次启动：图标位置恢复 `icons=224,304;136,620` | ✅ |
| **合计** | ✅ **7/7** |

### 内核全量（六配置串行，每次单实例）

| 配置 | 命令 | 结果 |
|---|---|---|
| `-M pc`（默认，32MB） | `./test-boot.sh` | ✅ **182/182** |
| `-M q35` | `MACHINE=q35 ./test-boot.sh` | ✅ **171/171** |
| `-M pc -m 2` | `MEM=2 ./test-boot.sh` | ✅ **178/178** |
| `-M pc -m 1024` | `MEM=1024 ./test-boot.sh` | ✅ **182/182** |
| `-M q35 -m 4096` | `MACHINE=q35 MEM=4096 ./test-boot.sh` | ✅ **171/171** |
| `-M pc -cpu 486` | `CPU=486 ./test-boot.sh` | ✅ **174/174**（USB 阶段按已知限制跳过） |

### GUI / 设置 / 持久化

| 测试项 | 结果 |
|---|---|
| `test-gui.sh` | ✅ **7/7** |
| `test-settings.sh`（鼠标 11 项 + 键盘导航 3 项） | ✅ **14/14** |
| `test-persist.sh` | ✅ **7/7** |

### 管理 API / MCP 回归

| 测试 | 结果 |
|---|---|
| `agent/test_api.sh`（HTTP `/v1/*`，18 项） | ✅ **18/18** |
| `agent/test_mcp.py`（MCP stdio，14 项） | ✅ **14/14** |

## 复现命令

```bash
cd versions/v0.26-persist
make
./test-boot.sh                                  # 以及 MACHINE=q35 / MEM=2 / MEM=1024 / MACHINE=q35 MEM=4096 / CPU=486
./test-gui.sh
./test-settings.sh
./test-persist.sh                               # 持久化：同一镜像重启两次验证

cd ../..
IMAGE=versions/v0.26-persist/build/os-image.bin ./agent/test_api.sh
IMAGE=versions/v0.26-persist/build/os-image.bin python3 agent/test_mcp.py
```

## 实现要点

| 模块 | 做法 |
|---|---|
| ATA 写 | PIO：等待 BSY=0 → 写命令/参数 → 每扇区等 DRQ → `outsw` 512 字节 → 最后 `FLUSH CACHE` |
| 校验 | checksum = 扇区 offset 20 之后所有字节之和（避开 magic/version/checksum 字段本身，防自包含） |
| 加载顺序 | `settings_init()` 之后、`bridge_init()` 之前；恢复用 `settings_restore()` 避免触发保存递归 |
| 失败退化 | 无 ata0 / 只读 / 读失败 / magic 或校验错 → 用默认值，打印 `persist: ...` 串口日志 |
| 测试隔离 | 所有测试在启动前把 LBA 1000 清零（镜像副本 / 构建产物），`test-persist.sh` 例外 |

## 已知限制

- **还不是完整文件系统**：目前只有一块固定布局的"配置扇区"（设置 + 图标坐标），没有 open/read/write/目录。
- **审计日志不落盘**：工具审计仍在内存环形缓冲，重启清空（v0.27 做）。
- **持久化只对可写启动盘有效**：QEMU/UTM 的盘可写；只读挂载或没有 ata0 时退回内存模式。
- 图标坐标只在进入桌面时应用（`wm_run()`），命令行 `wminfo` 不经过桌面时看到的是默认值。
- 其他已知限制继承 v0.25：GPU 不可用（TCG，无 virtio-gpu/virgl）、桌面只有两个应用图标、
  `AUTO_DESKTOP=1` 不能 ESC 退出、486 CPU 模型下 USB 阶段无法测。
