# v0.27 测试记录

## 本版内容

- 观感：渐变/网格/柔光背景、圆角渐变图标、8 层柔和阴影、渐变任务栏
- 渲染优化：壁纸缓存（3MB，只算一次）、`gfx` 行拷贝改 32 位字循环、图标 4×4 超采样 AA
- 交互：图标悬停柔光、任务栏 RTC 时钟
- 沿用 v0.26：桌面应用化（Terminal / Settings）、长按拖动 + 持久化、设置 app 四页签

## 测试结果

| 测试 | 结果 |
|---|---|
| 内核 pc 全量 | ✅ **182/182** |
| `test-gui.sh` | ✅ **7/7** |
| `test-settings.sh` | ✅ **14/14** |
| 六配置矩阵 / API / MCP | 本版未重跑（对应代码未改，沿用 v0.26 记录） |

## 复现

```bash
cd versions/v0.27-desktop
make
./test-boot.sh
./test-gui.sh
./test-settings.sh
```
