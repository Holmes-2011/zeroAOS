# zeroAOS 持久化设计（v0.28）

> 状态：**已实现（v0.26 第一版；v0.28 升到 v2 布局：4 个图标位置）**。本文说明"为什么这样存、扇区长什么样、读写怎么走、
> 坏了怎么办、怎么测"。完整文件系统与审计日志落盘不在这一版（见文末"以后"）。
>
> 相关代码：`versions/v0.28-macos/persist.c` / `persist.h`、`ata.c`、`blockdev.c` / `blockdev.h`、
> `settings.c`、`wm.c`、`kernel.c`。版本说明见 [`release-notes/v0.28.md`](../release-notes/v0.28.md)。

## 一、目标与非目标

| | 内容 |
|---|---|
| **目标** | 让 **12 个系统设置**和 **4 个桌面图标的位置**在重启后还在：开机读回，改完 / 拖完立即写盘 |
| **不崩** | 没有可写盘、读失败、内容不认识时，退回"只在内存"，启动流程一行不差地继续 |
| **够小** | 只加一个固定扇区的读写，不引入文件系统、不占内核太多空间（本版内核仍是 192 KB 上限内） |
| **非目标** | 审计日志落盘、文件 / 目录、多用户权限、断电原子性、SSD 磨损均衡、AHCI / NVMe 写盘 —— 都留给 v0.27 及以后 |

为什么先做"一个扇区"而不是"一上来就写文件系统"：设置和图标加起来只有 80 字节（12×4 + 4×4×2），
先把它跑通就能验证**ATA 写 → FLUSH → 重启读回**这条链路和"失败退化"是否可靠；
文件系统的块分配、目录、崩溃一致性要复杂得多，单独一版做更稳。

## 二、为什么放在 LBA 1000

启动镜像的形状是固定的（见根目录 README 的"兼容性：为什么镜像要补零到 512 KB"）：

| LBA | 用途 | 大小 |
|---|---|---|
| 0 | 引导扇区（`boot.asm`） | 1 个扇区 = 512 B |
| 1 ~ 384 | 内核（`KERNEL_SECTORS = 384`） | 384 个扇区 = 192 KB |
| 385 ~ 999 | 补零区（内核预留余量） | 615 个扇区 |
| **1000** | **v0.28 持久化配置扇区（v2）** | 1 个扇区 = 512 B |
| 1001 ~ 1023 | 补零区 | 23 个扇区 |

- 镜像总长固定补零到 **512 KB = 1024 个扇区**：这是让 AHCI / SATA（`-M q35` 与现代真机）肯把
  这块盘当成可启动盘的要求，和持久化无关，但正好给了我们"盘尾一大片没用到的扇区"。
- 引导层（`boot.asm`）只读引导扇区 + 前 `KERNEL_SECTORS` 个扇区，**不会读 LBA 1000**；
  内核启动也不扫盘，所以放这里不会被"当成代码 / 数据"碰坏。
- 选 1000 而不是紧接着内核的 385：给内核留 615 个扇区（约 300 KB）的增长余量，
  加功能把内核撑大时**不用每次挪持久化扇区**（挪了就得考虑旧数据兼容）。
- 盘尾只剩 23 个扇区（1001~1023）不用，是因为"配置扇区"要落在一个**绝对地址**上，
  多留几个扇区也没有额外好处；真要放多个扇区，应该在同一版里重新设计布局并升 `version`。

**边界约束（以后必须检查）**：`boot.asm` 的读盘缓冲区上限是 1150 个扇区（约 575 KB）。
如果哪版把 `KERNEL_SECTORS` 涨到 1000 以上，内核就会写到 LBA 1000 上 —— 那时必须换一个 LBA
（可能还要把镜像补零到更大，比如 1 MB），或改成文件系统管理，不能只是把数字调大。
当前 384，安全余量 615 个扇区。

## 三、扇区布局

`struct persist_blob` 正好 512 字节，直接整扇区读 / 写：

