#ifndef FS_H
#define FS_H

/* v0.31.1：最小文件系统（flat namespace，一个根目录）。
   放在启动盘（ata0）的保留区：LBA 400 起 600 个扇区（400..999），不碰内核（1..384）
   和持久化配置扇区（1000）。

   布局：
     LBA 400           超级块（magic "zeroAOSf" + 版本 + 布局参数）
     LBA 401..404      32 个 inode × 64 字节
     LBA 405           数据块位图（1 = 已用）
     LBA 406..999      数据区（每块 1 扇区 = 512 字节）

   文件按"连续块"分配：简单但对小文件足够；不实现子目录、权限、时间戳。 */

#define FS_MAGIC "zeroAOSf"

int  fs_init(void);                 /* 读超级块；无效就格式化，返回 1 = 可用 */
int  fs_format(void);               /* 清空所有 inode + 位图 */
int  fs_ready(void);

int  fs_list(char *out, unsigned int cap);     /* 每行：name size */
int  fs_create(const char *name);
int  fs_write_file(const char *name, const char *data, unsigned int len);
int  fs_read_file(const char *name, char *buf, unsigned int cap, unsigned int *out_len);
int  fs_delete(const char *name);
int  fs_exists(const char *name);
int  fs_info(char *out, unsigned int cap);     /* 总块 / 已用 / 空闲 / 文件数 */
int  fs_seed_demo(void);                       /* v0.31.1：首次格式化后写入 hello.bin / demo.img / song.txt */

#endif
