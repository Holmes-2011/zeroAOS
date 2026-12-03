/* v0.32：legacy virtio-gpu 2D —— 把 guest 内存画布 attach 成 GPU 资源并扫描输出。 */

#include "virtio_gpu.h"
#include "pci.h"
#include "io.h"
#include "paging.h"
#include "kstring.h"
#include "serial.h"
#include "time.h"

#define RING_BYTES 16384
#define CMD_BYTES  16384

/* legacy virtio-pci 寄存器（和 virtio_net.c 一致） */
#define STATUS    0x12
#define QSELECT   0x0E
#define QSIZE_R   0x0C
#define QADDR     0x08
#define QNOTIFY   0x10
#define FEATURES  0x00
#define GUESTFEAT 0x04

/* virtio-gpu 控制命令 */
#define GPU_GET_DISPLAY_INFO     0x0100
#define GPU_RESOURCE_CREATE_2D   0x0101
#define GPU_SET_SCANOUT          0x0103
#define GPU_RESOURCE_FLUSH       0x0104
#define GPU_TRANSFER_TO_HOST_2D  0x0105
#define GPU_RESOURCE_ATTACH_BACKING 0x0106

#define GPU_OK_NODATA   0x1100
#define GPU_OK_DISPLAY  0x1101

#define GPU_FORMAT_B8G8R8A8_UNORM 1
#define RES_ID 1

struct vring_desc { unsigned long long addr; unsigned int len; unsigned short flags; unsigned short next; } __attribute__((packed));
struct vring_avail { unsigned short flags; unsigned short idx; unsigned short ring[]; } __attribute__((packed));
struct vring_used_elem { unsigned int id; unsigned int len; } __attribute__((packed));
struct vring_used { unsigned short flags; unsigned short idx; struct vring_used_elem ring[]; } __attribute__((packed));

static unsigned char ctrl_ring[RING_BYTES] __attribute__((aligned(4096)));
static unsigned char cmd_buf[CMD_BYTES] __attribute__((aligned(16)));
static unsigned char resp_buf[CMD_BYTES] __attribute__((aligned(16)));

static unsigned short io;
static int ready;
static unsigned int qn;
static unsigned int last_used;
static struct vring_desc  *desc;
static struct vring_avail *avail;
static struct vring_used  *used;
static unsigned int gpu_w, gpu_h;

/* v0.32 modern virtio-pci（QEMU 10 / UTM 默认只给现代接口） */
#define BAR_VA 0xF9000000U
static int modern;
static volatile unsigned char *cc;      /* common config */
static volatile unsigned char *nc;      /* notify config */
static volatile unsigned char *dc;      /* device config */
static unsigned int notify_mul = 4;

static unsigned int phys(const void *p) { return V2P((unsigned int) p); }
static unsigned int align4k(unsigned int v) { return (v + 4095) & ~4095U; }

static void dbg_dec(unsigned int v) {
    char b[12]; int n = 0;
    if (!v) { serial_write_char('0'); return; }
    while (v && n < 11) { b[n++] = (char) ('0' + v % 10); v /= 10; }
    while (n--) serial_write_char(b[n]);
}

static unsigned char pci_r8(int b, int d, int f, int off) {
    return (unsigned char) ((pci_read32(b, d, f, off & 0xFC) >> ((off & 3) * 8)) & 0xFF);
}
static unsigned short pci_r16(int b, int d, int f, int off) {
    return (unsigned short) ((pci_read32(b, d, f, off & 0xFC) >> ((off & 3) * 8)) & 0xFFFF);
}

/* 把 PCI BAR 映射到固定虚拟地址（每 BAR 64KB） */
static volatile unsigned char *map_bar(int b, int d, int f, int bar) {
    unsigned int base = pci_read32(b, d, f, 0x10 + bar * 4) & ~0xFU;
    unsigned int va = BAR_VA + (unsigned int) bar * 0x10000U;
    unsigned int i;
    if ((pci_read32(b, d, f, 0x10 + bar * 4) & 0x4) && bar < 5)   /* 64 位 BAR */
        base |= (pci_read32(b, d, f, 0x10 + (bar + 1) * 4) & ~0xFU) << 0;  /* 低 32 位已够（<4GB） */
    if (!base) return 0;
    for (i = 0; i < 0x10000; i += 4096)
        paging_map(va + i, base + i, PAGE_PRESENT | PAGE_WRITABLE);
    return (volatile unsigned char *) va;
}

static void queue_notify(void) {
    if (modern) {
        unsigned short off = *(volatile unsigned short *) (cc + 0x1E);
        *(volatile unsigned short *) (nc + (unsigned int) off * notify_mul) = 0;
    } else {
        outw(io + QNOTIFY, 0);
    }
}

