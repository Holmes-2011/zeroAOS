#ifndef CONSOLE_H
#define CONSOLE_H

#include "vga.h"

/* 控制台：同一份文字同时写到屏幕和串口。
   屏幕给人看；串口给自动测试和调试看（QEMU 能把它存成文件） */

void console_putc(char c);

/* v0.24：桌面终端接管屏幕输出。设置 sink 后 console_putc 只往 sink 和串口写，
   不再画 VGA/帧缓冲文字控制台（桌面在画自己的窗口）。传 NULL 恢复。 */
typedef void (*console_sink_fn)(char c);
void console_set_sink(console_sink_fn fn);
void console_write(const char *str);
void console_write_dec(unsigned int n);
void console_write_hex(unsigned int n);          /* 0x 开头，固定 8 位 */
void console_set_color(enum vga_color fg);       /* 只影响屏幕，串口没有颜色 */
void console_set_colors(enum vga_color fg, enum vga_color bg);   /* 带背景色（确认框用） */

#endif