| 偏移 | 长度 | 字段 | 说明 |
|---|---|---|---|
| 0 ~ 7 | 8 B | `magic[8]` | 固定 `"zeroAOS1"`（正好 8 字节，没有结尾 0） |
| 8 ~ 11 | 4 B | `version` | 当前 `2`（v0.28 起）；布局一变就加这个数，旧扇区按"不认识"处理 |
| 12 ~ 15 | 4 B | `reserved` | 现在写 0，留着对齐 / 以后用 |
| 16 ~ 19 | 4 B | `checksum` | **offset 20 ~ 511 所有字节之和**（`unsigned int` 累加） |
| 20 ~ 67 | 48 B | `settings[12]` | 每个 `u32`，顺序和 `settings.h` 的 `enum settings_key` 一致 |
| 68 ~ 83 | 16 B | `icon_x[4]` | 4 个图标的 x（`int`，`-1` = 没有保存值） |
| 84 ~ 99 | 16 B | `icon_y[4]` | 4 个图标的 y（`int`，`-1` = 没有保存值） |
| 100 ~ 511 | 412 B | `pad` | 补零；参与 checksum（全 0 不影响结果） |

要点：

- **checksum 从 offset 20 开始算**，也就是"跳过 magic / version / reserved / checksum 自己"，
  把设置、图标、补零一起加。这样任何一个设置值或坐标变化都会让校验值变化。
- 用**求和**而不是 CRC：一是几十行内核代码就能算完，二是这一版的目标是"识别扇区是不是我们的格式 /
  有没有被截断"，不是抗随机错误的强校验；真需要强校验时和文件系统一起换成 CRC32。
- checksum 同时覆盖 `pad`，所以"旧扇区后面残留了别的数据"也会被发现，不用额外清尾部。
- **图标坐标用 `-1` 表示"没有保存值"**：`persist_init()` 初始化时把所有 icon 坐标置 -1，
  只有校验通过才填真实值；`wm_run()` 里 `persist_icon_x(k) >= 0` 才覆盖默认位置
  （默认 Terminal 在 `(32, 620)`、Settings 在 `(136, 620)`）。

## 四、读流程（开机）

```
kmain()
 ├─ settings_init()          ← 键表先填默认值
 ├─ persist_init()           ← 必须在 settings_init 之后（否则恢复的值会被默认值盖掉）
 │    ├─ blockdev_find("ata0") + blockdev_writable()
 │    │    └─ 没有可写启动盘 → ready=0，日志 "no writable boot disk, settings stay in RAM"，返回
 │    ├─ blockdev_read(ata0, 1000, 1, &blob)
 │    │    └─ 读失败 → ready=1、loaded=0，日志 "cannot read saved state"，返回
 │    ├─ 校验 magic / version / checksum
 │    │    └─ 不通过 → loaded=0，日志 "no saved state (first boot)"，返回
 │    ├─ 逐键 settings_restore(k, blob.settings[k])   ← 不记事件、不触发保存
 │    ├─ cur_icon_x/y[k] = blob.icon_x/y[k]
 │    └─ loaded=1，日志 "loaded settings + icon positions from disk"
 ├─ serial: "settings ready (12 keys, loaded from disk if present)"
 └─ ...（进桌面时 wm_run() 用 persist_icon_x/y 覆盖图标默认位置）
```

- **顺序不能反**：先 `settings_init()` 再 `persist_init()`，否则读回的值会被"填默认值"覆盖。
- `settings_restore()` 是专为这一版加的入口：只写值 + 应用副作用（遥测流开关这类），
  **不记 `EV_SETTINGS` 事件、不再调 `persist_save()`**。用 `settings_set()` 恢复会造成
  "开机写一次盘、还记一堆事件"的自我放大。
- 读失败 / 校验失败都**不影响启动**：设置就是默认值，图标用默认位置，最多多一行串口日志。

## 五、写流程（改设置 / 拖图标）