static void ring_layout(unsigned char *base) {
    desc  = (struct vring_desc *) base;
    avail = (struct vring_avail *) (base + 16 * qn);
    used  = (struct vring_used *)  (base + align4k(16 * qn + 6 + 2 * qn));
}

/* 发一条控制命令，返回响应类型；超时返回 0xFFFFFFFF */
static unsigned int ctrl_cmd(unsigned int cmd_len, unsigned int resp_len) {
    unsigned int start;
    struct vring_used_elem e;
    desc[0].addr = phys(cmd_buf);
    desc[0].len = cmd_len;
    desc[0].flags = 1;                       /* VRING_DESC_F_NEXT：命令描述符后面还挂着响应 */
    desc[0].next = 1;
    desc[1].addr = phys(resp_buf);
    desc[1].len = resp_len;
    desc[1].flags = 2;                       /* VRING_DESC_F_WRITE */
    desc[1].next = 0;
    avail->ring[avail->idx % qn] = 0;
    avail->idx++;
    queue_notify();
    start = time_ms();
    while (used->idx == last_used) {
        if (time_ms() - start > 1000) { serial_write_string("gpu: command timeout\n"); return 0xFFFFFFFFU; }
    }
    e = used->ring[last_used % qn];
    last_used++;
    if (e.len < 4) { serial_write_string("gpu: short response\n"); return 0xFFFFFFFFU; }
    return *(unsigned int *) resp_buf;
}

static void hdr(unsigned int type) {
    memset(cmd_buf, 0, 64);
    *(unsigned int *) (cmd_buf + 0) = type;
}

static int display_size(void) {
    unsigned int r;
    hdr(GPU_GET_DISPLAY_INFO);
    r = ctrl_cmd(24, 24 + 16 * 24);
    if (r != GPU_OK_DISPLAY) { serial_write_string("gpu: GET_DISPLAY_INFO failed\n"); return 0; }
    /* scanout 0: rect(x,y,w,h) at resp+24, enabled at +40 */
    if (*(unsigned int *) (resp_buf + 40) == 0) { serial_write_string("gpu: scanout 0 disabled\n"); return 0; }
    {
        unsigned int dw = *(unsigned int *) (resp_buf + 24 + 8);
        unsigned int dh = *(unsigned int *) (resp_buf + 24 + 12);
        serial_write_string("gpu: host display ");
        dbg_dec(dw); serial_write_char('x'); dbg_dec(dh); serial_write_string("\n");
    }
    return 1;
}

static int create_and_attach(const unsigned int *pages, unsigned int count) {
    unsigned int r, i;
    unsigned char *p;

    hdr(GPU_RESOURCE_CREATE_2D);
    *(unsigned int *) (cmd_buf + 24) = RES_ID;
    *(unsigned int *) (cmd_buf + 28) = GPU_FORMAT_B8G8R8A8_UNORM;
    *(unsigned int *) (cmd_buf + 32) = gpu_w;
    *(unsigned int *) (cmd_buf + 36) = gpu_h;
    r = ctrl_cmd(24 + 16, 24);
    if (r != GPU_OK_NODATA) { serial_write_string("gpu: create 2d failed\n"); return 0; }

    hdr(GPU_RESOURCE_ATTACH_BACKING);
    *(unsigned int *) (cmd_buf + 24) = RES_ID;
    *(unsigned int *) (cmd_buf + 28) = count;
    p = cmd_buf + 32;
    for (i = 0; i < count; i++) {
        *(unsigned long long *) p = (unsigned long long) pages[i];
        *(unsigned int *) (p + 8) = 4096;
        *(unsigned int *) (p + 12) = 0;
        p += 16;
    }
    r = ctrl_cmd(32 + 16 * count, 24);
    if (r != GPU_OK_NODATA) { serial_write_string("gpu: attach backing failed\n"); return 0; }
    return 1;
}

static int set_scanout(void) {
    unsigned int r;
    hdr(GPU_SET_SCANOUT);
    *(unsigned int *) (cmd_buf + 24) = 0;          /* x */
    *(unsigned int *) (cmd_buf + 28) = 0;          /* y */
    *(unsigned int *) (cmd_buf + 32) = gpu_w;
    *(unsigned int *) (cmd_buf + 36) = gpu_h;
    *(unsigned int *) (cmd_buf + 40) = 0;          /* scanout_id */
    *(unsigned int *) (cmd_buf + 44) = RES_ID;
    r = ctrl_cmd(24 + 24, 24);
    if (r != GPU_OK_NODATA) { serial_write_string("gpu: set scanout failed\n"); return 0; }
    return 1;
}

