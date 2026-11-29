#ifndef SHELL_H
#define SHELL_H

/* 内核命令行：从键盘读一行 → 拆出命令名和参数 → 查命令表执行。
   这张表只是人用的入口；Agent 能调用的工具登记在 tools.c 的表里
   （带参数格式和权限等级），和这里不重复。 */

void shell_run(void);   /* 不返回 */

/* v0.24：给图形终端用——执行一行（和命令行完全相同），以及打印提示符。 */
void shell_exec_line(const char *line);
void machine_poweroff(void);   /* v0.24：ACPI S5，关不掉就 halt */
void shell_prompt(void);

#endif
