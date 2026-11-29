# v0.31 测试记录

## 本版内容

**最小文件系统（flat namespace）**：启动盘 LBA 400 起 600 个扇区（400..999），
不碰内核（1..384）和持久化配置扇区（1000）。

| 区域 | LBA | 大小 |
|---|---|---|
| 超级块 | 400 | 1 扇区（magic `zeroAOSf` + 版本 + 布局参数 + 校验） |
| inode 表 | 401..404 | 32 个 inode × 64 字节 |
| 数据块位图 | 405 | 1 扇区（1 = 已用） |
| 数据区 | 406..999 | 594 块 × 512B（约 297KB） |

- 文件按连续块分配；9 个 API：`fs_init/fs_format/fs_list/fs_create/fs_write_file/fs_read_file/fs_delete/fs_exists/fs_info`
- shell 命令：`ls` / `cat` / `write` / `rm` / `mkfs` / `fsinfo`
- 内核启动在 `persist_init()` 之后 `fs_init()`：无有效超级块自动格式化；
  启动日志 `zeroAOS kernel v0.31: fs ready (600 sectors, 32 inodes)`

## 测试结果

### 文件系统（`test-fs.sh`，同一镜像重启两次）

| 测试项 | 结果 |
|---|---|
| 首次启动：自动格式化、文件系统可用 | ✅ |
| 写文件 `hello.txt`、ls 列出、cat 内容正确 | ✅ |
| fsinfo：块数 594、2 个文件 | ✅ |
| rm 删除后不再列出 | ✅ |
| 第二次启动：`notes.txt` 还在（持久化） | ✅ |
| 第二次启动：cat 读到最新内容、1 个文件 | ✅ |
| **合计** | ✅ **9/9** |

### 内核全量（五配置串行）

| 配置 | 命令 | 结果 |
|---|---|---|
| `-M pc`（默认，32MB） | `./test-boot.sh` | ✅ **186/186** |
| `-M q35` | `MACHINE=q35 ./test-boot.sh` | ✅ **175/175**（q35 无 ATA 盘，文件系统用例按无盘分支） |
| `-M pc -m 2` | `MEM=2 ./test-boot.sh` | ✅ **182/182** |
| `-M pc -m 1024` | `MEM=1024 ./test-boot.sh` | ✅ **186/186** |
| `-M pc -cpu 486` | `CPU=486 ./test-boot.sh` | ✅ **178/178**（USB 阶段按已知限制跳过） |

### GUI / 设置 / 持久化 / 应用 / GPU

| 测试项 | 结果 |
|---|---|
| `test-gui.sh` | ✅ **7/7** |
| `test-settings.sh` | ✅ **14/14** |
| `test-persist.sh` | ✅ **7/7** |
| `test-apps.sh` | ✅ **3/3** |
| `test-gpu.sh`（virtio-gpu） | ✅ **5/5** |

### 管理 API / MCP

| 测试 | 结果 |
|---|---|
| `agent/test_api.sh` | ✅ **18/18** |
| `agent/test_mcp.py` | ✅ **14/14** |

## 复现命令

```bash
cd versions/v0.31-fs
make
./test-fs.sh          # 文件系统：两次启动
./test-boot.sh        # 可加 MACHINE=q35 / MEM=2 / MEM=1024 / CPU=486
./test-gui.sh
./test-settings.sh
./test-persist.sh
./test-apps.sh
./test-gpu.sh
```

## 已知限制

- **没有子目录 / 权限 / 时间戳**：只有 flat namespace，文件名字符串直接当键
- **连续块分配**：删除/重写会留下空洞，长期使用会碎片化（没有 fsck / 整理）
- 没有 journal / 掉电一致性保证；`cat` 上限 8KB；只支持 ata0 启动盘
- 文件创建/删除/写入只在 shell 命令里用，还没有暴露成工具层工具；App 还不会读文件（v0.32 接）
- 其他继承 v0.30（4GB 以上物理内存不可用、GPU 仅 2D、OS Agent 优化动作仍是建议等）