extern void gfx_gpu_alpha_patch(int x, int y, int w, int h);

void virtio_gpu_flush(int x, int y, int w, int h) {
    unsigned int r;
    unsigned int off;
    if (!ready || w <= 0 || h <= 0) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > (int) gpu_w) w = (int) gpu_w - x;
    if (y + h > (int) gpu_h) h = (int) gpu_h - y;
    if (w <= 0 || h <= 0) return;
    gfx_gpu_alpha_patch(x, y, w, h);   /* SPICE 按 ARGB 显示：把 X 字节补成 0xFF，避免整屏透明黑 */
    off = ((unsigned int) y * gpu_w + (unsigned int) x) * 4;

    hdr(GPU_TRANSFER_TO_HOST_2D);
    *(unsigned int *) (cmd_buf + 24) = (unsigned int) x;
    *(unsigned int *) (cmd_buf + 28) = (unsigned int) y;
    *(unsigned int *) (cmd_buf + 32) = (unsigned int) w;
    *(unsigned int *) (cmd_buf + 36) = (unsigned int) h;
    *(unsigned long long *) (cmd_buf + 40) = off;
    *(unsigned int *) (cmd_buf + 48) = RES_ID;
    r = ctrl_cmd(24 + 32, 24);
    if (r != GPU_OK_NODATA) return;

    hdr(GPU_RESOURCE_FLUSH);
    *(unsigned int *) (cmd_buf + 24) = (unsigned int) x;
    *(unsigned int *) (cmd_buf + 28) = (unsigned int) y;
    *(unsigned int *) (cmd_buf + 32) = (unsigned int) w;
    *(unsigned int *) (cmd_buf + 36) = (unsigned int) h;
    *(unsigned int *) (cmd_buf + 40) = RES_ID;
    (void) ctrl_cmd(24 + 20, 24);
}

static int modern_init(int b, int d, int f, unsigned int width, unsigned int height,
                       const unsigned int *pages, unsigned int count) {
    int cap, guard = 0;
    unsigned int lo, hi;
    unsigned char *ringp;
    int common_bar = -1, notify_bar = -1, dev_bar = -1;
    unsigned int common_off = 0, notify_off = 0, dev_off = 0;

    if (!(pci_r16(b, d, f, 0x06) & 0x10)) return 0;      /* 没有 capability 列表 */
    cap = pci_r8(b, d, f, 0x34) & 0xFC;
    while (cap && guard++ < 48) {
        if (pci_r8(b, d, f, cap) == 0x09) {
            unsigned char type = pci_r8(b, d, f, cap + 3);
            unsigned char bar = pci_r8(b, d, f, cap + 4);
            unsigned int off = pci_read32(b, d, f, cap + 8);
            unsigned int len = pci_read32(b, d, f, cap + 12);
            unsigned char clen = pci_r8(b, d, f, cap + 2);
            if (type == 1) { common_bar = bar; common_off = off; (void) len; }
            else if (type == 2) { notify_bar = bar; notify_off = off; if (clen >= 20) notify_mul = pci_read32(b, d, f, cap + 16); }
            else if (type == 4) { dev_bar = bar; dev_off = off; }
        }
        cap = pci_r8(b, d, f, cap + 1) & 0xFC;
    }
    if (common_bar < 0 || notify_bar < 0 || dev_bar < 0) return 0;

    {
        volatile unsigned char *base = map_bar(b, d, f, common_bar);
        cc = base ? base + common_off : 0;
    }
    {
        volatile unsigned char *base = map_bar(b, d, f, notify_bar);
        nc = base ? base + notify_off : 0;
    }
    {
        volatile unsigned char *base = map_bar(b, d, f, dev_bar);
        dc = base ? base + dev_off : 0;
    }
    if (!cc || !nc || !dc) { serial_write_string("gpu: BAR map failed\n"); return 0; }

    if (*(volatile unsigned int *) (dc + 8) == 0) { serial_write_string("gpu: num_scanouts=0\n"); return 0; }

    /* 状态机 + 特性协商（必须 ack VIRTIO_F_VERSION_1 = 高 32 位 bit0） */
    *(volatile unsigned char *) (cc + 0x14) = 0;
    { unsigned int t = 0; while (*(volatile unsigned char *) (cc + 0x14) != 0 && t < 1000) t++; }
    *(volatile unsigned char *) (cc + 0x14) = 1;
    *(volatile unsigned char *) (cc + 0x14) = 3;
    *(volatile unsigned int *) (cc + 0x00) = 0; lo = *(volatile unsigned int *) (cc + 0x04);
    *(volatile unsigned int *) (cc + 0x00) = 1; hi = *(volatile unsigned int *) (cc + 0x04);
    (void) lo;
    *(volatile unsigned int *) (cc + 0x08) = 1;
    *(volatile unsigned int *) (cc + 0x0C) = hi & 1u;
    *(volatile unsigned int *) (cc + 0x08) = 0;
    *(volatile unsigned int *) (cc + 0x0C) = 0;

    *(volatile unsigned short *) (cc + 0x16) = 0;        /* queue_select = 0 */
    qn = *(volatile unsigned short *) (cc + 0x18);
    if (qn < 2 || qn > 1024) { serial_write_string("gpu: bad queue size\n"); return 0; }
    if (qn > 256) qn = 256;
    serial_write_string("gpu: legacy queue size ");
    dbg_dec(qn); serial_write_char('\n');
    memset(ctrl_ring, 0, RING_BYTES);
    ring_layout(ctrl_ring);
    *(volatile unsigned int *) (cc + 0x20) = phys(desc);
    *(volatile unsigned int *) (cc + 0x28) = phys(avail);
    *(volatile unsigned int *) (cc + 0x30) = phys(used);
    *(volatile unsigned short *) (cc + 0x1C) = 1;        /* queue_enable */
    *(volatile unsigned char *) (cc + 0x14) = 7;         /* DRIVER_OK */

    modern = 1;
    last_used = 0;
    ready = 1;
    gpu_w = width;
    gpu_h = height;
    ringp = ctrl_ring;
    if (!display_size() || !create_and_attach(pages, count) || !set_scanout()) {
        ready = 0; modern = 0; return 0;
    }
    virtio_gpu_flush(0, 0, (int) gpu_w, (int) gpu_h);
    serial_write_string("gpu: virtio-gpu 2D ready (modern PCI) ");
    dbg_dec(gpu_w); serial_write_char('x'); dbg_dec(gpu_h);
    serial_write_string("\n");
    (void) ringp;
    return 1;
}

