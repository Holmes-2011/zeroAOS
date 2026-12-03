/* v0.32：最小本地浏览器（HTML 子集 + 文件系统页面）。
   没有网络协议栈，所以只支持 aos:// 内置页和 fs:// 文件页。 */

#include "browser.h"
#include "fs.h"
#include "gfx.h"
#include "kstring.h"
#include "serial.h"

#define BR_LINES    64
#define BR_LINE_LEN 100
#define BR_COLS     78
#define BR_LINKS    8

struct br_line {
    char text[BR_LINE_LEN];
    unsigned char kind;      /* 0 = 正文, 1 = 标题, 2 = 链接 */
    unsigned char link;      /* 链接编号（0 起），kind==2 有效 */
};

static struct br_line lines[BR_LINES];
static int  nlines, scroll;
static char url[64];
static char page[8192];
static char targets[BR_LINKS][64];
static int  nlinks;
static int  cur_link;                 /* 解析时的链接编号，-1 = 无 */
static int  heading;

static int  br_x, br_y, br_w, br_h;   /* 最近一次绘制的窗口矩形（点击用） */
static char scratch[BR_LINE_LEN];
static int  scratch_len;
static int  scratch_link;
static int  scratch_kind;

static int str_eq(const char *a, const char *b) {
    while (*a && *b) { if (*a++ != *b++) return 0; }
    return *a == 0 && *b == 0;
}
static int str_prefix(const char *s, const char *p) {
    while (*p) { if (*s++ != *p++) return 0; }
    return 1;
}
static void str_copy(char *d, const char *s, int cap) {
    int n = 0;
    while (s[n] && n + 1 < cap) { d[n] = s[n]; n++; }
    d[n] = 0;
}
static int str_len(const char *s) { int n = 0; while (s[n]) n++; return n; }
static char upper(char c) { return (c >= 'a' && c <= 'z') ? (char) (c - 'a' + 'A') : c; }

static void flush_line(void) {
    if (scratch_len == 0) return;
    if (scratch_len <= 2 && scratch[0] == '*' && scratch[1] == ' ') return;   /* li 前缀等正文 */
    if (nlines < BR_LINES) {
        str_copy(lines[nlines].text, scratch, BR_LINE_LEN);
        lines[nlines].kind = (unsigned char) (heading ? 1 : (scratch_link >= 0 ? 2 : 0));
        lines[nlines].link = (unsigned char) (scratch_link < 0 ? 0 : scratch_link);
        nlines++;
    }
    scratch_len = 0;
    scratch[0] = 0;
    scratch_link = cur_link;
    scratch_kind = heading;
    scratch_len = 0;
}

static void blank_line(void) {
    if (nlines > 0 && nlines < BR_LINES) {
        str_copy(lines[nlines].text, "", BR_LINE_LEN);
        lines[nlines].kind = 0;
        lines[nlines].link = 0;
        nlines++;
    }
}

static void put_char(char c) {
    if (c == ' ') {
        if (scratch_len == 0) return;
        if (scratch_len > 0 && scratch[scratch_len - 1] == ' ') return;
    }
    if (scratch_len >= BR_COLS - 1) {
        flush_line();
        if (c == ' ') return;
    }
    if (scratch_len + 1 < BR_LINE_LEN) {
        scratch[scratch_len++] = heading ? upper(c) : c;
        scratch[scratch_len] = 0;
    }
}

static void put_text(const char *s) { while (*s) put_char(*s++); }

static void entity(const char *html, int *i) {
    if (str_prefix(html + *i, "&lt;")) { put_char('<'); *i += 4; return; }
    if (str_prefix(html + *i, "&gt;")) { put_char('>'); *i += 4; return; }
    if (str_prefix(html + *i, "&amp;")) { put_char('&'); *i += 5; return; }
    if (str_prefix(html + *i, "&quot;")) { put_char('"'); *i += 6; return; }
    if (str_prefix(html + *i, "&nbsp;")) { put_char(' '); *i += 6; return; }
    put_char(html[*i]);
    (*i)++;
}

