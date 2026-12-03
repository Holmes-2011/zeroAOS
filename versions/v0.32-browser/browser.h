#ifndef BROWSER_H
#define BROWSER_H

/* v0.32：最小的本地浏览器。页面来源：
     aos://home   内置欢迎页
     aos://about  内置关于页
     fs://name    从 zeroAOS 文件系统读（例如 fs://home.html）
   只做简单 HTML 渲染（h1/h2/p/li/a + 实体），不支持脚本 / CSS / 网络。 */

void        browser_load(const char *url);
void        browser_draw(int x, int y, int w, int h);
int         browser_key(int c);              /* 返回 1 = 需要重绘 */
int         browser_click(int x, int y);     /* 返回 1 = 需要重绘 */
const char *browser_url(void);

#endif
