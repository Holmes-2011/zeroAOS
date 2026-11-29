#ifndef TERM_H
#define TERM_H

/* v0.24：图形桌面里的终端（屏幕缓冲 + 行编辑）。
   输出走 console sink（console_set_sink(term_putc)），输入由桌面键盘事件喂进来。 */

#define TERM_COLS 94
#define TERM_ROWS 32
#define TERM_LINE_MAX 200

void term_init(void);
void term_putc(char c);              /* 终端输出：\n \r \b 和可打印字符 */
void term_input_char(char c);        /* 键盘输入：回车执行 shell_exec_line */
void term_clear(void);

int  term_row_dirty(int row);
void term_row_clean(int row);
int  term_cursor_row(void);
int  term_cursor_col(void);
char term_cell(int row, int col);

#endif