static void parse_html(const char *html) {
    int i = 0;
    while (html[i] && nlines < BR_LINES) {
        if (html[i] == '<') {
            char tag[48];
            int t = 0, j = i + 1;
            while (html[j] && html[j] != '>' && t + 1 < (int) sizeof(tag)) tag[t++] = html[j++];
            tag[t] = 0;
            if (html[j] == '>') j++;
            i = j;
            if (tag[0] == '/') {
                char *nm = tag + 1;
                if (str_prefix(nm, "h1") || str_prefix(nm, "h2")) { flush_line(); heading = 0; blank_line(); }
                else if (str_prefix(nm, "p") || str_prefix(nm, "li")) { flush_line(); blank_line(); }
                else if (str_prefix(nm, "a")) { flush_line(); cur_link = -1; scratch_link = -1; }
                continue;
            }
            if (str_prefix(tag, "h1") || str_prefix(tag, "h2")) { flush_line(); heading = 1; continue; }
            if (str_prefix(tag, "p") || str_prefix(tag, "br")) { flush_line(); blank_line(); continue; }
            if (str_prefix(tag, "li")) { flush_line(); put_text("* "); continue; }
            if (str_prefix(tag, "a")) {
                char *h = 0;
                int k;
                for (k = 0; tag[k]; k++) {
                    if (tag[k] == 'h' && tag[k + 1] == 'r' && tag[k + 2] == 'e' && tag[k + 3] == 'f' && tag[k + 4] == '=') {
                        h = tag + k + 5;
                        break;
                    }
                }
                flush_line();
                cur_link = -1;
                if (h && nlinks < BR_LINKS) {
                    char q = *h;
                    int n = 0;
                    if (q == '"' || q == '\'') h++;
                    while (h[n] && h[n] != q && n + 1 < 64) n++;
                    str_copy(targets[nlinks], h, n + 1);
                    cur_link = nlinks++;
                }
                scratch_link = cur_link;
                continue;
            }
            if (str_prefix(tag, "title") || str_prefix(tag, "html") || str_prefix(tag, "body") ||
                str_prefix(tag, "meta") || str_prefix(tag, "head")) { continue; }
            continue;
        }
        if (html[i] == '&') { entity(html, &i); continue; }
        if (html[i] == '\n' || html[i] == '\r' || html[i] == '\t') { put_char(' '); i++; continue; }
        put_char(html[i]);
        i++;
    }
    flush_line();
}

static const char HOME_HTML[] =
    "<h1>zeroAOS Browser</h1>"
    "<p>Local pages are served by the zeroAOS filesystem (fs://). There is no TCP/IP stack yet, so network pages are not available.</p>"
    "<h2>Pages</h2>"
    "<li><a href=\"fs://home.html\">fs://home.html</a> - editable page on the filesystem</li>"
    "<li><a href=\"fs://about.html\">fs://about.html</a> - about this build</li>"
    "<li><a href=\"aos://about\">aos://about</a> - built-in about page</li>"
    "<p>Keys: h = home, r = reload, j / k = scroll, 1-8 = follow link.</p>";

static const char ABOUT_HTML[] =
    "<h1>About zeroAOS</h1>"
    "<p>zeroAOS v0.32 is a 32-bit x86 bare-metal operating system: bootloader, kernel, "
    "preemptive ring-3 scheduler, paging, heap, ATA, USB tablet, PS/2, virtio-net, "
    "virtio-gpu 2D, a 600-sector filesystem, a small desktop and apps.</p>"
    "<p>The browser renders a tiny HTML subset from the filesystem. It has no CSS, no "
    "JavaScript and no network stack yet.</p>"
    "<li><a href=\"aos://home\">back to aos://home</a></li>";

static void load_url(const char *u) {
    int len = 0;
    nlines = 0; nlinks = 0; scroll = 0;
    heading = 0; cur_link = -1; scratch_len = 0; scratch[0] = 0;
    str_copy(url, u, sizeof(url));
    if (str_eq(u, "aos://home") || u[0] == 0) {
        str_copy(url, "aos://home", sizeof(url));
        parse_html(HOME_HTML);
    } else if (str_eq(u, "aos://about")) {
        parse_html(ABOUT_HTML);
    } else if (str_prefix(u, "fs://")) {
        if (fs_read_file(u + 5, page, sizeof(page) - 1, (unsigned int *) &len) == 0 && len > 0) {
            page[len] = 0;
            parse_html(page);
        } else {
            nlines = 0;
            put_text("404 - no such file: "); put_text(u + 5);
            flush_line();
            blank_line();
            put_text("Use the shell to create it: write "); put_text(u + 5); put_text(" <html>...</html>");
            flush_line();
        }
    } else {
        put_text("Unsupported URL: "); put_text(u);
        flush_line();
        blank_line();
        put_text("Only aos://home, aos://about and fs://name are supported.");
        flush_line();
    }
    serial_write_string("browser: open ");
    serial_write_string(url);
    serial_write_string(" (");
    { char t[12]; int n = 0, v = nlines; if (!v) t[n++] = '0'; else while (v) { t[n++] = (char) ('0' + v % 10); v /= 10; } while (n) serial_write_char(t[--n]); }
    serial_write_string(" lines, ");
    { char t[12]; int n = 0, v = nlinks ? nlinks : 0; if (!v) t[n++] = '0'; else while (v) { t[n++] = (char) ('0' + v % 10); v /= 10; } while (n) serial_write_char(t[--n]); }
    serial_write_string(" links)\n");
}

