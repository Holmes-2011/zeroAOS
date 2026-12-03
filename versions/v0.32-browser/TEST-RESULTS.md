# v0.32 测试记录

## 本版内容

1. **Browser 应用（第 5 个桌面应用）**
   - 页面来源：`aos://home`、`aos://about`（内置），`fs://name`（从文件系统读）
   - HTML 子集：`h1/h2/p/li/a/br` + 实体 `&lt; &gt; &amp; &quot; &nbsp;`；78 字符行宽；最多 64 行 / 8 个链接
   - 交互：H/R 工具栏按钮、`h` 首页、`r` 重载、`j/k` 滚动、空格翻页、`1-8` 打开链接；鼠标可点按钮和链接
   - 串口日志：`browser: open <url> (<lines> lines, <links> links)`
2. **文件系统**：`fs_seed_demo()` 新增 `home.html`、`about.html`（seeding 共 5 个文件）
3. **花屏修复**：鼠标移动不再做小矩形局部重绘（会把该区域刷黑、形成黑色拖影/圆环），改为整屏 `full_redraw()`；GPU 模式下光标 flush 同时镜像到 VBE LFB
4. 桌面：第 5 个图标 Browser（地球），窗口 660×500，任务栏 5 个按钮

## 测试结果

| 项 | 结果 |
|---|---|
| `test-browser.sh`（打开 / 解析链接 / 跳转 / 地址栏与链接像素） | ✅ **5/5** |
| `test-fs.sh`（seeding 5 文件、写读删、exec、工具、重启持久化） | ✅ **14/14** |
| `test-gui.sh` | ✅ **7/7** |
| `test-settings.sh` | ✅ **14/14** |
| `test-persist.sh` | ✅ **7/7** |
| `test-apps.sh`（预览 demo.img / 播放器） | ✅ **3/3** |
| `test-gpu.sh`（virtio-gpu，含光标） | ✅ **5/5** |
| `test-boot.sh`（pc，32MB） | ✅ **186/186** |
| `agent/test_api.sh` | ✅ **18/18** |
| `agent/test_mcp.py` | ✅ **14/14** |

## 复现命令

```bash
cd versions/v0.32-browser
make
make AUTO_DESKTOP=1 BUILD=build-autostart
./test-browser.sh
./test-fs.sh
./test-boot.sh
./test-gui.sh
./test-settings.sh
./test-persist.sh
./test-apps.sh
./test-gpu.sh
```

## 已知限制

- **没有网络协议栈**：浏览器只支持 `aos://` 和 `fs://`，HTTP/HTTPS 显示 Unsupported URL
- HTML 只支持很小的子集：无 CSS、无 JS、无表格、无图片标签、无相对链接
- 图标位置持久化只覆盖前 4 个（Browser 图标拖动后重启回默认 448,620）
- 旧盘升级不会自动补 `home.html` / `about.html`（seeding 以 hello.bin 是否存在为准），需要 `mkfs` 或手动 `write`
- 窗口拖动仍走合成缓冲路径；鼠标移动为了正确性做了整屏重绘（性能优化放到 v0.32.1 脏矩形）
