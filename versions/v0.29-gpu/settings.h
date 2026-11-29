#ifndef SETTINGS_H
#define SETTINGS_H

/* 系统设置（v0.25）：内核里的一张小键值表。

   三处入口读写同一份数据：
     * 命令行 / 图形终端：`settings` 命令（shell.c 的 cmd_settings）
     * 桌面「设置」app：wm.c 的 Settings 窗口（点一下立即生效）
     * Agent：工具层的 `settings` 工具（走权限 / 审计，和别的工具一样）

   一共 12 个键，分四类（桌面「设置」app 里也是四个页签）：
     主题：bg / accent / term_fg / shadow / grid
     开发者：idle_exit / telstream
     API：api（内核 UDP API 总开关）
     控件：widget_clock / clock_24h / clock_tz / widget_stats（桌面小部件）
   还没有文件系统，所以设置只存在内存里：重启恢复默认值（已知限制，
   持久化留给做文件系统的那一版）。 */

enum settings_key {
    SET_BG = 0,        /* 桌面背景主题: dark / ocean / sunset */
    SET_ACCENT,        /* 强调色（标题栏 / 任务栏）: blue / green / purple / orange */
    SET_TERM_FG,       /* 终端文字颜色: white / green / amber */
    SET_SHADOW,        /* 窗口阴影: off / on */
    SET_GRID,          /* 桌面背景网格: off / on */
    SET_IDLE_EXIT,     /* 桌面空闲 60 秒自动回命令行: off / on */
    SET_TELSTREAM,     /* 遥测流（串口 T,... 行）: off / on */
    SET_API,           /* 内核 UDP API 总开关: off / on */
    SET_WIDGET_CLOCK,  /* 桌面时钟小部件: off / on */
    SET_CLOCK_24H,     /* 时钟 24 小时制: off / on */
    SET_CLOCK_TZ,      /* 时钟时区: UTC / UTC+1 / UTC+3 / UTC+5:30 / UTC+8 / UTC-5 / UTC-8 */
    SET_WIDGET_STATS,  /* 桌面系统状态小部件: off / on */
    SET_KEY_COUNT
};

void settings_init(void);                       /* 键表填默认值（kmain 里调用一次） */

int  settings_get(enum settings_key k);         /* 当前值（越界返回 0） */
int  settings_get_default(enum settings_key k); /* 默认值 */
int  settings_value_count(enum settings_key k); /* 这个键有几个可选值 */

const char *settings_name(enum settings_key k);                 /* "bg" */
const char *settings_desc(enum settings_key k);                 /* 一句话说明 */
const char *settings_value_name(enum settings_key k, int v);    /* "ocean"；越界返回 "?" */

/* 把文本解析成键 / 值。返回 0 成功，-1 不认识。
   值既接受名字（"ocean"）也接受序号（"1"），方便脚本和测试。 */
int  settings_parse(const char *key_text, enum settings_key *out);
int  settings_parse_value(enum settings_key k, const char *text, int *out);

/* 改一个键。1 = 这个键和值都合法（已经生效），0 = 键或值非法。
   值没变时不重复记事件，但同样返回 1。 */
int  settings_set(enum settings_key k, int v);

/* v0.26：从磁盘恢复用——只写值 + 应用副作用，不记事件、不再触发保存 */
int  settings_restore(enum settings_key k, int v);

/* 全部恢复默认，返回实际改了几个键 */
int  settings_reset(void);

/* 开机以来一共改过多少次（桌面用来判断要不要重画，测试用来核对） */
unsigned int settings_changes(void);

/* 命令行 / 终端里打印 */
void settings_print(void);                 /* 全部键一览 */
void settings_print_line(enum settings_key k);

#endif
