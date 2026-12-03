#include "wm.h"
#include "gfx.h"
#include "mouse.h"
#include "usb.h"
#include "keyboard.h"
#include "console.h"
#include "time.h"
#include "heap.h"
#include "kstring.h"
#include "bridge.h"
#include "term.h"
#include "shell.h"
#include "os_agent.h"
#include "speaker.h"
#include "fs.h"
#include "browser.h"
#include "net.h"
#include "settings.h"
#include "persist.h"
#include "pmm.h"
#include "tools.h"
#include "io.h"
#include "serial.h"

/* v0.32：桌面应用化。Terminal / Settings 是桌面上的两个应用图标：
   单击启动（或切回）应用，标题栏 x 关闭应用，任务栏按钮是第二入口。

   v0.32：观感 + 交互
   - 画面（CPU 绘制，guest 没有 GPU 驱动）：平滑渐变背景 + 网格 + 右上柔光、
     圆角应用图标（终端 / 齿轮都是画出来的）、圆角窗口 + 多层柔化阴影、渐变任务栏
   - 长按图标约 0.45 秒进入拖动，松手吸附到 16px 网格；短按仍然启动应用
   - 所有"半透明 / 圆角"都是整数 alpha 混合，不依赖 GPU / 浮点 */

#define N_WINS 5                 /* 0 = Terminal, 1 = Settings, 2 = Preview, 3 = Player, 4 = Browser */

struct win {
    int x, y, w, h;
    const char *title;
    unsigned int accent;
    int visible;
};

static struct win wins[N_WINS] = {
    {  24,  56, 760, 546, "Terminal", 0x001F6FEB, 0 },
    { 540, 150, 460, 280, "Settings", 0x002F8F5B, 0 },
    { 150,  90, 560, 430, "Preview",  0x00C96A4B, 0 },
    { 320, 160, 420, 250, "Player",   0x00785CD6, 0 },
    { 220, 100, 660, 500, "Browser",  0x002E6FB0, 0 },
};
static int focus = -1;
static int dragging = -1;
static int drag_dx, drag_dy;
static int mx = GFX_WIDTH / 2, my = GFX_HEIGHT / 2;
static int buttons;
static int prev_buttons;

/* ---- v0.32：桌面应用图标（位置可长按拖动） ---- */

#define ICON_SIZE 64
#define ICON_LABEL_GAP 6
#define ICON_W ICON_SIZE
#define ICON_H (ICON_SIZE + ICON_LABEL_GAP + 16)
#define N_ICONS 5

#define LONG_PRESS_MS 450
#define DRAG_STEP     16          /* 松手吸附网格 */

struct app_icon {
    const char *label;
    int win;
    unsigned int top;             /* 磁贴渐变上 */
    unsigned int bottom;          /* 磁贴渐变下 */
};

static const struct app_icon icons[N_ICONS] = {
    { "Terminal", 0, 0x004A86D0, 0x001E3A5E },
    { "Settings", 1, 0x0046C083, 0x001F6647 },
    { "Preview",  2, 0x00D9825F, 0x00862F1F },
    { "Player",   3, 0x008B6BDD, 0x004A2E8C },
    { "Browser",  4, 0x003B82F6, 0x001D4B8C },
};
static int icon_x[N_ICONS] = { 32, 136, 240, 344, 448 };
static int icon_y[N_ICONS] = { 620, 620, 620, 620, 620 };

static int icon_press = -1;       /* 按住的图标 */
static int icon_drag = -1;        /* 长按后进入拖动的图标 */
static int icon_hover = -1;       /* v0.32：鼠标悬停的图标（视觉反馈） */
static unsigned int press_ms;
static int press_mx, press_my, press_moved;
static int icon_off_x, icon_off_y;

#define TASKBAR_H 28
#define SHADOW    6

#define TB_BTN_X(i) (150 + (i) * 130)
#define TB_BTN_W    120

#define SETTINGS_TABS 4
#define SET_TAB_Y(w)    ((w)->y + 30)
#define SET_TAB_H       24
#define SET_TAB_W(w)    (((w)->w - 24) / SETTINGS_TABS)
#define SET_TAB_X(w, i) ((w)->x + 12 + (i) * SET_TAB_W(w))
#define SET_ROW_H       34
#define SET_CHIP_W      88
#define SET_CHIP_X(w)   ((w)->x + (w)->w - 12 - SET_CHIP_W)
#define SET_ROW_Y(w, i) ((w)->y + 64 + (i) * SET_ROW_H)
#define SET_RESET_Y(w)  ((w)->y + (w)->h - 46)

/* ---- 整数绘图工具 ---- */

static int isqrt(int v) {
    int r = 0, b = 1 << 15;
    if (v <= 0) return 0;
    while (b > 0) {
        int t = r + b;
        if (v >= t * t) r = t;
        b >>= 1;
    }
    return r;
}

static unsigned int mix(unsigned int a, unsigned int b, int t) {
    int ar = (int) ((a >> 16) & 0xFF), ag = (int) ((a >> 8) & 0xFF), ab = (int) (a & 0xFF);
    int br = (int) ((b >> 16) & 0xFF), bg = (int) ((b >> 8) & 0xFF), bb = (int) (b & 0xFF);
    int r = ar + ((br - ar) * t) / 255;
    int g = ag + ((bg - ag) * t) / 255;
    int bl = ab + ((bb - ab) * t) / 255;
    return ((unsigned int) r << 16) | ((unsigned int) g << 8) | (unsigned int) bl;
}

static void blend_px(int x, int y, unsigned int color, int alpha) {
    unsigned int dst;
    if (alpha <= 0) return;
    if (alpha > 255) alpha = 255;
    dst = gfx_get_draw_pixel(x, y);
    gfx_putpixel_safe(x, y, mix(dst, color, alpha));
}

static void blend_rect(int x, int y, int w, int h, unsigned int color, int alpha) {
    int i, j;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++)
            blend_px(x + i, y + j, color, alpha);
}

/* 圆角矩形（竖直渐变），用行内缩实现圆角：角落像素不画，露出背景 */
static void round_tile(int x, int y, int w, int h, int r, unsigned int top, unsigned int bottom) {
    int row;
    for (row = 0; row < h; row++) {
        int inset = 0;
        unsigned int c = mix(top, bottom, h > 1 ? row * 255 / (h - 1) : 0);
        if (row < r) {
            int k = r - 1 - row;
            inset = r - isqrt(r * r - k * k);
        } else if (row >= h - r) {
            int k = row - (h - r);
            inset = r - isqrt(r * r - k * k);
        }
        gfx_fill_rect(x + inset, y + row, w - 2 * inset, 1, c);
    }
}

/* 四角 8x8：先把底层像素存下来，画完窗口再把角落"挖"回圆角 */
#define CORNER 8
static void save_corners(int x, int y, int w, int h, unsigned int saved[4][CORNER * CORNER]) {
    int c, i, j;
    for (c = 0; c < 4; c++) {
        int ox = (c == 0 || c == 2) ? 0 : w - CORNER;
        int oy = (c < 2) ? 0 : h - CORNER;
        for (j = 0; j < CORNER; j++)
            for (i = 0; i < CORNER; i++)
                saved[c][j * CORNER + i] = gfx_get_draw_pixel(x + ox + i, y + oy + j);
    }
}

/* v0.32：圆角用 4x4 超采样算覆盖率，边缘是平滑过渡而不是台阶 */
static void restore_corners(int x, int y, int w, int h, int r,
                            unsigned int saved[4][CORNER * CORNER]) {
    int c, i, j, sx, sy;
    for (c = 0; c < 4; c++) {
        int ox = (c == 0 || c == 2) ? 0 : w - CORNER;
        int oy = (c < 2) ? 0 : h - CORNER;
        int cx = (c == 0 || c == 2) ? r - 1 : CORNER - r;
        int cy = (c < 2) ? r - 1 : CORNER - r;
        for (j = 0; j < CORNER; j++) {
            for (i = 0; i < CORNER; i++) {
                int inside = 0;
                unsigned int win, bg = saved[c][j * CORNER + i];
                for (sy = 0; sy < 4; sy++) {
                    for (sx = 0; sx < 4; sx++) {
                        int fx = i * 4 + sx, fy = j * 4 + sy;
                        int dx = fx - cx * 4 - 2, dy = fy - cy * 4 - 2;
                        if (dx * dx + dy * dy < (r * 4) * (r * 4)) inside++;
                    }
                }
                if (inside == 0) {
                    gfx_putpixel_safe(x + ox + i, y + oy + j, bg);
                } else if (inside < 16) {
                    int cov = inside * 255 / 16;
                    win = gfx_get_draw_pixel(x + ox + i, y + oy + j);
                    gfx_putpixel_safe(x + ox + i, y + oy + j, mix(bg, win, cov));
                }
            }
        }
    }
}

static void full_redraw(void);
static int pre_x[N_WINS], pre_y[N_WINS], pre_w[N_WINS], pre_h[N_WINS];
static int maxed[N_WINS];

static void toggle_maximize(int idx) {
    struct win *w = &wins[idx];
    if (!maxed[idx]) {
        pre_x[idx] = w->x; pre_y[idx] = w->y; pre_w[idx] = w->w; pre_h[idx] = w->h;
        w->x = 16; w->y = 16;
        w->w = GFX_WIDTH - 32;
        w->h = GFX_HEIGHT - TASKBAR_H - 32;
        maxed[idx] = 1;
    } else {
        w->x = pre_x[idx]; w->y = pre_y[idx]; w->w = pre_w[idx]; w->h = pre_h[idx];
        maxed[idx] = 0;
    }
    full_redraw();
}

static void minimize_win(int idx) {
    wins[idx].visible = 0;
    focus = -1;
    full_redraw();
}

static int round_win = 1;         /* 拖动精灵捕获时关掉，避免把旧画面混进角落 */

/* ---- 设置 → 实际颜色 ---- */

static int shadows_on(void) { return settings_get(SET_SHADOW) != 0; }

/* 强调色：标题栏 / 任务栏 / 页签共用 */
static unsigned int accent_color(void) {
    switch (settings_get(SET_ACCENT)) {
    case 1:  return 0x002F8F5B;
    case 2:  return 0x007C4DFF;
    case 3:  return 0x00E07B39;
    default: return 0x001F6FEB;
    }
}

static unsigned int term_fg_color(void) {
    switch (settings_get(SET_TERM_FG)) {
    case 1:  return 0x0033E066;
    case 2:  return 0x00F0A020;
    default: return 0x00D8DEE9;
    }
}

