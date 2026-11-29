# v0.30 测试记录

## 本版内容

**内存上限 768MB → 4GB - 1MB**（32 位非 PAE 页表能表示的物理地址上限）：

- `pmm.h`：`PHYS_LIMIT` `0x30000000` → `0xFFF00000`；新增 `PHYS_WINDOW`（直接映射窗口仍 **768MB**）、
  `pmm_alloc_low_page()` / `pmm_low_pages()`
- `pmm.c`：E820 裁剪与 `max_addr` 上限抬到 4GB - 1MB；页位图按 4GB 规模准备（最大约 128KB）；
  `pmm_alloc_page()` 可以从整张位图分配（可能返回 768MB 以上的页）；新增低地址分配器，
  只扫 `< 768MB` 的帧
- `paging.c`：直接映射只映射到 `min(pmm_max_addr, 768MB)`；页目录 / 页表改用 `pmm_alloc_low_page()`
- `memtest.c` / `demand.c`：这些要用 `P2V()` 访问的调用者改用低地址页
- `heap.c` 堆扩张、`gfx.c` 后台 / 合成缓冲继续走 `paging_map()`，因此可以用 768MB 以上的物理页
- 启动日志新增 `memory: PMM supports up to 4GB - 1MB, direct map window 768MB`；
  `mem` 显示真正统计到的 usable 页数；`test-boot.sh` 的 E820 对账上限改到 4GB - 1MB

## 测试结果

### 内存扩展（多配置，同一套用例）

| 配置 | `mem` 统计（usable 页） | 结果 |
|---|---|---|
| `-m 32`（默认 pc） | 约 7.8k 页（≈31MB） | ✅ **186/186** |
| `-m 2`（pc） | 约 0.5k 页（≈2MB） | ✅ **182/182** |
| `-m 1024`（pc） | 约 26 万页（≈1GB） | ✅ **186/186** |
| `-m 2048`（pc） | 约 52 万页（≈2GB） | ✅ **186/186** |
| `-M q35 -m 4096` | 约 52 万页（4GB 以下约 2GB，其余在 4GB 以上） | ✅ **175/175** |
| `-M q35`（默认 32MB） | 约 7.8k 页 | ✅ **175/175** |
| `-cpu 486`（pc） | 约 7.8k 页 | ✅ **178/178**（USB 阶段按已知限制跳过） |

### GUI / 设置 / 持久化 / 应用

| 测试项 | 结果 |
|---|---|
| `test-gui.sh` | ✅ **7/7** |
| `test-settings.sh` | ✅ **14/14** |
| `test-persist.sh` | ✅ **7/7** |
| `test-apps.sh` | ✅ **3/3** |

### 管理 API / MCP

| 测试 | 结果 |
|---|---|
| `agent/test_api.sh` | ✅ **18/18** |
| `agent/test_mcp.py` | ✅ **14/14** |

## 复现命令

```bash
cd versions/v0.30-mem
make
./test-boot.sh                         # 可加 MACHINE=q35 / MEM=1024 / MEM=2048 / MACHINE=q35 MEM=4096 / CPU=486 / MEM=2
./test-gui.sh
./test-settings.sh
./test-persist.sh
./test-apps.sh
./test-gpu.sh                          # virtio-gpu（v0.29 起）
```

## 已知限制

- **4GB 以上物理内存用不到**：32 位非 PAE 页表只能表示 4GB 以内的物理地址；
  q35 4GB 机型 4GB 以下只放约 2GB，其余在 4GB 以上（32 位内核看不到）
- 直接映射窗口仍 768MB：超过窗口的页必须经 `paging_map()` 映射后才可访问，不能再用 `P2V()`
- 内核堆虚拟上限仍 128MB（`0xF0000000~0xF7FFFFFF`），高地址页主要给堆 / 图形缓冲使用
- 页表、`memtest`、按需分页区等必须使用低地址页（`pmm_alloc_low_page()`）
- 其他继承 v0.29（无完整文件系统、OS Agent 优化动作仍是建议、GPU 仅 2D 等）
