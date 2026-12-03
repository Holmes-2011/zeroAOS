#ifndef WM_H
#define WM_H

/* 桌面 / 窗口管理（v0.19）：两个窗口、鼠标指针、点击聚焦、拖标题栏移动。
   进入桌面后独占屏幕，按 ESC 回命令行。 */

void wm_run(int autostart);   /* 1 = 开机自启：无文本退路，Exit 关机；0 = 命令行进入，ESC 退回 */
void wm_info(void);     /* 把窗口位置 / 焦点打印到串口（测试用） */

#endif