/* 每一行的背景色（主题色公式和 v0.24 完全一致，GUI 像素测试按它取样） */
static unsigned int bg_color(int y) {
    unsigned int b = (unsigned int) (y * 120 / GFX_HEIGHT);
    switch (settings_get(SET_BG)) {
    case 1:
        return ((b / 6) << 16) | (((b / 2) + 24) << 8) | (b + 64);
    case 2:
        return ((b + 96) << 16) | (((b / 2) + 24) << 8) | ((b / 4) + 24);
    default:
        return ((b / 2) << 16) | (((b / 2) + 8) << 8) | (b + 24);
    }
}

/* ---- 背景：渐变 + 细网格 + 右上柔光 ---- */

/* v0.32：壁纸缓存。壁纸 = 按行渐变 + 网格 + 右上柔光，每帧算一遍太亏，
   所以开机算一次存进 3MB 缓冲，之后 scene_rect 只做 blit；换主题/网格时重建。 */
static unsigned int *wall_cache;
static int           wall_ok;
static int           wall_failed;
static unsigned int  wall_tag;

static unsigned int wall_key(void) {
    return (unsigned int) settings_get(SET_BG) * 4 + (unsigned int) settings_get(SET_GRID);
}

static void wall_build(void) {
    int x, y;
    wall_tag = wall_key();
    if (!gfx_has_back()) { wall_failed = 1; wall_ok = 0; return; }
    if (!wall_cache) {
        wall_cache = (unsigned int *) kmalloc((unsigned int) GFX_WIDTH * GFX_HEIGHT * 4);
        if (!wall_cache) { wall_failed = 1; wall_ok = 0; return; }
    }
    for (y = 0; y < GFX_HEIGHT; y++) {
        unsigned int c = bg_color(y);
        unsigned int *row = wall_cache + y * GFX_WIDTH;
        for (x = 0; x < GFX_WIDTH; x++) row[x] = c;
    }
    if (settings_get(SET_GRID)) {
        for (y = 0; y < GFX_HEIGHT; y += 96)
            for (x = 0; x < GFX_WIDTH; x++)
                wall_cache[y * GFX_WIDTH + x] = mix(wall_cache[y * GFX_WIDTH + x], 0x00FFFFFF, 9);
        for (x = 0; x < GFX_WIDTH; x += 96)
            for (y = 0; y < GFX_HEIGHT; y++)
                wall_cache[y * GFX_WIDTH + x] = mix(wall_cache[y * GFX_WIDTH + x], 0x00FFFFFF, 7);
    }
    {   /* 右上角柔光：和原来的逐像素公式完全一致（alpha 按距离平方衰减） */
        const int cx = 820, cy = 120, R = 300, R2 = 300 * 300;
        for (y = cy - R; y < cy + R; y++) {
            if (y < 0 || y >= GFX_HEIGHT) continue;
            for (x = cx - R; x < cx + R; x++) {
                int dx, d2;
                if (x < 0 || x >= GFX_WIDTH) continue;
                dx = x - cx;
                d2 = dx * dx + (y - cy) * (y - cy);
                if (d2 < R2)
                    wall_cache[y * GFX_WIDTH + x] =
                        mix(wall_cache[y * GFX_WIDTH + x], 0x004F7FD0, (R2 - d2) * 46 / R2);
            }
        }
    }
    wall_ok = 1;
    serial_write_string("wm: wallpaper cache built (3 MB)\n");
}

static void draw_wallpaper(int x, int y, int w, int h) {
    int yy, xx;
    if (wall_ok && wall_tag == wall_key()) {
        gfx_back_blit(wall_cache, GFX_WIDTH, x, y, w, h);
        return;
    }
    for (yy = y; yy < y + h; yy++) {
        if (yy < 0 || yy >= GFX_HEIGHT) continue;
        gfx_fill_rect(x, yy, w, 1, bg_color(yy));
    }
    if (settings_get(SET_GRID)) {
        for (yy = ((y + 95) / 96) * 96; yy < y + h; yy += 96)
            blend_rect(x, yy, w, 1, 0x00FFFFFF, 9);
        for (xx = ((x + 95) / 96) * 96; xx < x + w; xx += 96)
            blend_rect(xx, y, 1, h, 0x00FFFFFF, 7);
    }

    {   /* 右上角的柔光：alpha 按距离平方衰减，不需要开方 */
        const int cx = 820, cy = 120, R = 300, R2 = 300 * 300;
        int x0 = cx - R, x1 = cx + R, y0 = cy - R, y1 = cy + R;
        int py, px;
        if (x0 < x) x0 = x;
        if (y0 < y) y0 = y;
        if (x1 > x + w) x1 = x + w;
        if (y1 > y + h) y1 = y + h;
        for (py = y0; py < y1; py++) {
            for (px = x0; px < x1; px++) {
                int dx = px - cx, dy = py - cy;
                int d2 = dx * dx + dy * dy;
                if (d2 < R2) blend_px(px, py, 0x004F7FD0, (R2 - d2) * 46 / R2);
            }
        }
    }
}

/* ---- 桌面小部件（控件）：时钟 + 系统状态 ---- */

static int cmos_read(int reg) {
    outb(0x70, (unsigned char) reg);
    return inb(0x71);
}

static int bcd_to_bin(int v) { return (v & 0x0F) + ((v >> 4) * 10); }

static void rtc_now(int *year, int *mon, int *day, int *hour, int *min, int *sec) {
    int i = 0;
    int r;
    while ((cmos_read(0x0A) & 0x80) && i < 200000) i++;
    r = cmos_read(0x0B);
    *sec = cmos_read(0x00);
    *min = cmos_read(0x02);
    *hour = cmos_read(0x04);
    *day = cmos_read(0x07);
    *mon = cmos_read(0x08);
    *year = cmos_read(0x09);
    if (!(r & 0x04)) {
        *sec = bcd_to_bin(*sec); *min = bcd_to_bin(*min); *hour = bcd_to_bin(*hour);
        *day = bcd_to_bin(*day); *mon = bcd_to_bin(*mon); *year = bcd_to_bin(*year);
    }
    if (!(r & 0x02)) {
        int pm = *hour & 0x80;
        *hour &= 0x7F;
        if (pm && *hour != 12) *hour += 12;
        if (!pm && *hour == 12) *hour = 0;
    }
    *year += 2000;
}

static void put2(char *p, int v) { p[0] = (char) ('0' + v / 10); p[1] = (char) ('0' + v % 10); }

static int append_num(char *p, unsigned int v) {
    char tmp[10];
    int n = 0, i;
    do { tmp[n++] = (char) ('0' + v % 10); v /= 10; } while (v);
    for (i = 0; i < n; i++) p[i] = tmp[n - 1 - i];
    return n;
}

static int copy_str(char *p, const char *s) {
    int n = 0;
    while (*s) p[n++] = *s++;
    return n;
}

static void widget_panel(int x, int y, int w, int h) {
    round_tile(x, y, w, h, 10, 0x002B3644, 0x00121A23);
    blend_rect(x + 12, y, w - 24, 1, 0x00FFFFFF, 70);
    gfx_fill_rect(x + 1, y + h - 1, w - 2, 1, 0x00080D12);
}

static int is_leap(int y) {
    return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
}

