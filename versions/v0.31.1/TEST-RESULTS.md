# v0.31.1 测试记录

## 本版内容

文件系统增强（基于 v0.31 的最小 FS）：

1. **演示文件 seeding**：首次格式化后自动写入
   - `hello.bin`：flat binary 用户程序（从 `userprog.bin` 嵌入）
   - `demo.img`：64×48 RGB 图（`u16 w, u16 h` + 像素字节，日落画面）
   - `song.txt`：8 行 `freq dur` 旋律文本
2. **`exec <file>`**：从文件系统读 flat binary → `sched_spawn()` 进 ring 3 执行
3. **文件系统工具（5 个，工具总数 15 → 20）**：
   `fs_list` / `fs_read`（只读）、`fs_write`（可撤销）、`fs_delete`（破坏性）、`fs_info`（只读）
4. **App 读文件**：`wm.c` 启动时 `load_app_files()` 读 `demo.img` / `song.txt`；
   Preview 第 1 张图优先显示 `demo.img`（标签 demo.img），Player 第 1 首优先用 `song.txt` 的旋律与时长
5. **UTM 显示修复**（继承 v0.31-fs 工作树修改）：GPU 模式 present 时同时镜像到 VBE LFB，
   解决 UTM 的 virtio-vga 走 VGA 兼容扫描输出导致的黑屏

## 测试结果

### 文件系统（`test-fs.sh`，同一镜像重启两次）

| 测试项 | 结果 |
|---|---|
| 自动格式化 + seeding（hello.bin / demo.img / song.txt） | ✅ |
| 写 / ls / cat / fsinfo / rm | ✅ |
| `exec hello.bin`：从文件加载进 ring 3 并输出 `hello from ring 3` | ✅ |
| `cat song.txt`：读到旋律文本 | ✅ |
| `tool fs_list` / `fs_write` / `fs_read`：工具层文件读写 | ✅ |
| 第二次启动：notes.txt 与 5 个文件仍在 | ✅ |
| **合计** | ✅ **14/14** |

### 内核全量（五配置串行）

| 配置 | 结果 |
|---|---|
| `-M pc`（32MB） | ✅ **186/186** |
| `-M q35` | ✅ **175/175** |
| `-M pc -m 2` | ✅ **182/182** |
| `-M pc -m 1024` | ✅ **186/186** |
| `-M pc -cpu 486` | ✅ **178/178**（USB 阶段按已知限制跳过） |

### GUI / 设置 / 持久化 / 应用 / GPU

| 测试项 | 结果 |
|---|---|
| `test-gui.sh` | ✅ **7/7** |
| `test-settings.sh` | ✅ **14/14** |
| `test-persist.sh` | ✅ **7/7** |
| `test-apps.sh`（含 Preview 读 demo.img） | ✅ **3/3** |
| `test-gpu.sh` | ✅ **5/5** |

### 管理 API / MCP

| 测试 | 结果 |
|---|---|
| `agent/test_api.sh` | ✅ **18/18** |
| `agent/test_mcp.py` | ✅ **14/14** |

## 复现命令

```bash
cd versions/v0.31.1
make
./test-fs.sh
./test-boot.sh              # 可加 MACHINE=q35 / MEM=2 / MEM=1024 / CPU=486
./test-gui.sh
./test-settings.sh
./test-persist.sh
./test-apps.sh              # Preview 应显示 demo.img
./test-gpu.sh
```

## 已知限制

- 文件系统仍是 flat namespace / 连续块分配 / 无 journal；`cat` 上限 8KB；只支持 ata0
- `exec` 只支持 flat binary（无 ELF 解析、无参数传递、无动态链接）
- Preview 只认 `demo.img` 这种 raw RGB 格式；Player 只认 `freq dur` 文本
- UTM 镜像修复是"双写"（GPU 资源 + VBE LFB），present 成本翻倍；等 UTM 显示通路确认后可去掉
- 其他继承 v0.31（无子目录/权限/时间戳、4GB 以上物理内存不可用、GPU 仅 2D 等）
