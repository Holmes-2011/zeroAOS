# v0.29 测试记录

## 本版内容

**virtio-gpu 2D 驱动**（根治 UTM 里 virtio-vga 的花屏）：

- `virtio_gpu.c/.h`：支持 **legacy**（I/O BAR，队列选择/QSIZE/QADDR/QNOTIFY）与
  **modern virtio-pci**（PCI capability 列表：common / notify / device；ack VIRTIO_F_VERSION_1；
  写 queue_size / desc / avail / used 物理地址；按 queue_notify_off × multiplier 通知）
- 控制队列命令：`GET_DISPLAY_INFO`、`RESOURCE_CREATE_2D`（B8G8R8X8_UNORM）、
  `RESOURCE_ATTACH_BACKING`（每页 4KB）、`SET_SCANOUT`、
  `TRANSFER_TO_HOST_2D`、`RESOURCE_FLUSH`
- `gfx.c`：后台缓冲分配时记录物理页；`gfx_gpu_start()` 把后台缓冲 attach 成 GPU 资源；
  `gfx_present()` / `gfx_present_all()` 在 GPU 模式走 TRANSFER+FLUSH；
  光标与拖动合成（`gfx_front_*`、`gfx_present_comp`）在 GPU 模式写后台缓冲并 flush；
  没有 virtio-gpu 时**自动回退 VBE LFB**（原路径不变）
- 新增 `test-gpu.sh`：`-device virtio-vga`（modern-only 环境）下 5 项检查

## 测试结果

### GPU 专项（`test-gpu.sh`，QEMU 10 + virtio-vga + Skylake-Client + 64MB）

| 测试项 | 结果 |
|---|---|
| modern PCI 初始化成功（`virtio-gpu 2D ready (modern PCI)`） | ✅ |
| 读到主机显示尺寸（1280x800） | ✅ |
| 扫出画面里有 Terminal 图标磁贴像素 | ✅ |
| 扫出画面里有任务栏 Exit 红色像素 | ✅ |
| 光标在 GPU 模式下可见（白色描边 + 黑色箭头） | ✅ |
| **合计** | ✅ **5/5** |

### 内核全量（六配置串行，每次单实例）

| 配置 | 命令 | 结果 |
|---|---|---|
| `-M pc`（默认，32MB） | `./test-boot.sh` | ✅ **186/186** |
| `-M q35` | `MACHINE=q35 ./test-boot.sh` | ✅ **175/175** |
| `-M pc -m 2` | `MEM=2 ./test-boot.sh` | ✅ **182/182** |
| `-M pc -m 1024` | `MEM=1024 ./test-boot.sh` | ✅ **186/186** |
| `-M q35 -m 4096` | `MACHINE=q35 MEM=4096 ./test-boot.sh` | ✅ **175/175** |
| `-M pc -cpu 486` | `CPU=486 ./test-boot.sh` | ✅ **178/178**（USB 阶段按已知限制跳过） |

> 六配置都走 std VGA → VBE 回退路径，验证驱动没破坏原有显示。

### GUI / 设置 / 持久化 / 应用

| 测试项 | 结果 |
|---|---|
| `test-gui.sh` | ✅ **7/7** |
| `test-settings.sh` | ✅ **14/14** |
| `test-persist.sh` | ✅ **7/7** |
| `test-apps.sh`（预览/播放器） | ✅ **3/3** |

### 管理 API / MCP

| 测试 | 结果 |
|---|---|
| `agent/test_api.sh` | ✅ **18/18** |
| `agent/test_mcp.py` | ✅ **14/14** |

## 复现命令

```bash
cd versions/v0.29-gpu
make
make AUTO_DESKTOP=1 BUILD=build-autostart
./test-gpu.sh          # virtio-vga（modern PCI）
./test-boot.sh         # std VGA 回退
./test-gui.sh
./test-settings.sh
./test-persist.sh
./test-apps.sh
```

## 已知限制

- **只有 2D**：没有 virgl/3D；绘制仍由 guest CPU 完成，GPU 只负责扫描输出
- modern 路径只 ack `VIRTIO_F_VERSION_1`；legacy 路径保留但未在真实 legacy 设备上实测
- PCI BAR 固定映射到虚拟地址 `0xF9000000` 起（每 BAR 64KB）
- UTM 的显示设备是 modern-only virtio-vga；本驱动已覆盖；老版本 QEMU/真机 legacy 设备尚未验证
- 其他继承 v0.28（无完整文件系统、OS Agent 优化动作仍是建议等）