void browser_load(const char *u) { load_url(u); }

const char *browser_url(void) { return url; }

static void draw_text(int x, int y, const char *s, unsigned int color) {
    gfx_text_alpha(x, y, s, color);
}

static void draw_toolbar(void) {
    int x = br_x, y = br_y, w = br_w;
    gfx_fill_rect(x + 8, y + 28, w - 16, 26, 0x001B2430);
    gfx_fill_rect(x + 8, y + 28, w - 16, 1, 0x00303C4E);
    /* 两个小按钮：H / R */
    gfx_fill_rect(x + 12, y + 32, 18, 18, 0x006FA8FF);
    draw_text(x + 17, y + 33, "H", 0x00071018);
    gfx_fill_rect(x + 34, y + 32, 18, 18, 0x00303C4E);
    draw_text(x + 39, y + 33, "R", 0x00C9D4E2);
    draw_text(x + 60, y + 33, url, 0x00A9C4E8);
}

void browser_draw(int x, int y, int w, int h) {
    int i, y0, rows, xoff;
    br_x = x; br_y = y; br_w = w; br_h = h;
    gfx_fill_rect(x, y + 26, w, h - 26, 0x000F1622);
    draw_toolbar();
    y0 = y + 62;
    rows = (y + h - 30 - y0) / 18;
    if (rows < 1) rows = 1;
    if (scroll > nlines - rows) scroll = nlines > rows ? nlines - rows : 0;
    if (scroll < 0) scroll = 0;
    gfx_set_clip(x + 6, y0, w - 12, y + h - 30 - y0);
    for (i = scroll; i < nlines && i < scroll + rows; i++) {
        int ly = y0 + (i - scroll) * 18;
        unsigned int color = 0x00C9D4E2;
        xoff = x + 14;
        if (lines[i].kind == 1) {
            color = 0x006FA8FF;
            xoff = x + 10;
        } else if (lines[i].kind == 2) {
            char num[4];
            int n = lines[i].link;
            color = 0x0059A8F0;
            num[0] = '['; num[1] = (char) ('1' + (n % 8)); num[2] = ']'; num[3] = 0;
            draw_text(x + 12, ly, num, 0x00457A8F);
            xoff = x + 40;
        }
        draw_text(xoff, ly, lines[i].text, color);
        if (lines[i].kind == 1) gfx_fill_rect(x + 10, ly + 14, w - 20, 1, 0x002B3F5C);
    }
    gfx_reset_clip();
    draw_text(x + 12, y + h - 20, "h home   r reload   j/k scroll   1-8 open link", 0x006B7C92);
}

static void follow_link(int n) {
    if (n >= 0 && n < nlinks) load_url(targets[n]);
}

int browser_key(int c) {
    if (c == 'h') { load_url("aos://home"); return 1; }
    if (c == 'r') { load_url(url); return 1; }
    if (c == 'j') { scroll++; return 1; }
    if (c == 'k') { if (scroll > 0) scroll--; return 1; }
    if (c == ' ') { scroll += 8; return 1; }
    if (c >= '1' && c <= '8') { follow_link(c - '1'); return 1; }
    return 0;
}

int browser_click(int x, int y) {
    int rel_y = y - br_y;
    int rel_x = x - br_x;
    if (rel_y < 28 || rel_y > 26 + br_h) return 0;
    if (rel_y >= 30 && rel_y <= 54) {
        if (rel_x >= 10 && rel_x <= 32) { load_url("aos://home"); return 1; }
        if (rel_x >= 32 && rel_x <= 56) { load_url(url); return 1; }
        return 0;
    }
    if (rel_y >= 62) {
        int line = scroll + (rel_y - 62) / 18;
        if (line >= 0 && line < nlines && lines[line].kind == 2) {
            follow_link(lines[line].link);
            return 1;
        }
    }
    (void) str_len;   /* 保持辅助函数被使用 */
    return 0;
}