int virtio_gpu_init(unsigned int width, unsigned int height,
                    const unsigned int *phys_pages, unsigned int page_count) {
    int b = -1, d = -1, f = 0;
    unsigned int bar0;

    if (!pci_find_id(0x1AF4, 0x1110, &b, &d, &f) &&
        !pci_find_id(0x1AF4, 0x1010, &b, &d, &f) &&
        !pci_find_id(0x1AF4, 0x1050, &b, &d, &f)) {
        return 0;
    }
    if (modern_init(b, d, f, width, height, phys_pages, page_count)) return 1;

    bar0 = pci_read32(b, d, f, 0x10);
    if (!(bar0 & 1)) { serial_write_string("gpu: no usable virtio interface\n"); return 0; }
    io = (unsigned short) (bar0 & 0xFFFC);
    pci_write16(b, d, f, 0x04, 0x0007);

    outb(io + STATUS, 0);
    { unsigned int t = 0; while (inb(io + STATUS) != 0 && t < 1000) t++; }
    outb(io + STATUS, 1);
    outb(io + STATUS, 3);
    outl(io + GUESTFEAT, 0);                    /* 2D 基础命令不需要特性位 */

    /* num_scanouts: legacy device config offset 0x1C */
    if (inl(io + 0x1C) == 0) { serial_write_string("gpu: num_scanouts=0\n"); return 0; }

    outw(io + QSELECT, 0);
    qn = inw(io + QSIZE_R) & 0x7FFF;
    if (qn < 2 || qn > 1024) { serial_write_string("gpu: bad queue size\n"); return 0; }
    if (qn > 256) qn = 256;
    serial_write_string("gpu: legacy queue size ");
    dbg_dec(qn); serial_write_char('\n');
    memset(ctrl_ring, 0, RING_BYTES);
    ring_layout(ctrl_ring);
    outw(io + QSELECT, 0);
    outw(io + QSIZE_R, (unsigned short) qn);
    outl(io + QADDR, phys(ctrl_ring) >> 12);
    outb(io + STATUS, 7);

    last_used = 0;
    ready = 1;
    gpu_w = width;
    gpu_h = height;

    if (!display_size() || !create_and_attach(phys_pages, page_count) || !set_scanout()) {
        ready = 0;
        return 0;
    }
    virtio_gpu_flush(0, 0, (int) gpu_w, (int) gpu_h);
    serial_write_string("gpu: virtio-gpu 2D ready ");
    dbg_dec(gpu_w); serial_write_char('x'); dbg_dec(gpu_h);
    serial_write_string(" (resource+scanout+flush)\n");
    return 1;
}

int virtio_gpu_ready(void) { return ready; }
const char *virtio_gpu_status(void) { return "virtio-gpu 2D"; }