```
settings_set(k, v) / settings_reset()
 └─ 值真的变了 → 应用副作用、记事件 → if (persist_ready()) persist_save()

wm.c 拖动图标松手（吸附 16px 之后）
 └─ persist_set_icon(i, x, y) → if (persist_ready()) persist_save()

persist_save()
 ├─ ready == 0 → 直接返回（内存模式）
 ├─ blockdev_find("ata0")，没有 → 返回
 ├─ memset(&blob, 0, 512)
 ├─ 填 magic / version / reserved / settings[12] / icon_x[4] / icon_y[4]
 ├─ blob.checksum = calc_checksum()      ← offset 20 起求和
 └─ blockdev_write(ata0, 1000, 1, &blob)
```

`blockdev_write()`（`blockdev.c`）做参数检查后再调驱动：

| 检查 | 返回值 |
|---|---|
| `dev` / `buf` 为空，或 `count == 0` | `-1` |
| 设备没实现 `write`（只读） | `-3` |
| `lba` 越界或 `count` 超出盘尾 | `-2` |

`blockdev_writable(dev)` = 设备存在 **且** 有 `write` **且** `sectors > 0`，上层用它决定要不要尝试写。

## 六、ATA PIO 写（`ata_write`）

和 `ata_read()` 完全对称的轮询式 PIO，不追求速度，只给"少量、低频"的配置写用：

| 步骤 | 细节 |
|---|---|
| ① 选盘 | `wait_not_busy()` 等 BSY 清零（超时 2000 ms） |
| ② 定命令 | `use48 = lba48 && (lba + n > 0x0FFFFFFF 或 n > 256)`：**LBA 1000 单扇区走 LBA28 路径 `0x30`**，`0x34` 是 LBA48 扩展写（盘大 / 扇区多时用） |
| ③ 传参数 | LBA28：`0xE0 \| slave<<4 \| lba>>24` 写 DRIVE，再写 SECCOUNT / LBA0~2；LBA48：先写高 8 位再写低 8 位，共 6 个 LBA 字节。每次写寄存器之间 `delay400()`（读 4 次备用状态寄存器） |
| ④ 发命令 | `outb(REG_COMMAND, CMD_WRITE_PIO /* 0x30 */ 或 CMD_WRITE_PIO_EXT /* 0x34 */)` |
| ⑤ 搬数据 | 每个扇区：`delay400()` → `wait_drq()`（等 DRQ，出错 / 超时返回负）→ `outsw(REG_DATA, p, 256)`（256 个 16 位字 = 512 B） |
| ⑥ **刷缓存** | 全部扇区发完：`wait_not_busy()` → `outb(REG_COMMAND, CMD_FLUSH_CACHE /* 0xE7 */)` → `delay400()` → `wait_not_busy()`。**没有这一步，断电 / 关 QEMU 后盘上可能还是旧数据** |

- 所有等待都有 2000 ms 超时（`TIMEOUT_MS`），失败返回负数，不会卡死内核。
- 命令号：`CMD_WRITE_PIO 0x30`、`CMD_WRITE_PIO_EXT 0x34`、`CMD_FLUSH_CACHE 0xE7`
  （和读的 `0x20` / `0x24`、IDENTIFY 的 `0xEC` 放在一起）。
- ATA 驱动 `probe()` 成功注册块设备时挂上 `d->dev.write = ata_write`；没实现 `write` 的设备
  由 `blockdev_writable()` 判成只读，**不需要每个驱动自己保证"不支持写"的语义**。

## 七、失败与退化（不会因为持久化起不来）