static int month_days(int y, int m) {
    static const int md[13] = { 0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (m == 2 && is_leap(y)) return 29;
    return (m >= 1 && m <= 12) ? md[m] : 30;
}

/* 时钟：RTC（UTC）+ 设置里的时区偏移；12h/24h 也按设置画 */
static void clock_now(int *Y, int *Mo, int *D, int *H, int *Mi, int *S) {
    static const int offs[7] = { 0, 60, 180, 330, 480, -300, -480 };
    int tz = settings_get(SET_CLOCK_TZ), total, shift = 0;
    if (tz < 0 || tz > 6) tz = 0;
    rtc_now(Y, Mo, D, H, Mi, S);
    total = *H * 60 + *Mi + offs[tz];
    while (total < 0) { total += 1440; shift--; }
    while (total >= 1440) { total -= 1440; shift++; }
    *H = total / 60;
    *Mi = total % 60;
    if (shift) {
        *D += shift;
        while (*D < 1) {
            (*Mo)--;
            if (*Mo < 1) { *Mo = 12; (*Y)--; }
            *D += month_days(*Y, *Mo);
        }
        while (*D > month_days(*Y, *Mo)) {
            *D -= month_days(*Y, *Mo);
            (*Mo)++;
            if (*Mo > 12) { *Mo = 1; (*Y)++; }
        }
    }
}

static void draw_clock_widget(void) {
    int x = GFX_WIDTH - 236, y = 24, w = 212, h = 88;
    int Y, Mo, D, H, Mi, S;
    char t[12], d[11], label[20];
    char *p;
    widget_panel(x, y, w, h);
    clock_now(&Y, &Mo, &D, &H, &Mi, &S);
    if (settings_get(SET_CLOCK_24H)) {
        put2(t, H); t[2] = ':'; put2(t + 3, Mi); t[5] = ':'; put2(t + 6, S); t[8] = 0;
    } else {
        int h12 = H % 12;
        if (h12 == 0) h12 = 12;
        put2(t, h12); t[2] = ':'; put2(t + 3, Mi); t[5] = ':'; put2(t + 6, S);
        t[8] = ' '; t[9] = H < 12 ? 'A' : 'P'; t[10] = 'M'; t[11] = 0;
    }
    d[0] = (char) ('0' + (Y / 1000) % 10); d[1] = (char) ('0' + (Y / 100) % 10);
    d[2] = (char) ('0' + (Y / 10) % 10);  d[3] = (char) ('0' + Y % 10);
    d[4] = '-'; put2(d + 5, Mo); d[7] = '-'; put2(d + 8, D); d[10] = 0;
    p = label; p += copy_str(p, "CLOCK  ");
    p += copy_str(p, settings_value_name(SET_CLOCK_TZ, settings_get(SET_CLOCK_TZ)));
    *p = 0;
    gfx_text_alpha(x + 14, y + 10, label, 0x00A7BCD2);
    gfx_text_alpha(x + 14, y + 34, t, 0x00F2F6FA);
    gfx_text_alpha(x + 14, y + 56, d, 0x00A7BCD2);
}

static void draw_stats_widget(void) {
    int x = 24, y = 24, w = 252, h = 108;
    struct heap_stats hs;
    char buf[40];
    char *p;
    heap_get_stats(&hs);
    widget_panel(x, y, w, h);
    gfx_text_alpha(x + 14, y + 10, "SYSTEM", 0x00A7BCD2);
    p = buf; p += copy_str(p, "free pages   "); p += append_num(p, pmm_free_pages()); *p = 0;
    gfx_text_alpha(x + 14, y + 32, buf, 0x00DDE5ED);
    p = buf; p += copy_str(p, "heap used    "); p += append_num(p, hs.used / 1024); p += copy_str(p, " KB"); *p = 0;
    gfx_text_alpha(x + 14, y + 50, buf, 0x00DDE5ED);
    p = buf; p += copy_str(p, "tools        "); p += append_num(p, (unsigned int) tools_count()); *p = 0;
    gfx_text_alpha(x + 14, y + 68, buf, 0x00DDE5ED);
    {
        unsigned int sec = time_ms() / 1000;
        p = buf; p += copy_str(p, "uptime       ");
        p += append_num(p, sec / 60); p += copy_str(p, "m ");
        p += append_num(p, sec % 60); p += copy_str(p, "s"); *p = 0;
    }
    gfx_text_alpha(x + 14, y + 86, buf, 0x00DDE5ED);
}

static void draw_widgets(void) {
    if (settings_get(SET_WIDGET_STATS)) draw_stats_widget();
    if (settings_get(SET_WIDGET_CLOCK)) draw_clock_widget();
}

/* ---- 应用图标 ---- */


/* v0.32：图标超采样抗锯齿。
   做法：把图标底图按 AA_S 倍画进 256x256 离屏缓冲（不含文字/标签），
   再降采样回 64x64：每个输出像素取 AA_S×AA_S 个子像素，
   圆角外的子像素算"没覆盖"，覆盖比例 = alpha，颜色取覆盖子像素的平均值。
   结果图标/齿轮边缘是平滑的灰度过渡，而不是硬像素台阶。 */
#define AA_S    4
#define AA_TEX  (ICON_SIZE * AA_S)

static unsigned int aa_buf[AA_TEX * AA_TEX];
static unsigned int icon_spr_c[N_ICONS][ICON_SIZE * ICON_SIZE];
static unsigned char icon_spr_a[N_ICONS][ICON_SIZE * ICON_SIZE];
static int icon_aa_ready;

static int tile_inset_aa(int row) {
    const int r = 14 * AA_S, size = AA_TEX;
    int k;
    if (row < r) k = r - 1 - row;
    else if (row >= size - r) k = row - (size - r);
    else return 0;
    return r - isqrt(r * r - k * k);
}

static void draw_icon_art_scaled(int i) {
    const struct app_icon *ic = &icons[i];
    const int S = AA_S;
    if (i == 0) {                          /* Terminal：小窗口 */
        round_tile(0, 0, AA_TEX, AA_TEX, 14 * S, ic->top, ic->bottom);
        blend_rect(14 * S, 0, (ICON_SIZE - 28) * S, S, 0x00FFFFFF, 90);
        gfx_fill_rect(8 * S, 12 * S, 48 * S, 5 * S, 0x00D8DEE9);
        gfx_fill_rect(8 * S, 17 * S, 48 * S, 32 * S, 0x000E1116);
        gfx_fill_rect(12 * S, 34 * S, 28 * S, 2 * S, 0x009AA7B5);
        gfx_fill_rect(12 * S, 39 * S, 20 * S, 2 * S, 0x006F7F90);
    } else if (i == 2) {                   /* Preview：白画框 + 山 + 太阳 */
        int px, py;
        round_tile(0, 0, AA_TEX, AA_TEX, 14 * S, ic->top, ic->bottom);
        blend_rect(14 * S, 0, (ICON_SIZE - 28) * S, S, 0x00FFFFFF, 90);
        gfx_fill_rect(8 * S, 10 * S, 48 * S, 8 * S, 0x00FFFFFF);
        gfx_fill_rect(8 * S, 18 * S, 48 * S, 34 * S, 0x00BFE3F5);
        for (px = 0; px < 48 * S; px += S) {
            int hh = (px < 24 * S ? px : 48 * S - px) * 18 / (24 * S);
            gfx_fill_rect(8 * S + px, (52 - hh) * S, S, hh * S, 0x002E5A6E);
        }
        for (py = -5; py <= 5; py++)
            for (px = -5; px <= 5; px++)
                if (px * px + py * py <= 25)
                    gfx_putpixel_safe((8 + 37) * S + px, (18 + 8) * S + py, 0x00FFE9A8);
    } else if (i == 3) {                   /* Player：播放三角 + 音符 */
        int k;
        round_tile(0, 0, AA_TEX, AA_TEX, 14 * S, ic->top, ic->bottom);
        blend_rect(14 * S, 0, (ICON_SIZE - 28) * S, S, 0x00FFFFFF, 90);
        for (k = 0; k < 30 * S; k++)
            gfx_fill_rect((18 + k / 2) * S, (22 + k) * S, (1 + (30 - k / S) / 10) * S, S, 0x00F2F6FA);
        gfx_fill_rect(42 * S, 18 * S, 4 * S, 18 * S, 0x00F2F6FA);
        gfx_fill_rect(36 * S, 18 * S, 6 * S, 3 * S, 0x00F2F6FA);
        for (k = -4; k <= 4; k++) gfx_fill_rect((42 + k) * S, (36 + (4 - (k < 0 ? -k : k)) / 2) * S, S, S, 0x00F2F6FA);
    } else if (i == 4) {                   /* Browser：地球 */
        int px, py, cxx = 32 * S, cyy = 32 * S, r = 22 * S, k;
        round_tile(0, 0, AA_TEX, AA_TEX, 14 * S, ic->top, ic->bottom);
        blend_rect(14 * S, 0, (ICON_SIZE - 28) * S, S, 0x00FFFFFF, 90);
        for (py = -r; py <= r; py++)
            for (px = -r; px <= r; px++)
                if (px * px + py * py <= r * r && px * px + py * py >= (r - 3 * S) * (r - 3 * S))
                    gfx_putpixel_safe(cxx + px, cyy + py, 0x00E8F2FF);
        for (k = -r; k <= r; k++) {
            int half = isqrt(r * r - k * k);
            if (k % (5 * S) == 0) {
                gfx_fill_rect(cxx - half, cyy + k, 2 * half, S, 0x00A9C6E8);
                gfx_fill_rect(cxx + k, cyy - half, S, 2 * half, 0x00A9C6E8);
            }
        }
    } else {                               /* Settings：齿轮 */
        int px, py, cxx = 32 * S, cyy = 32 * S, r22 = 22 * S, r7 = 7 * S;
        round_tile(0, 0, AA_TEX, AA_TEX, 14 * S, ic->top, ic->bottom);
        blend_rect(14 * S, 0, (ICON_SIZE - 28) * S, S, 0x00FFFFFF, 90);
        for (py = -r22; py <= r22; py++)
            for (px = -r22; px <= r22; px++) {
                int d2 = px * px + py * py;
                if (d2 <= r22 * r22 && d2 >= (12 * S) * (12 * S))
                    gfx_putpixel_safe(cxx + px, cyy + py, 0x00E8EEF4);
            }
        gfx_fill_rect(cxx - 4 * S, cyy - 24 * S, 8 * S, 8 * S, 0x00E8EEF4);
        gfx_fill_rect(cxx - 4 * S, cyy + 16 * S, 8 * S, 8 * S, 0x00E8EEF4);
        gfx_fill_rect(cxx - 24 * S, cyy - 4 * S, 8 * S, 8 * S, 0x00E8EEF4);
        gfx_fill_rect(cxx + 16 * S, cyy - 4 * S, 8 * S, 8 * S, 0x00E8EEF4);
        gfx_fill_rect(cxx - 18 * S, cyy - 18 * S, 8 * S, 8 * S, 0x00E8EEF4);
        gfx_fill_rect(cxx + 10 * S, cyy - 18 * S, 8 * S, 8 * S, 0x00E8EEF4);
        gfx_fill_rect(cxx - 18 * S, cyy + 10 * S, 8 * S, 8 * S, 0x00E8EEF4);
        gfx_fill_rect(cxx + 10 * S, cyy + 10 * S, 8 * S, 8 * S, 0x00E8EEF4);
        for (py = -r7; py <= r7; py++)
            for (px = -r7; px <= r7; px++)
                if (px * px + py * py <= r7 * r7)
                    gfx_putpixel_safe(cxx + px, cyy + py, mix(ic->top, ic->bottom, 200));
    }
}

static void build_icon_sprites(void) {
    int i, px, py, sx, sy;
    int total = AA_S * AA_S, cover;
    for (i = 0; i < N_ICONS; i++) {
        memset(aa_buf, 0, sizeof(aa_buf));
        gfx_offscreen_begin(aa_buf, AA_TEX, AA_TEX);
        draw_icon_art_scaled(i);
        gfx_offscreen_end();
        for (py = 0; py < ICON_SIZE; py++) {
            for (px = 0; px < ICON_SIZE; px++) {
                unsigned int sr = 0, sg = 0, sb = 0;
                cover = 0;
                for (sy = 0; sy < AA_S; sy++) {
                    int y64 = py * AA_S + sy;
                    int inset = tile_inset_aa(y64);
                    for (sx = 0; sx < AA_S; sx++) {
                        int x64 = px * AA_S + sx;
                        unsigned int c;
                        if (x64 < inset || x64 >= AA_TEX - inset) continue;
                        c = aa_buf[y64 * AA_TEX + x64];
                        sr += (c >> 16) & 0xFF; sg += (c >> 8) & 0xFF; sb += c & 0xFF;
                        cover++;
                    }
                }
                if (cover) {
                    icon_spr_c[i][py * ICON_SIZE + px] =
                        (((sr / (unsigned int) cover) << 16) | ((sg / (unsigned int) cover) << 8) | (sb / (unsigned int) cover));
                    icon_spr_a[i][py * ICON_SIZE + px] = (unsigned char) (cover * 255 / total);
                } else {
                    icon_spr_c[i][py * ICON_SIZE + px] = 0;
                    icon_spr_a[i][py * ICON_SIZE + px] = 0;
                }
            }
        }
    }
    icon_aa_ready = 1;
}

static void draw_icon_sprite(int i, int x, int y) {
    int px, py;
    const unsigned int *src = icon_spr_c[i];
    const unsigned char *alph = icon_spr_a[i];
    for (py = 0; py < ICON_SIZE; py++) {
        for (px = 0; px < ICON_SIZE; px++) {
            int a = alph[py * ICON_SIZE + px];
            unsigned int c = src[py * ICON_SIZE + px];
            if (!a) continue;
            if (a >= 255) gfx_putpixel_safe(x + px, y + py, c);
            else {
                unsigned int dst = gfx_get_draw_pixel(x + px, y + py);
                gfx_putpixel_safe(x + px, y + py, mix(dst, c, a));
            }
        }
    }
}

static void draw_icon(int i) {
    const struct app_icon *ic = &icons[i];
    int x = icon_x[i], y = icon_y[i];
    int len = 0;
    char label[32];
    while (ic->label[len] && len < 31) { label[len] = ic->label[len]; len++; }
    label[len] = 0;

    if (icon_aa_ready) {
        draw_icon_sprite(i, x, y);
        if (i == 0) gfx_text_alpha(x + 12, y + 20, ">_", 0x0055E07A);   /* 字体保持 1x 清晰 */
    } else {
        round_tile(x, y, ICON_SIZE, ICON_SIZE, 14, ic->top, ic->bottom);
        blend_rect(x + 14, y, ICON_SIZE - 28, 1, 0x00FFFFFF, 90);
        if (i == 0) {
            gfx_fill_rect(x + 8, y + 12, 48, 5, 0x00D8DEE9);
            gfx_fill_rect(x + 8, y + 17, 48, 32, 0x000E1116);
            gfx_text_alpha(x + 12, y + 20, ">_", 0x0055E07A);
            gfx_fill_rect(x + 12, y + 34, 28, 2, 0x009AA7B5);
            gfx_fill_rect(x + 12, y + 39, 20, 2, 0x006F7F90);
        } else if (i == 2) {
            int px, py;
            gfx_fill_rect(x + 8, y + 10, 48, 8, 0x00FFFFFF);
            gfx_fill_rect(x + 8, y + 18, 48, 34, 0x00BFE3F5);
            for (px = 0; px < 48; px++) {
                int hh = (px < 24 ? px : 48 - px) * 18 / 24;
                gfx_fill_rect(x + 8 + px, y + 52 - hh, 1, hh, 0x002E5A6E);
            }
            for (py = -5; py <= 5; py++)
                for (px = -5; px <= 5; px++)
                    if (px * px + py * py <= 25) gfx_putpixel_safe(x + 45 + px, y + 26 + py, 0x00FFE9A8);
        } else if (i == 3) {
            int k;
            for (k = 0; k < 30; k++)
                gfx_fill_rect(x + 18 + k / 2, y + 22 + k, 1 + (30 - k) / 10, 1, 0x00F2F6FA);
            gfx_fill_rect(x + 42, y + 18, 4, 18, 0x00F2F6FA);
            gfx_fill_rect(x + 36, y + 18, 6, 3, 0x00F2F6FA);
            for (k = -4; k <= 4; k++) gfx_fill_rect(x + 42 + k, y + 36 + (4 - (k < 0 ? -k : k)) / 2, 1, 1, 0x00F2F6FA);
        } else {
            int px, py, cxx = x + 32, cyy = y + 32;
            for (py = -22; py <= 22; py++)
                for (px = -22; px <= 22; px++) {
                    int d2 = px * px + py * py;
                    if (d2 <= 400 && d2 >= 144) gfx_putpixel_safe(cxx + px, cyy + py, 0x00E8EEF4);
                }
            gfx_fill_rect(cxx - 4, cyy - 24, 8, 8, 0x00E8EEF4);
            gfx_fill_rect(cxx - 4, cyy + 16, 8, 8, 0x00E8EEF4);
            gfx_fill_rect(cxx - 24, cyy - 4, 8, 8, 0x00E8EEF4);
            gfx_fill_rect(cxx + 16, cyy - 4, 8, 8, 0x00E8EEF4);
            gfx_fill_rect(cxx - 18, cyy - 18, 8, 8, 0x00E8EEF4);
            gfx_fill_rect(cxx + 10, cyy - 18, 8, 8, 0x00E8EEF4);
            gfx_fill_rect(cxx - 18, cyy + 10, 8, 8, 0x00E8EEF4);
            gfx_fill_rect(cxx + 10, cyy + 10, 8, 8, 0x00E8EEF4);
            for (py = -7; py <= 7; py++)
                for (px = -7; px <= 7; px++)
                    if (px * px + py * py <= 49) gfx_putpixel_safe(cxx + px, cyy + py, mix(ic->top, ic->bottom, 200));
        }
    }

    if (icon_hover == i && icon_drag != i) {   /* v0.32：悬停：强调色柔光边框 */
        unsigned int ac = accent_color();
        blend_rect(x - 4, y - 4, ICON_SIZE + 8, 2, ac, 80);
        blend_rect(x - 4, y + ICON_SIZE + 2, ICON_SIZE + 8, 2, ac, 80);
        blend_rect(x - 4, y - 4, 2, ICON_SIZE + 8, ac, 80);
        blend_rect(x + ICON_SIZE + 2, y - 4, 2, ICON_SIZE + 8, ac, 80);
    }
    if (icon_drag == i) {                  /* 拖动中：亮一圈 */
        gfx_fill_rect(x - 2, y - 2, ICON_SIZE + 4, 2, 0x00FFFFFF);
        gfx_fill_rect(x - 2, y + ICON_SIZE, ICON_SIZE + 4, 2, 0x00FFFFFF);
        gfx_fill_rect(x - 2, y - 2, 2, ICON_SIZE + 4, 0x00FFFFFF);
        gfx_fill_rect(x + ICON_SIZE, y - 2, 2, ICON_SIZE + 4, 0x00FFFFFF);
    }

    /* 标签：先画深色偏移做阴影，再画白字 */
    gfx_text_alpha(x + (ICON_SIZE - 8 * len) / 2 + 1, y + ICON_SIZE + ICON_LABEL_GAP + 1, label, 0x00101318);
    gfx_text_alpha(x + (ICON_SIZE - 8 * len) / 2, y + ICON_SIZE + ICON_LABEL_GAP, label, 0x00F0F3F7);
}

static void draw_icons(void) {
    int i;
    for (i = 0; i < N_ICONS; i++) draw_icon(i);
}

/* ---- 任务栏：渐变 + 圆角按钮 ---- */

static void draw_taskbar(void) {
    int i;
    int y0 = GFX_HEIGHT - TASKBAR_H;
    gfx_fill_rect(0, y0, GFX_WIDTH, TASKBAR_H, 0x001B2430);
    {
        int r;
        for (r = 0; r < TASKBAR_H; r++)
            gfx_fill_rect(0, y0 + r, GFX_WIDTH, 1, mix(0x00223141, 0x000F151C, r * 255 / TASKBAR_H));
    }
    blend_rect(0, y0, GFX_WIDTH, 1, 0x00FFFFFF, 34);
    gfx_text_alpha(10, y0 + 6, "zeroAOS v0.32", 0x00E6E9EE);

    for (i = 0; i < N_WINS; i++) {
        int bx = TB_BTN_X(i);
        unsigned int top, bottom;
        if (wins[i].visible) {
            top = (i == focus) ? accent_color() : mix(accent_color(), 0x00181F28, 150);
            bottom = mix(top, 0x00101820, 90);
        } else {
            top = 0x00263040;
            bottom = 0x0018202A;
        }
        round_tile(bx, y0 + 4, TB_BTN_W, TASKBAR_H - 8, 7, top, bottom);
        gfx_text_alpha(bx + 10, y0 + 6, wins[i].title, wins[i].visible ? 0x00F2F5F9 : 0x0093A0AE);
        if (i == focus) gfx_fill_rect(bx + 12, y0 + TASKBAR_H - 6, TB_BTN_W - 24, 2, 0x00FFFFFF);
    }

    round_tile(GFX_WIDTH - 70, y0 + 4, 62, TASKBAR_H - 8, 7, 0x00C05050, 0x00802A2A);
    gfx_text_alpha(GFX_WIDTH - 60, y0 + 6, "Exit", 0x00FFFFFF);

    {   /* v0.32：任务栏时钟（RTC，UTC） */
        int Y, Mo, D, H, Mi, S;
        char tb[8];
        rtc_now(&Y, &Mo, &D, &H, &Mi, &S);
        tb[0] = (char) ('0' + (H / 10) % 10); tb[1] = (char) ('0' + H % 10);
        tb[2] = ':';
        tb[3] = (char) ('0' + (Mi / 10) % 10); tb[4] = (char) ('0' + Mi % 10);
        tb[5] = 0;
        gfx_text_alpha(GFX_WIDTH - 150, y0 + 6, tb, 0x00F2F5F9);
    }
    {
        unsigned int sec = time_ms() / 1000;
        char buf[16];
        int n = 0;
        unsigned int mm = sec / 60, ss = sec % 60;
        buf[n++] = 'u'; buf[n++] = 'p'; buf[n++] = ' ';
        if (mm >= 10) buf[n++] = (char) ('0' + (mm / 10) % 10);
        buf[n++] = (char) ('0' + mm % 10);
        buf[n++] = ':';
        buf[n++] = (char) ('0' + (ss / 10) % 6);
        buf[n++] = (char) ('0' + ss % 10);
        buf[n] = 0;
        gfx_text_alpha(GFX_WIDTH - 240, y0 + 6, buf, 0x009FB9CE);
    }
}

static void full_redraw(void);

#define TERM_X(w) ((w)->x + 4)
#define TERM_Y(w) ((w)->y + 30)

static void term_draw_row(struct win *w, int r) {
    int c, x0 = TERM_X(w), y0 = TERM_Y(w) + r * 16;
    unsigned int fg = term_fg_color();
    gfx_fill_rect(x0, y0, w->w - 8, 16, 0x000E1116);
    for (c = 0; c < TERM_COLS; c++) {
        char ch = term_cell(r, c);
        char buf[2];
        if (!ch || ch == ' ') continue;
        buf[0] = ch; buf[1] = 0;
        gfx_text_alpha(x0 + c * 8, y0, buf, fg);
    }
}

static void term_draw_cursor(struct win *w) {
    int r = term_cursor_row(), c = term_cursor_col();
    if (r < 0 || r >= TERM_ROWS) return;
    gfx_fill_rect(TERM_X(w) + c * 8, TERM_Y(w) + r * 16 + 15, 8, 1, term_fg_color());
}

static void term_draw_all(struct win *w) {
    int r;
    for (r = 0; r < TERM_ROWS; r++) {
        term_draw_row(w, r);
        term_row_clean(r);
    }
    term_draw_cursor(w);
}

struct set_row {
    enum settings_key key;
    const char *label;
};

static const struct set_row rows_theme[] = {
    { SET_BG, "Background" }, { SET_ACCENT, "Accent color" }, { SET_TERM_FG, "Terminal text" },
    { SET_SHADOW, "Window shadows" }, { SET_GRID, "Background grid" },
};
static const struct set_row rows_dev[] = {
    { SET_IDLE_EXIT, "Idle exit (60 s)" }, { SET_TELSTREAM, "Telemetry stream" },
};
static const struct set_row rows_api[] = {
    { SET_API, "Kernel UDP API" },
};
static const struct set_row rows_widgets[] = {
    { SET_WIDGET_CLOCK, "Clock widget" }, { SET_CLOCK_24H, "24-hour clock" },
    { SET_CLOCK_TZ, "Time zone" }, { SET_WIDGET_STATS, "Stats widget" },
};

static int settings_page;
static int settings_sel;   /* v0.32：键盘导航选中的行 */

static const char *tab_name(int i) {
    static const char *names[SETTINGS_TABS] = { "Theme", "Developer", "API", "Widgets" };
    return (i >= 0 && i < SETTINGS_TABS) ? names[i] : "?";
}

static const struct set_row *page_rows(int page, int *n) {
    switch (page) {
    case 0: *n = 5; return rows_theme;
    case 1: *n = 2; return rows_dev;
    case 2: *n = 1; return rows_api;
    case 3: *n = 4; return rows_widgets;
    default: *n = 0; return rows_theme;
    }
}

static int tab_len(int i) {
    const char *p = tab_name(i);
    int n = 0;
    while (p[n]) n++;
    return n;
}

static int copy_str(char *p, const char *s);
static int append_num(char *p, unsigned int v);

static void draw_settings_body(struct win *w) {
    int page = settings_page, n = 0, i;
    const struct set_row *rows = page_rows(page, &n);
    int x = w->x, y = w->y;

    gfx_fill_rect(x, y + 26, w->w, w->h - 26, 0x00ECEEF2);
    gfx_text_alpha(x + 12, y + 30, "saved to boot disk (LBA 1000)", 0x00666F7A);

    for (i = 0; i < SETTINGS_TABS; i++) {
        int tx = SET_TAB_X(w, i);
        int active = (i == page);
        if (active) {
            round_tile(tx, SET_TAB_Y(w), SET_TAB_W(w), SET_TAB_H, 6, accent_color(),
                       mix(accent_color(), 0x00101820, 120));
        } else {
            round_tile(tx, SET_TAB_Y(w), SET_TAB_W(w), SET_TAB_H, 6, 0x00D8DDE4, 0x00BFC7D1);
        }
        gfx_text_alpha(tx + (SET_TAB_W(w) - 8 * tab_len(i)) / 2, SET_TAB_Y(w) + 4,
                       tab_name(i), active ? 0x00FFFFFF : 0x00303844);
    }

    for (i = 0; i < n; i++) {
        enum settings_key k = rows[i].key;
        int ry = SET_ROW_Y(w, i);
        if (i & 1) gfx_fill_rect(x + 6, ry, w->w - 12, SET_ROW_H - 4, 0x00E3E6EB);
        gfx_text_alpha(x + 12, ry + 10, rows[i].label, 0x00101418);
        round_tile(SET_CHIP_X(w), ry + 5, SET_CHIP_W, 24, 6,
                   mix(accent_color(), 0x00FFFFFF, 40), mix(accent_color(), 0x00101820, 60));
        gfx_text_alpha(SET_CHIP_X(w) + 8, ry + 8,
                       settings_value_name(k, settings_get(k)), 0x00FFFFFF);
        if (focus == 1 && i == settings_sel) {          /* v0.32：键盘选中的行 */
            gfx_fill_rect(x + 6, ry, 3, SET_ROW_H - 4, accent_color());
        }
    }

    {   /* 每页的补充信息 */
        char buf[48];
        char *p;
        int ly = SET_ROW_Y(w, n + 1);
        if (page == 1) {
            p = buf; p += copy_str(p, "developer mode   "); p += append_num(p, (unsigned int) tools_devmode()); *p = 0;
            gfx_text_alpha(x + 12, ly, buf, 0x00586270);
            p = buf; p += copy_str(p, "registered tools "); p += append_num(p, (unsigned int) tools_count()); *p = 0;
            gfx_text_alpha(x + 12, ly + 18, buf, 0x00586270);
        } else if (page == 2) {
            gfx_text_alpha(x + 12, ly, "UDP  10.0.2.15:7000  (status / tools / call)", 0x00586270);
            gfx_text_alpha(x + 12, ly + 18, "HTTP agent/server.py --port 8765", 0x00586270);
            gfx_text_alpha(x + 12, ly + 36, "MCP  python3 -m agent.mcp_stdio", 0x00586270);
        } else if (page == 3) {
            gfx_text_alpha(x + 12, ly, "widgets are drawn on the wallpaper, behind windows", 0x00586270);
        }
    }

    round_tile(x + 12, SET_RESET_Y(w), 124, 24, 6, 0x00D95858, 0x00A03030);
    gfx_text_alpha(x + 20, SET_RESET_Y(w) + 4, "reset defaults", 0x00FFFFFF);
    gfx_text_alpha(x + 148, SET_RESET_Y(w) + 4, "click a value / tab", 0x00666F7A);
}


/* ---- v0.32：基础应用 —— 预览（图片查看器）/ 零度播放器（PC 扬声器旋律） ---- */

#define PREVIEW_PICS 3
static int preview_pic;

/* v0.32：从文件系统读 demo.img（u16 w, u16 h, RGB 字节）和 song.txt（freq dur 行） */
static unsigned char preview_file[16384];
static int preview_file_ok, preview_file_w, preview_file_h;
static unsigned short pl_file_freq[32];
static unsigned short pl_file_dur[32];
static int pl_file_len, player_file_ok;

static void load_app_files(void) {
    unsigned int len = 0;
    if (!fs_ready()) return;
    if (fs_read_file("demo.img", (char *) preview_file, sizeof(preview_file), &len) == 0 && len > 4) {
        preview_file_w = preview_file[0] | (preview_file[1] << 8);
        preview_file_h = preview_file[2] | (preview_file[3] << 8);
        if (preview_file_w > 0 && preview_file_h > 0 &&
            len >= 4u + (unsigned int) preview_file_w * preview_file_h * 3)
            preview_file_ok = 1;
    }
    if (fs_read_file("song.txt", (char *) preview_file, sizeof(preview_file), &len) == 0 && len > 0) {
        unsigned int i = 0;
        pl_file_len = 0;
        while (i < len && pl_file_len < 32) {
            unsigned int f = 0, d = 0;
            while (i < len && (preview_file[i] == '\n' || preview_file[i] == '\r' || preview_file[i] == ' ')) i++;
            while (i < len && preview_file[i] >= '0' && preview_file[i] <= '9') { f = f * 10 + (preview_file[i] - '0'); i++; }
            while (i < len && preview_file[i] == ' ') i++;
            while (i < len && preview_file[i] >= '0' && preview_file[i] <= '9') { d = d * 10 + (preview_file[i] - '0'); i++; }
            if (f || d) { pl_file_freq[pl_file_len] = (unsigned short) f; pl_file_dur[pl_file_len] = d ? (unsigned short) d : 300; pl_file_len++; }
            while (i < len && preview_file[i] != '\n') i++;
        }
        if (pl_file_len > 0) player_file_ok = 1;
    }
}

static void draw_preview_pic(int ix, int iy, int iw, int ih) {
    int px, py;
    if (preview_pic == 0) {                       /* 日落 */
        for (py = 0; py < ih; py++) {
            unsigned int c = mix(0x00F2A03A, 0x002A1E4A, py * 255 / (ih - 1));
            gfx_fill_rect(ix, iy + py, iw, 1, c);
        }
        for (py = -60; py <= 60; py++)
            for (px = -60; px <= 60; px++)
                if (px * px + py * py <= 3600)
                    gfx_putpixel_safe(ix + iw / 2 + px, iy + ih / 2 + py - 20, 0x00FFE9A8);
        gfx_fill_rect(ix, iy + ih * 3 / 4, iw, ih / 4, 0x00121A2A);
    } else if (preview_pic == 1) {                /* 山 */
        for (py = 0; py < ih; py++) {
            unsigned int c = mix(0x00223A66, 0x000D1626, py * 255 / (ih - 1));
            gfx_fill_rect(ix, iy + py, iw, 1, c);
        }
        for (px = 0; px < iw; px += 4) {          /* 两座三角山 */
            int h1 = (iw / 2 - (px < iw / 2 ? px : iw / 2 - (px - iw / 2))) * 3 / 2;
            int h2 = (iw / 2 - (px - iw / 4 < 0 ? 0 : px - iw / 4)) * 2 / 3;
            gfx_fill_rect(ix + px, iy + ih - h1, 4, h1, 0x00202E44);
            gfx_fill_rect(ix + px, iy + ih - h2, 4, h2, 0x00172438);
        }
        for (py = -18; py <= 18; py++)
            for (px = -18; px <= 18; px++)
                if (px * px + py * py <= 324)
                    gfx_putpixel_safe(ix + iw - 80 + px, iy + 60 + py, 0x00E8EEF8);
    } else {                                      /* 抽象色块 */
        gfx_fill_rect(ix, iy, iw, ih, 0x00101826);
        for (py = 0; py < ih; py += 24)
            for (px = 0; px < iw; px += 24) {
                int t = (px / 24 + py / 24) % 4;
                unsigned int c = t == 0 ? 0x003A7BD5 : t == 1 ? 0x0067C3A0 : t == 2 ? 0x00D58A3A : 0x008A5BD5;
                gfx_fill_rect(ix + px + 2, iy + py + 2, 20, 20, c);
            }
    }
}

static void draw_preview_file(int ix, int iy, int iw, int ih) {
    int x, y;
    for (y = 0; y < ih; y++) {
        int sy = (int) ((unsigned int) y * (unsigned int) preview_file_h / (unsigned int) ih);
        if (sy >= preview_file_h) sy = preview_file_h - 1;
        for (x = 0; x < iw; x++) {
            int sx = (int) ((unsigned int) x * (unsigned int) preview_file_w / (unsigned int) iw);
            const unsigned char *sp;
            if (sx >= preview_file_w) sx = preview_file_w - 1;
            sp = &preview_file[4 + (sy * preview_file_w + sx) * 3];
            gfx_putpixel_safe(ix + x, iy + y, ((unsigned int) sp[0] << 16) | ((unsigned int) sp[1] << 8) | sp[2]);
        }
    }
}

static void draw_preview_body(struct win *w) {
    int x = w->x, y = w->y;
    int ix = x + 12, iy = y + 38;
    int iw = w->w - 24, ih = w->h - 26 - 88;
    static const char *names[PREVIEW_PICS] = { "Sunset", "Mountains", "Abstract" };
    char cap[16];
    int n = 0;

    gfx_fill_rect(x, y + 26, w->w, w->h - 26, 0x0012161C);
    gfx_fill_rect(ix - 2, iy - 2, iw + 4, ih + 4, 0x00E8EDF3);   /* 白画框 */
    gfx_fill_rect(ix, iy, iw, ih, 0x000A0E14);
    gfx_set_clip(ix, iy, iw, ih);
    if (preview_pic == 0 && preview_file_ok) draw_preview_file(ix, iy, iw, ih);
    else draw_preview_pic(ix, iy, iw, ih);
    gfx_reset_clip();

    /* 底部：<  1/3  标题  > */
    if (preview_pic > 0) round_tile(x + 12, y + w->h - 40, 30, 26, 6, 0x00303C4E, 0x00202A38);
    else                 round_tile(x + 12, y + w->h - 40, 30, 26, 6, 0x0018202A, 0x00101826);
    gfx_text_alpha(x + 19, y + w->h - 34, "<", preview_pic > 0 ? 0x00E6EEF8 : 0x00505E70);

    if (preview_pic < PREVIEW_PICS - 1) round_tile(x + w->w - 42, y + w->h - 40, 30, 26, 6, 0x00303C4E, 0x00202A38);
    else                                 round_tile(x + w->w - 42, y + w->h - 40, 30, 26, 6, 0x0018202A, 0x00101826);
    gfx_text_alpha(x + w->w - 35, y + w->h - 34, ">", preview_pic < PREVIEW_PICS - 1 ? 0x00E6EEF8 : 0x00505E70);

    cap[n++] = (char) ('1' + preview_pic); cap[n++] = '/'; cap[n++] = '3'; cap[n++] = ' '; cap[n] = 0;
    gfx_text_alpha(x + w->w / 2 - 28, y + w->h - 34, cap, 0x00AEBBCB);
    gfx_text_alpha(x + w->w / 2 + 12, y + w->h - 34,
                   (preview_pic == 0 && preview_file_ok) ? "demo.img" : names[preview_pic], 0x00E6EEF8);
}

/* 旋律：频率表，0 = 休止；每音符 350 ms */
static const unsigned short mel0[] = {
    659, 659, 698, 784, 784, 698, 659, 587, 523, 523, 587, 659, 659, 587, 587, 0,
    659, 659, 698, 784, 784, 698, 659, 587, 523, 523, 587, 659, 587, 523, 523, 0
};
static const unsigned short mel1[] = {
    523, 523, 784, 784, 880, 880, 784, 0, 698, 698, 659, 659, 587, 587, 523, 0,
    784, 784, 698, 698, 659, 659, 587, 0, 784, 784, 698, 698, 659, 659, 587, 0
};
static const unsigned short mel2[] = {
    523, 659, 784, 1047, 784, 659, 523, 659, 784, 659, 523, 392, 523, 659, 784, 0,
    1047, 880, 698, 523, 698, 880, 1047, 0, 784, 659, 523, 659, 784, 1047, 1319, 0
};
#define MEL_LEN 32
static const unsigned short *melodies[3] = { mel0, mel1, mel2 };
static const char *track_names[3] = { "Ode to Joy", "Twinkle Star", "zeroAOS Theme" };
static int pl_track, pl_playing, pl_note;
static unsigned int pl_next_ms;

static void player_load(int track) {
    pl_track = (track + 3) % 3;
    pl_note = 0;
    pl_playing = 1;
    pl_next_ms = time_ms();
    speaker_init();
    serial_write_string("wm: player playing track=");
    { char t[2]; t[0] = (char) ('1' + pl_track); t[1] = 0; serial_write_string(t); }
    serial_write_string("\n");
}

static void player_tick(void) {
    int f, use_file = (pl_track == 0 && player_file_ok);
    unsigned int dur = 350;
    int total = use_file ? pl_file_len : MEL_LEN;
    if (!pl_playing) return;
    if (time_ms() < pl_next_ms) return;
    if (pl_note >= total) {
        pl_playing = 0;
        pl_note = 0;
        speaker_off();
        return;
    }
    if (use_file) { f = (int) pl_file_freq[pl_note]; dur = pl_file_dur[pl_note]; }
    else f = (int) melodies[pl_track][pl_note];
    if (f) speaker_tone((unsigned int) f);
    else speaker_off();
    pl_note++;
    pl_next_ms += dur;
}

static void draw_player_body(struct win *w) {
    int x = w->x, y = w->y, i;
    char prog[8];
    int n = 0;

    gfx_fill_rect(x, y + 26, w->w, w->h - 26, 0x000F1420);
    gfx_text_alpha(x + 12, y + 34, "TRACKS", 0x00798BA3);
    for (i = 0; i < 3; i++) {
        int ry = y + 50 + i * 30;
        if (i == pl_track) { gfx_fill_rect(x + 8, ry - 2, w->w - 16, 26, 0x001B2940); gfx_fill_rect(x + 8, ry - 2, 3, 26, accent_color()); }
        gfx_text_alpha(x + 20, ry + 4, (i == 0 && player_file_ok) ? "song.txt" : track_names[i],
                       i == pl_track ? 0x00E8EEF8 : 0x00A5B4C6);
        gfx_text_alpha(x + w->w - 58, ry + 4, "0:11", 0x00677A90);
    }

    /* 播放按钮 + 进度 */
    round_tile(x + 12, y + 152, 40, 40, 20, 0x006BA8E8, 0x002E6FB0);
    if (pl_playing) {                                  /* 暂停：两条竖线 */
        gfx_fill_rect(x + 25, y + 163, 5, 18, 0x00FFFFFF);
        gfx_fill_rect(x + 36, y + 163, 5, 18, 0x00FFFFFF);
    } else {                                           /* 播放：三角 */
        int k;
        for (k = 0; k < 18; k++) gfx_fill_rect(x + 27 + k / 2, y + 163 + k, 2 + (17 - k) / 9, 1, 0x00FFFFFF);
    }
    gfx_fill_rect(x + 64, y + 170, w->w - 80, 6, 0x001E2A3A);
    gfx_fill_rect(x + 64, y + 170, (w->w - 80) * (pl_playing ? pl_note : 0) /
                  ((pl_track == 0 && player_file_ok) ? pl_file_len : MEL_LEN), 6, accent_color());
    prog[n++] = (char) ('0' + pl_note / 10 % 10); prog[n++] = (char) ('0' + pl_note % 10);
    prog[n++] = '/'; prog[n++] = '3'; prog[n++] = '2'; prog[n] = 0;
    gfx_text_alpha(x + 64, y + 182, prog, 0x00798BA3);
    if (pl_playing) gfx_text_alpha(x + 120, y + 182, "playing (PC speaker)", 0x0067C3A0);
    else            gfx_text_alpha(x + 120, y + 182, "paused", 0x00798BA3);
}

static void preview_click(int x, int y) {
    struct win *w = &wins[2];
    if (y < w->y + 26) return;
    if (y >= w->y + w->h - 46 && y < w->y + w->h - 8) {
        if (x < w->x + 52) { if (preview_pic > 0) preview_pic--; }
        else if (x > w->x + w->w - 60) { if (preview_pic < PREVIEW_PICS - 1) preview_pic++; }
        full_redraw();
    }
}

static void player_click(int x, int y) {
    struct win *w = &wins[3];
    int rel_y = y - w->y;
    if (rel_y < 26) return;
    if (x >= w->x + 12 && x < w->x + 52 && rel_y >= 152 && rel_y < 192) {
        if (pl_playing) { pl_playing = 0; speaker_off(); serial_write_string("wm: player stopped\n"); }
        else { player_load(pl_track); }
        full_redraw();
        return;
    }
    if (rel_y >= 50 && rel_y < 50 + 3 * 30) {
        int t = (rel_y - 50) / 30;
        player_load(t);
        full_redraw();
    }
}

static void app_key(int idx, int c) {
    if (idx == 2) {
        if (c == KEY_LEFT) { if (preview_pic > 0) preview_pic--; }
        else if (c == KEY_RIGHT) { if (preview_pic < PREVIEW_PICS - 1) preview_pic++; }
        else return;
        full_redraw();
    } else if (idx == 3) {
        if (c == ' ') { if (pl_playing) { pl_playing = 0; speaker_off(); serial_write_string("wm: player stopped\n"); } else player_load(pl_track); }
        else if (c == KEY_UP) { player_load(pl_track - 1); }
        else if (c == KEY_DOWN) { player_load(pl_track + 1); }
        else return;
        full_redraw();
    } else if (idx == 4) {
        if (browser_key(c)) full_redraw();
    }
}

static void draw_preview_body(struct win *w);
static void draw_player_body(struct win *w);

/* 窗口：先画柔化阴影，再画主体，最后把四角"挖"回圆角 */
static void draw_window(int idx) {
    struct win *w = &wins[idx];
    int x = w->x, y = w->y;
    int i;
    unsigned int saved[4][CORNER * CORNER];
    int rounded = round_win;

    if (rounded) save_corners(x, y, w->w, w->h, saved);

    if (shadows_on()) {
        for (i = 1; i <= 8; i++) {          /* v0.32：12 层 -> 8 层，阴影更收敛也更省 */
            int a = 5 + i * 2;
            blend_rect(x - i, y - i + 8, w->w + 2 * i, 2, 0x0010151C, a);
            blend_rect(x - i, y + w->h + i - 10, w->w + 2 * i, 2, 0x0010151C, a);
            blend_rect(x - i, y - i + 8, 2, w->h + 2 * i - 4, 0x0010151C, a);
            blend_rect(x + w->w + i - 2, y - i + 8, 2, w->h + 2 * i - 4, 0x0010151C, a);
        }
    }

    /* 边框 */
    gfx_fill_rect(x - 1, y - 1, w->w + 2, w->h + 2, idx == focus ? 0x00E2E8F0 : 0x00505C68);
    /* 标题栏：双色渐变 + 顶部高光 */
    for (i = 0; i < 26; i++) {
        unsigned int a = accent_color(), b = mix(a, 0x00101820, 150);
        gfx_fill_rect(x, y + i, w->w, 1, mix(a, b, i * 255 / 25));
    }
    blend_rect(x, y, w->w, 1, 0x00FFFFFF, 70);
    gfx_fill_rect(x, y + 25, w->w, 1, 0x00101820);
    /* v0.32：macOS 风格交通灯（红=关闭 黄=最小化 绿=最大化/还原） */
    round_tile(x + 10, y + 8, 13, 13, 7, 0x00FF6B62, 0x00D9382F);   /* 红 */
    round_tile(x + 28, y + 8, 13, 13, 7, 0x00FFC24A, 0x00D99B1E);   /* 黄 */
    round_tile(x + 46, y + 8, 13, 13, 7, 0x006BE36E, 0x002FAF4C);   /* 绿 */
    {   /* 标题居中 */
        int tl = 0;
        while (w->title[tl]) tl++;
        gfx_text_alpha(x + (w->w - 8 * tl) / 2, y + 5, w->title, 0x00E6E9EE);
    }

    if (idx == 0) {
        gfx_fill_rect(x, y + 26, w->w, w->h - 26, 0x000E1116);
        term_draw_all(w);
    } else if (idx == 1) {
        draw_settings_body(w);
    } else if (idx == 2) {
        draw_preview_body(w);
    } else if (idx == 3) {
        draw_player_body(w);
    } else {
        browser_draw(x, y, w->w, w->h);
    }

    if (rounded) restore_corners(x, y, w->w, w->h, 8, saved);
}

static void draw_all_windows(int exclude) {
    int i;
    for (i = 0; i < N_WINS; i++) {
        if (i == exclude || i == focus) continue;
        if (wins[i].visible) draw_window(i);
    }
    if (focus >= 0 && focus != exclude && wins[focus].visible) draw_window(focus);
}

static void scene_rect_ex(int x, int y, int w, int h, int exclude) {
    gfx_set_clip(x, y, w, h);
    draw_wallpaper(x, y, w, h);
    draw_widgets();
    draw_icons();
    draw_all_windows(exclude);
    draw_taskbar();
    gfx_reset_clip();
}

static void scene_rect(int x, int y, int w, int h) {
    scene_rect_ex(x, y, w, h, -1);
}

static void draw_cursor_front(void) {
    static const unsigned char arrow[12] = {
        0x80, 0xC0, 0xE0, 0xF0, 0xF8, 0xFC, 0xFE, 0xF8, 0xD8, 0x88, 0x08, 0x00
    };
    int i, b;
    for (i = 0; i < 12; i++) {
        for (b = 0; b < 8; b++) {
            if (arrow[i] & (0x80 >> b)) gfx_front_pixel(mx + b, my + i, 0x00000000);
            else if (b == 0 && i < 11) gfx_front_pixel(mx + b, my + i, 0x00FFFFFF);
        }
    }
    gfx_front_flush(mx, my, 12, 16);   /* GPU 模式：光标区域也要 flush（并镜像到 LFB） */
}

static void present_rect(int x, int y, int w, int h) {
    gfx_present(x, y, w, h);
    draw_cursor_front();
}

/* ---- 窗口拖动（拖动时预渲染精灵，每帧只做内存拷贝） ---- */

static unsigned int *drag_sprite;
static int sprite_w, sprite_h, sprite_ok;
#define DRAG_M (SHADOW + 8)

static void drag_start(int idx) {
    struct win *w = &wins[idx];
    int sw = w->w;
    int sh = w->h;
    int ox = w->x, oy = w->y;

    if (drag_sprite && (sprite_w != sw || sprite_h != sh)) {
        kfree(drag_sprite);
        drag_sprite = 0;
    }
    if (!drag_sprite) {
        drag_sprite = (unsigned int *) kmalloc((unsigned int) (sw * sh * 4));
        sprite_w = sw;
        sprite_h = sh;
    }
    if (!drag_sprite) {
        sprite_ok = 0;
        dragging = idx;
        return;
    }

    w->x = 0;
    w->y = 0;
    gfx_set_clip(0, 0, sw, sh);
    round_win = 0;                       /* 精灵里不做圆角（底层像素不可信） */
    draw_window(idx);
    round_win = 1;
    gfx_capture(drag_sprite, 0, 0, sw, sh);
    gfx_reset_clip();
    w->x = ox;
    w->y = oy;

    scene_rect_ex(0, 0, GFX_WIDTH, GFX_HEIGHT, idx);
    gfx_present_all();
    draw_cursor_front();
    sprite_ok = 1;
    gfx_comp_start();
    dragging = idx;
}

static void drag_finish(void) {
    dragging = -1;
    sprite_ok = 0;
    full_redraw();
}

static void clamp_win(struct win *w) {
    if (w->x < 2) w->x = 2;
    if (w->y < 2) w->y = 2;
    if (w->x + w->w > GFX_WIDTH - 2) w->x = GFX_WIDTH - 2 - w->w;
    if (w->y + w->h > GFX_HEIGHT - TASKBAR_H - 2) w->y = GFX_HEIGHT - TASKBAR_H - 2 - w->h;
}

static int hit(int x, int y) {
    int order[N_WINS], n = 0, i;
    if (focus >= 0 && wins[focus].visible) order[n++] = focus;
    for (i = N_WINS - 1; i >= 0; i--) {
        if (i != focus && wins[i].visible) order[n++] = i;
    }
    for (i = 0; i < n; i++) {
        struct win *w = &wins[order[i]];
        if (x >= w->x && x < w->x + w->w && y >= w->y && y < w->y + w->h) return order[i];
    }
    return -1;
}

static int hit_icon(int x, int y) {
    int i;
    for (i = 0; i < N_ICONS; i++) {
        if (x >= icon_x[i] && x < icon_x[i] + ICON_SIZE &&
            y >= icon_y[i] && y < icon_y[i] + ICON_SIZE) return i;
    }
    return -1;
}

static void open_app(int idx) {
    wins[idx].visible = 1;
    focus = idx;
    if (idx == 1) settings_sel = 0;
    if (idx == 4) browser_load("aos://home");
    full_redraw();
}

/* v0.32：设置 app 的键盘导航（方向键切换页/行，回车/空格切值，r 恢复默认，Tab 换页） */
static void settings_key(int c) {
    int n = 0;
    const struct set_row *rows = page_rows(settings_page, &n);

    if (c == KEY_UP) {
        if (settings_sel > 0) settings_sel--;
        full_redraw();
    } else if (c == KEY_DOWN) {
        if (settings_sel < n - 1) settings_sel++;
        full_redraw();
    } else if (c == KEY_LEFT) {
        settings_page = (settings_page + SETTINGS_TABS - 1) % SETTINGS_TABS;
        settings_sel = 0;
        serial_write_string("wm: settings keyboard page\n");
        full_redraw();
    } else if (c == KEY_RIGHT || c == '\t') {
        settings_page = (settings_page + 1) % SETTINGS_TABS;
        settings_sel = 0;
        serial_write_string("wm: settings keyboard page\n");
        full_redraw();
    } else if (c == '\n' || c == ' ') {
        if (settings_sel >= 0 && settings_sel < n) {
            enum settings_key k = rows[settings_sel].key;
            int v = (settings_get(k) + 1) % settings_value_count(k);
            settings_set(k, v);
            serial_write_string("wm: settings keyboard toggle\n");
            full_redraw();
        }
    } else if (c == 'r' || c == 'R') {
        settings_reset();
        serial_write_string("wm: settings keyboard reset\n");
        full_redraw();
    }
}

static void close_app(int idx) {
    if (idx == 3) speaker_off();          /* 关播放器时停掉提示音 */
    wins[idx].visible = 0;
    if (focus == idx) focus = -1;
    full_redraw();
}

static int settings_click(int x, int y) {
    struct win *w = &wins[1];
    int i, n = 0;
    const struct set_row *rows;

    if (!w->visible) return 0;

    for (i = 0; i < SETTINGS_TABS; i++) {
        if (x >= SET_TAB_X(w, i) && x < SET_TAB_X(w, i) + SET_TAB_W(w) &&
            y >= SET_TAB_Y(w) && y < SET_TAB_Y(w) + SET_TAB_H) {
            settings_page = i;
            settings_sel = 0;
            full_redraw();
            return 1;
        }
    }

    rows = page_rows(settings_page, &n);
    for (i = 0; i < n; i++) {
        enum settings_key k = rows[i].key;
        int ry = SET_ROW_Y(w, i);
        if (x >= SET_CHIP_X(w) && x < SET_CHIP_X(w) + SET_CHIP_W &&
            y >= ry + 5 && y < ry + 29) {
            int v = (settings_get(k) + 1) % settings_value_count(k);
            settings_sel = i;
            settings_set(k, v);
            full_redraw();
            return 1;
        }
    }

    if (x >= w->x + 12 && x < w->x + 136 &&
        y >= SET_RESET_Y(w) && y < SET_RESET_Y(w) + 24) {
        settings_reset();
        full_redraw();
        return 1;
    }
    return 0;
}

/* ---- v0.32：长按图标拖动 ---- */

static void clamp_icon(int i) {
    if (icon_x[i] < 8) icon_x[i] = 8;
    if (icon_y[i] < 40) icon_y[i] = 40;
    if (icon_x[i] > GFX_WIDTH - ICON_SIZE - 8) icon_x[i] = GFX_WIDTH - ICON_SIZE - 8;
    if (icon_y[i] > GFX_HEIGHT - TASKBAR_H - ICON_H - 8)
        icon_y[i] = GFX_HEIGHT - TASKBAR_H - ICON_H - 8;
}

static void snap_icon(int i) {
    icon_x[i] = ((icon_x[i] + DRAG_STEP / 2) / DRAG_STEP) * DRAG_STEP;
    icon_y[i] = ((icon_y[i] + DRAG_STEP / 2) / DRAG_STEP) * DRAG_STEP;
    clamp_icon(i);
}

static void redraw_icon_region(int i) {
    int x = icon_x[i] - 4, y = icon_y[i] - 4;
    int w = ICON_SIZE + 8, h = ICON_H + 8;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > GFX_WIDTH) w = GFX_WIDTH - x;
    if (y + h > GFX_HEIGHT) h = GFX_HEIGHT - y;
    if (w <= 0 || h <= 0) return;
    scene_rect(x, y, w, h);
    present_rect(x, y, w, h);
}

