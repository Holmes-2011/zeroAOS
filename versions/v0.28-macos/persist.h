#ifndef PERSIST_H
#define PERSIST_H

/* v0.26：把设置和桌面图标位置存到启动盘上。

   位置：启动盘（ata0）的 LBA 1000（512KB 镜像一共 1024 个扇区，内核只用到前 384 个，
   后面是补零区，所以 1000 是安全的"保留扇区"）。
   内容：512 字节的一个扇区，8 字节 magic + 版本 + 校验 + 12 个设置值 + 4 个图标坐标。
   启动时读回并覆盖内存里的默认值；改设置 / 拖图标后立即写回。

   没有可写启动盘（比如只读挂载）时静默退回"只在内存里"，不影响系统启动。 */

#include "settings.h"

#define PERSIST_LBA      1000
#define PERSIST_ICONS    4
#define PERSIST_SECTOR   512

void persist_init(void);                 /* kmain：ata_init 之后调用，读回上次保存的状态 */
int  persist_ready(void);                /* 1 = 有可写启动盘 / 保存功能可用 */
int  persist_loaded(void);               /* 1 = 这次启动确实读到了上次保存的状态 */

int  persist_icon_x(int i);              /* 上次保存的图标坐标；没有保存值时返回 -1 */
int  persist_icon_y(int i);
void persist_set_icon(int i, int x, int y);

void persist_save(void);                 /* 把当前设置 + 图标坐标写回启动盘 */

#endif