| 情况 | 行为 | 日志 |
|---|---|---|
| 没有 ATA 盘（如 q35 用 AHCI） | `ready=0`，设置只存内存，`persist_save()` 空操作 | `persist: no writable boot disk, settings stay in RAM` |
| 启动盘只读 / 驱动没 `write` | 同上 | 同上 |
| 读 LBA 1000 失败 | `loaded=0`，用默认值，**仍然可以写**（下次改设置会写） | `persist: cannot read saved state` |
| magic / version / checksum 不匹配 | `loaded=0`，当首次开机，用默认值 | `persist: no saved state (first boot)` |
| 写失败（返回负） | 忽略返回值：内存里已经生效，只是这次没落盘；下次改设置再试 | 无额外日志（不影响用户操作） |
| 断电发生在写扇区中途 | 下次开机 checksum 不通过 → 当首次开机回默认；不会崩 | `persist: no saved state (first boot)` |

**为什么退化是"静默"的**：持久化是便利功能，不是启动必需。任何失败都不应该挡住开机、
不应该弹框、不应该让 `make run` 直接失败；一行串口日志足够开发者定位。

## 八、测试方法

### `test-persist.sh`（两次启动）

1. 把 `build/os-image.bin` 复制成 `build/persist-test.img`（不污染默认镜像）。
2. 用 Python 把副本的 **LBA 1000 清成全 0**，模拟"新盘首次开机"。
3. **第一次启动**（`-M pc`，带 `usb-tablet` 和 QMP 用来拖鼠标）：
   - `settings set bg ocean`
   - `settings set accent green`
   - `settings set clock_tz 4`（= UTC+8）
   - `desktop` 进桌面，把 Terminal 图标长按拖到吸附点 `(224, 304)`，`esc` 退出；
   - 断言：出现 `persist: no saved state`、`icon dropped`（说明拖动落盘路径走过了）。
4. **第二次启动**（同一块 `persist-test.img`，不重装）：
   - `settings` 打印全部键、`desktop` 后 `esc`、`wminfo`；
   - 断言：`persist: loaded settings + icon positions from disk`、`bg = ocean`、
     `accent = green`、`clock_tz = UTC+8`、`icons=224,304;136,620`。
5. 共 **7 项断言**，任意一项失败脚本返回非 0；通过的项数由测试记录回填（不在文档里预写结果）。

注意：图标位置只有**进过桌面**（`wm_run()`）才会从 `persist_icon_x/y` 覆盖默认值，
所以第二次启动必须先 `desktop` 再 `wminfo`，直接在命令行 `wminfo` 看到的还是默认坐标。

### `test-boot.sh`

启动前先调 `zero_persist()` 把 LBA 1000 清零，保证每次跑内核测试都从**默认设置**开始 ——
否则上一轮跑 `settings set ...` 留下的值会改变 `settings`、`wminfo` 的输出，让断言随机失败。

### 手工验证

```bash
cd versions/v0.28-macos
make
./test-persist.sh                                   # 两次启动的持久化测试
# 或者手动：改设置 → 关 QEMU → 用同一个镜像再启动 → settings 看值还在不在
```

## 九、以后（v0.27）

| 内容 | 为什么不在第一版（v0.26） |
|---|---|
| **审计日志落盘** | 要按"条目"追加写、要考虑循环覆盖 / 空间上限，本质上是文件系统的事；先在内存环形缓冲里 |
| **完整文件系统** | 块分配表 / 超级块 / 目录 / 文件读写 / 崩溃一致性，工作量远大于一个扇区；先验证 ATA 写链路 |
| **原子写 / 双份备份** | 需要"写两份 + 序号 + 校验选新"或日志，依赖扇区数变多；等文件系统一起设计 |
| **AHCI / NVMe 写** | 现在只有 ATA PIO 驱动有 `write`；AHCI / NVMe 用 DMA，要新驱动，但块设备接口（`write` 指针）已经预留好了 |
| **配置版本迁移** | 布局变化时 `version` 加一，旧扇区按"不认识"回默认 —— 以后要迁移再写升级逻辑 |

---

**相关文档**：[`release-notes/v0.28.md`](../release-notes/v0.28.md) ·
[`docs/agent-design.md`](agent-design.md) · [`versions/README.md`](../versions/README.md)