static void icon_drag_move(void) {
    int i = icon_drag;
    int nx, ny, ox, oy;
    if (i < 0) return;
    nx = mx - icon_off_x;
    ny = my - icon_off_y;
    /* 先按旧位置清一遍，再改位置、画新位置（只重画两个小矩形，代价很小） */
    ox = icon_x[i]; oy = icon_y[i];
    redraw_icon_region(i);
    icon_x[i] = nx; icon_y[i] = ny;
    clamp_icon(i);
    redraw_icon_region(i);
    (void) ox; (void) oy;
}

static void full_redraw(void) {
    if ((!wall_ok && !wall_failed) || (wall_ok && wall_tag != wall_key())) wall_build();
    gfx_reset_clip();
    scene_rect(0, 0, GFX_WIDTH, GFX_HEIGHT);
    gfx_present_all();
    draw_cursor_front();
}

static int wm_active;

void wm_run(int autostart) {
    unsigned int last_input = time_ms();

    if (wm_active) return;

    if (!gfx_active()) {
        console_write("desktop: no graphics mode\n");
        return;
    }
    console_write(autostart
        ? "desktop: graphical session (Exit powers off)\n"
        : "desktop: ESC or the Exit button returns to the shell\n");
    wm_active = 1;
    term_init();
    console_set_sink(term_putc);
    console_write("zeroAOS v0.32 terminal\n");
    console_write(autostart
        ? "Click Terminal / Settings. Settings: arrow keys / Enter / r; pages Theme/Developer/API/Widgets. Long-press an icon to move it.\n\n"
        : "Click Terminal / Settings. Settings pages: Theme / Developer / API / Widgets. Long-press an icon to move it. ESC returns.\n\n");
    shell_prompt();
    load_app_files();        /* v0.32：读 demo.img / song.txt（有文件时 Preview/Player 用文件内容） */
    if (!gfx_back_start()) {
        console_write("desktop: no memory for back buffer, running without it\n");
    } else {
        gfx_gpu_start();     /* v0.32：virtio-gpu 可用就把后台缓冲作为扫描输出 */
    }

    mx = GFX_WIDTH / 2;
    my = GFX_HEIGHT / 2;
    focus = -1;
    dragging = -1;
    buttons = 0;
    prev_buttons = 0;
    icon_press = -1;
    icon_drag = -1;
    settings_page = 0;
    icon_x[0] = 32;  icon_y[0] = 620;
    icon_x[1] = 136; icon_y[1] = 620;
    {   /* v0.32：桌面图标位置从启动盘恢复 */
        int k;
        for (k = 0; k < N_ICONS && k < 4; k++) {
            if (persist_icon_x(k) >= 0) { icon_x[k] = persist_icon_x(k); icon_y[k] = persist_icon_y(k); }
        }
    }

    full_redraw();

    for (;;) {
        bridge_poll();
        net_poll();
        os_agent_tick();
        if (wins[3].visible) player_tick();
        {
            int c = keyboard_getchar();
            if (c >= 0) {
                last_input = time_ms();
                if (c == 27) {
                    if (focus == 1 && wins[1].visible) close_app(1);   /* ESC：先关设置窗口 */
                    else if (!autostart) break;
                } else if (focus == 0) {
                    term_input_char((char) c);
                } else if (focus == 1 && wins[1].visible) {
                    settings_key(c);
                } else if (focus >= 2 && wins[focus].visible) {
                    app_key(focus, c);
                }
            }
        }

        {
            int dx, dy, btn, ax, ay, ab;
            int old_mx = mx, old_my = my;
            int have = 0;

            if (usb_tablet_poll(&ax, &ay, &ab)) {
                mx = ax; my = ay; btn = ab; have = 1;
            } else if (mouse_poll(&dx, &dy, &btn)) {
                mx += dx; my += dy; have = 1;
            }

            if (have) {
                last_input = time_ms();
                if (mx < 0) mx = 0;
                if (my < 0) my = 0;
                if (mx >= GFX_WIDTH) mx = GFX_WIDTH - 1;
                if (my >= GFX_HEIGHT) my = GFX_HEIGHT - 1;

                {   /* v0.32：图标悬停反馈（只重画两个小矩形） */
                    int hv = hit_icon(mx, my);
                    if (hv != icon_hover) {
                        int old = icon_hover;
                        icon_hover = hv;
                        if (old >= 0) redraw_icon_region(old);
                        if (hv >= 0) redraw_icon_region(hv);
                        draw_cursor_front();
                    }
                }

                if ((btn & 1) && !(prev_buttons & 1)) {        /* 按下 */
                    int handled = 0, i;
                    last_input = time_ms();
                    press_ms = time_ms();
                    press_mx = mx; press_my = my; press_moved = 0;
                    icon_press = -1;

                    if (my >= GFX_HEIGHT - TASKBAR_H) {
                        handled = 1;
                        if (mx >= GFX_WIDTH - 70) {
                            if (autostart) machine_poweroff();
                            break;
                        }
                        for (i = 0; i < N_WINS; i++) {
                            if (mx >= TB_BTN_X(i) && mx < TB_BTN_X(i) + TB_BTN_W) {
                                open_app(i);
                                break;
                            }
                        }
                    }

                    if (!handled) {
                        int ic = hit_icon(mx, my);
                        if (ic >= 0) {
                            icon_press = ic;            /* 等松手：短按启动，长按拖动 */
                        } else {
                            int w = hit(mx, my);
                            if (w >= 0) {
                                int changed = (w != focus);
                                focus = w;
                                if (my < wins[w].y + 26) {
                                    int lx = mx - wins[w].x, ly = my - wins[w].y;
                                    if (ly >= 6 && ly < 24 && lx >= 8 && lx < 61) {
                                        if (lx < 27) close_app(w);          /* 红 */
                                        else if (lx < 45) minimize_win(w);  /* 黄 */
                                        else toggle_maximize(w);            /* 绿 */
                                        dragging = -1;
                                    } else {
                                        drag_dx = mx - wins[w].x;
                                        drag_dy = my - wins[w].y;
                                        drag_start(w);
                                    }
                                } else {
                                    dragging = -1;
                                    if (w == 1) settings_click(mx, my);
                                    else if (w == 2) preview_click(mx, my);
                                    else if (w == 3) player_click(mx, my);
                                    else if (w == 4) { if (browser_click(mx, my)) full_redraw(); }
                                    else if (changed) full_redraw();
                                }
                            }
                        }
                    }
                } else if (!(btn & 1) && (prev_buttons & 1)) {  /* 松开 */
                    if (icon_drag >= 0) {
                        snap_icon(icon_drag);
                        persist_set_icon(icon_drag, icon_x[icon_drag], icon_y[icon_drag]);
                        persist_save();
                        serial_write_string("wm: icon dropped\n");
                        icon_drag = -1;
                        full_redraw();
                    } else if (icon_press >= 0 && !press_moved) {
                        open_app(icons[icon_press].win);
                    }
                    icon_press = -1;
                    if (dragging >= 0) drag_finish();
                }

                buttons = btn;
                prev_buttons = btn;

                if (dragging >= 0 && (btn & 1)) {
                    struct win *w = &wins[dragging];
                    int old_x = w->x, old_y = w->y;
                    w->x = mx - drag_dx;
                    w->y = my - drag_dy;
                    clamp_win(w);
                    if (w->x != old_x || w->y != old_y) {
                        int x0 = (old_x < w->x ? old_x : w->x) - DRAG_M;
                        int y0 = (old_y < w->y ? old_y : w->y) - DRAG_M;
                        int x1 = (old_x > w->x ? old_x : w->x) + w->w + DRAG_M + 4;
                        int y1 = (old_y > w->y ? old_y : w->y) + w->h + DRAG_M + 4;
                        if (sprite_ok) {
                            int i;
                            gfx_comp_copy(x0, y0, x1 - x0, y1 - y0);
                            if (shadows_on()) {
                                for (i = 0; i < SHADOW; i++)
                                    gfx_comp_fill(w->x - 2 + i, w->y + w->h - 2 + i, w->w + 4, 2, 0x0010151C);
                                gfx_comp_fill(w->x + w->w, w->y + 8, SHADOW, w->h - 8, 0x0010151C);
                            }
                            gfx_comp_fill(w->x - 1, w->y - 1, w->w + 2, 1, 0x00D8DEE9);
                            gfx_comp_fill(w->x - 1, w->y + w->h, w->w + 2, 1, 0x00D8DEE9);
                            gfx_comp_fill(w->x - 1, w->y, 1, w->h, 0x00D8DEE9);
                            gfx_comp_fill(w->x + w->w, w->y, 1, w->h, 0x00D8DEE9);
                            gfx_comp_blit(drag_sprite, sprite_w, sprite_h,
                                          w->x, w->y, x0, y0, x1 - x0, y1 - y0);
                            gfx_present_comp(x0, y0, x1 - x0, y1 - y0);
                        } else {
                            gfx_present(x0, y0, x1 - x0, y1 - y0);
                        }
                        draw_cursor_front();
                    }
                } else if (mx != old_mx || my != old_my) {
                    /* v0.32：小矩形重绘会把该区域刷黑（壁纸缓存局部 blit 的 bug），
                       先整屏重绘保证正确；以后再做真正的脏矩形优化 */
                    full_redraw();
                }
            }
        }

        /* 长按判定：不依赖新的鼠标事件——按钮按住时 100Hz 的时钟中断会让循环一直醒着 */
        if (icon_press >= 0 && icon_drag < 0 && (buttons & 1) &&
            time_ms() - press_ms >= LONG_PRESS_MS) {
            icon_drag = icon_press;
            icon_off_x = mx - icon_x[icon_drag];
            icon_off_y = my - icon_y[icon_drag];
            serial_write_string("wm: long-press detected, icon drag start\n");
            full_redraw();
        }
        if (icon_press >= 0 && icon_drag < 0 && (buttons & 1) &&
            (mx != press_mx || my != press_my)) {
            int ddx = mx - press_mx, ddy = my - press_my;
            if (ddx * ddx + ddy * ddy > 36) press_moved = 1;
        }
        if (icon_drag >= 0 && (buttons & 1)) icon_drag_move();

        {   /* 终端脏行 */
            struct win *tw = &wins[0];
            int r, top = -1, bottom = -1;
            if (tw->visible) {
                for (r = 0; r < TERM_ROWS; r++) {
                    if (term_row_dirty(r)) { if (top < 0) top = r; bottom = r; }
                }
                if (top >= 0 && dragging < 0 && icon_drag < 0) {
                    if (focus == 0) {
                        for (r = top; r <= bottom; r++) {
                            if (term_row_dirty(r)) { term_draw_row(tw, r); term_row_clean(r); }
                        }
                        term_draw_cursor(tw);
                        gfx_present(TERM_X(tw), TERM_Y(tw) + top * 16, tw->w - 8, (bottom - top + 1) * 16);
                        draw_cursor_front();
                    } else {
                        full_redraw();
                    }
                }
            }
        }
        if (!autostart && settings_get(SET_IDLE_EXIT) && time_ms() - last_input > 60000) {
            console_write("desktop: no input for 60s, returning to shell\n");
            break;
        }
        __asm__ __volatile__("sti; hlt");
    }

    console_set_sink(0);
    gfx_reset_clip();
    gfx_back_stop();
    gfx_clear(0);
    wm_active = 0;
    console_write("\ndesktop: closed\n");
}

void wm_info(void) {
    int i;
    console_write("wm: win0=");
    console_write_dec((unsigned int) wins[0].x); console_write(",");
    console_write_dec((unsigned int) wins[0].y);
    console_write(" win1=");
    console_write_dec((unsigned int) wins[1].x); console_write(",");
    console_write_dec((unsigned int) wins[1].y);
    console_write(" visible=");
    console_write_dec((unsigned int) (wins[0].visible + wins[1].visible * 2 + wins[2].visible * 4 + wins[3].visible * 8));
    console_write(" focus=");
    console_write_dec((unsigned int) (focus + 1));
    console_write(" settings=");
    console_write_dec(settings_changes());
    console_write(" bg=");
    console_write(settings_value_name(SET_BG, settings_get(SET_BG)));
    console_write(" icons=");
    for (i = 0; i < N_ICONS; i++) {
        if (i) console_write(";");
        console_write_dec((unsigned int) icon_x[i]);
        console_write(",");
        console_write_dec((unsigned int) icon_y[i]);
    }
    console_write("\n");
}
