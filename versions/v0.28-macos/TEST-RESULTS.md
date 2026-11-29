# v0.28 测试记录

## 本版内容（AOS 架构 + macOS 观感 + 基础应用）

1. **AOS 双层 Agent**（见 `docs/aos-architecture.md`）：
   - 顶层 Agent 服务层 `agent_service.c/.h`：应用登记（Terminal / Settings）、`agent_request()` 统一入口，
     请求全部转到 `tools_invoke()`（权限 / 确认框 / 审计不变）
   - **OS Agent（第二层 Agent = 操作系统本身）** `os_agent.c/.h`：`report`（运行时长 / 空闲页 / 堆 / 磁盘）、
     `optimize`（内存压力与堆压力阈值判断 + 建议）、`policy`（阈值）；`os_agent_tick()` 每秒观察一次资源
   - 新命令 `aos`、`agent`；新工具 `os_agent`（只读）
2. **macOS 风格窗口**：交通灯（红=关闭 / 黄=最小化 / 绿=最大化）、标题居中、4×4 超采样 AA 圆角、
   窗口拖动 / 最小化 / 最大化
3. **四个基础应用**：Terminal、Settings、**Preview**（3 张程序化图片，左右翻页 / 方向键）、
   **Player**（3 首内置旋律，PC 扬声器 PIT 通道 2，播放/暂停/切歌 + 进度条）
4. **持久化 v2**：启动盘 LBA 1000 扇区，magic/version/checksum + 12 个设置 + **4 个图标坐标**；
   设置修改 / 图标拖动后立即落盘，重启恢复
5. **渲染优化**：壁纸缓存 3MB（渐变/网格/柔光只算一次）；`gfx` 行拷贝从 `memcpy`（rep movsb）
   改为 32 位字循环；图标 4×4 超采样抗锯齿 sprite

## 测试结果

### 基础应用（`test-apps.sh`，单独一台 QEMU）

| 测试项 | 结果 |
|---|---|
| 预览：点图标后窗口出现（日落画面亮色像素） | ✅ |
| 播放器：空格开始播放（串口 `wm: player playing track=`） | ✅ |
| 播放器：窗口出现（深色正文像素） | ✅ |
| **合计** | ✅ **3/3** |

### GUI / 设置 / 持久化

| 测试项 | 结果 |
|---|---|
| `test-gui.sh`（桌面 4 个应用图标 / 点图标开 Terminal、Settings / 任务栏 Exit 关机） | ✅ **7/7** |
| `test-settings.sh`（鼠标 11 项 + 键盘导航 3 项；4 个图标位置断言） | ✅ **14/14** |
| `test-persist.sh`（两次启动：设置 + 4 个图标位置保持） | ✅ **7/7** |

### 内核全量（六配置串行，每次单实例）

| 配置 | 命令 | 结果 |
|---|---|---|
| `-M pc`（默认，32MB） | `./test-boot.sh` | ✅ **186/186** |
| `-M q35` | `MACHINE=q35 ./test-boot.sh` | ✅ **175/175** |
| `-M pc -m 2` | `MEM=2 ./test-boot.sh` | ✅ **182/182** |
| `-M pc -m 1024` | `MEM=1024 ./test-boot.sh` | ✅ **186/186** |
| `-M q35 -m 4096` | `MACHINE=q35 MEM=4096 ./test-boot.sh` | ✅ **175/175** |
| `-M pc -cpu 486` | `CPU=486 ./test-boot.sh` | ✅ **178/178**（USB 阶段按已知限制跳过） |

### 管理 API / MCP 回归

| 测试 | 结果 |
|---|---|
| `agent/test_api.sh`（HTTP `/v1/*`，18 项） | ✅ **18/18** |
| `agent/test_mcp.py`（MCP stdio，14 项） | ✅ **14/14** |

## 复现命令

```bash
cd versions/v0.28-macos
make
./test-boot.sh        # 六配置：MACHINE=q35 / MEM=2 / MEM=1024 / CPU=486 / MACHINE=q35 MEM=4096
./test-gui.sh
./test-settings.sh
./test-persist.sh
./test-apps.sh        # 预览 / 零度播放器
```

## 已知限制

- **无 GPU 加速**：QEMU TCG 下纯 CPU 渲染；virtio-gpu/virgl 驱动未实现（显示后端接口先留好）
- **无完整文件系统**：只有 LBA 1000 一个配置扇区；预览/播放器用内置内容，不能读写用户文件
- **OS Agent 的优化动作仍是"判断 + 建议"**：内存回收、调度配额、刷新率/功耗策略尚未真正执行
- **Player 走 PC 扬声器**：不依赖声卡；宿主静音时听不到声音，但硬件时序正确地驱动 PIT 通道 2
- 其他继承 v0.25~v0.27：桌面只有 4 个应用、`AUTO_DESKTOP=1` 不能 ESC 退出、486 CPU 模型下 USB 阶段无法测
