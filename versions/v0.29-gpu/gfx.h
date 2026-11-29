#ifndef GFX_H
#define GFX_H

/* 图形模式（v0.18）：VBE 1024x768x32 线性帧缓冲。
   boot.asm 里切好模式，把 LFB 物理地址写在 0x4500、8x16 字库拷到 0x8000；
   内核在分页打开前把这两样读走，再把 LFB 映射到 GFX_VBASE。
   文字控制台同时画到帧缓冲（vga.c 的 0xB8000 影子照旧，测试不受影响）。 */

#define GFX_WIDTH   1024
#define GFX_HEIGHT  768
#define GFX_PITCH   4096                 /* 1024 * 4 */
#define GFX_VBASE   0xFD000000U          /* LFB 映射到的虚拟地址（0xFC000000 以上是空闲区） */

void gfx_early_init(void);               /* 分页打开前调用：拷字库、记下 LFB 物理地址 */
void gfx_init(void);                     /* 映射 LFB、清屏 */
int  gfx_active(void);

void gfx_clear(unsigned int color);
void gfx_putc(char c, unsigned char fg, unsigned char bg);   /* 跟控制台一样处理 \n \r \b \t */
void gfx_demo(void);                     /* 渐变 + 矩形 + 圆 + 文字 */
void gfx_background(void);               /* 开机默认背景：深色渐变 + 底部信息条 */
void gfx_set_cursor(int c, int r);       /* 把文字光标放到第 c 列、第 r 行 */

/* ---- v0.21：双缓冲合成 ----
   桌面模式下所有绘制先写后台缓冲，再用 gfx_present 把脏区拷到前台，
   这样拖动窗口时不会先看到“旧窗口抹掉、新窗口还没画”的中间帧。 */
int  gfx_back_start(void);               /* 分配后台缓冲（3MB）；1 = 成功 */
int  gfx_gpu_start(void);                /* v0.29：把后台缓冲 attach 成 virtio-gpu 资源并扫出 */
void gfx_front_flush(int x, int y, int w, int h);   /* 光标等直接写前台的区域补一次 flush */
int  gfx_is_gpu(void);
void gfx_back_stop(void);
int  gfx_has_back(void);
void gfx_set_clip(int x, int y, int w, int h);
void gfx_reset_clip(void);
void gfx_present(int x, int y, int w, int h);   /* 后台 → 前台 */
void gfx_present_all(void);
void gfx_front_pixel(int x, int y, unsigned int color);   /* 直接写前台（画鼠标指针用） */
void gfx_front_fill(int x, int y, int w, int h, unsigned int color);

/* v0.24：拖动合成缓冲（第二块后台缓冲）。先把“场景 + 被拖窗口”合成好，
   再一次性拷到前台，避免先擦窗口再画窗口造成的一帧闪烁。 */
int  gfx_comp_start(void);
void gfx_comp_stop(void);
void gfx_comp_copy(int x, int y, int w, int h);                 /* 后台 → 合成缓冲 */
void gfx_comp_fill(int x, int y, int w, int h, unsigned int color);
void gfx_comp_blit(const unsigned int *src, int sw, int sh,
                   int dx, int dy, int cx, int cy, int cw, int ch);
void gfx_present_comp(int x, int y, int w, int h);              /* 合成缓冲 → 前台 */
void gfx_capture(unsigned int *dst, int x, int y, int w, int h);   /* 后台区域 → 内存 */
void gfx_back_blit(const unsigned int *src, int sw, int dx, int dy, int cw, int ch);
/* v0.27：把绘制目标临时切到内存位图（图标超采样用）。期间所有绘制都写进 buf。 */
void gfx_offscreen_begin(unsigned int *buf, int w, int h);
void gfx_offscreen_end(void);
/* v0.27：内存 → 后台缓冲，带裁剪和 clip 矩形（壁纸缓存用） */
void gfx_front_blit(const unsigned int *src, int sw, int sh,
                    int dx, int dy, int cx, int cy, int cw, int ch); /* 内存 → 前台，带裁剪 */
void gfx_text_at(int x, int y, const char *s, unsigned int fg, unsigned int bg); /* 任意像素位置画字（RGB） */
void gfx_text_alpha(int x, int y, const char *s, unsigned int fg);  /* 透明背景，只画字形 */
void gfx_fill_rect(int x, int y, int w, int h, unsigned int color);                 /* 实心矩形 */
void gfx_putpixel_safe(int x, int y, unsigned int color);                           /* 带裁剪的点 */
unsigned int gfx_get_pixel(int x, int y);                                           /* 读回前台一个点 */
unsigned int gfx_get_draw_pixel(int x, int y);                                      /* 读当前绘制目标（桌面=后台缓冲） */

#endif
