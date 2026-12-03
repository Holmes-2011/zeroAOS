/* v0.32：最小文件系统实现（flat namespace + 连续块分配）。 */

#include "fs.h"
#include "blockdev.h"
#include "kstring.h"
#include "serial.h"

extern const unsigned char userprog_start[], userprog_end[];

#define FS_LBA        400
#define FS_SECTORS    600
#define SB_LBA        FS_LBA
#define INODE_LBA     (FS_LBA + 1)
#define INODE_COUNT   32
#define INODE_SECTORS 4
#define BITMAP_LBA    (FS_LBA + 5)
#define DATA_LBA      (FS_LBA + 6)
#define DATA_BLOCKS   (FS_SECTORS - 6)          /* 594 块 × 512B ≈ 297KB */

struct fs_super {
    char           magic[8];
    unsigned int   version;
    unsigned int   total_sectors;
    unsigned int   inode_lba;
    unsigned int   inode_count;
    unsigned int   bitmap_lba;
    unsigned int   data_lba;
    unsigned int   data_blocks;
    unsigned int   checksum;
    unsigned char  pad[512 - 40];
};

struct fs_inode {
    char           name[32];
    unsigned int   size;
    unsigned int   first_block;     /* 相对 DATA_LBA 的块号 */
    unsigned short blocks;
    unsigned char  used;
    unsigned char  pad[21];
};

static struct block_device *disk;
static struct fs_super      super;
static int                  ready;
static unsigned char        bitmap[512];

static unsigned int sum_super(void) {
    unsigned char *p = (unsigned char *) &super;
    unsigned int i, s = 0;
    for (i = 0; i < 36; i++) s += p[i];   /* magic + 7 个字段（不含 checksum 自己） */
    return s;
}

static int write_sector(unsigned int lba, const void *buf) {
    return blockdev_write(disk, lba, 1, buf);
}
static int read_sector(unsigned int lba, void *buf) {
    return blockdev_read(disk, lba, 1, buf);
}

static int read_inode(int idx, struct fs_inode *in) {
    unsigned char sec[512];
    if (idx < 0 || idx >= INODE_COUNT) return -1;
    if (read_sector(INODE_LBA + idx / 8, sec) != 0) return -1;
    memcpy(in, sec + (idx % 8) * 64, sizeof(*in));
    return 0;
}
static int write_inode(int idx, const struct fs_inode *in) {
    unsigned char sec[512];
    if (idx < 0 || idx >= INODE_COUNT) return -1;
    if (read_sector(INODE_LBA + idx / 8, sec) != 0) return -1;
    memcpy(sec + (idx % 8) * 64, in, sizeof(*in));
    return write_sector(INODE_LBA + idx / 8, sec);
}

static int load_bitmap(void) { return read_sector(BITMAP_LBA, bitmap); }
static int store_bitmap(void) { return write_sector(BITMAP_LBA, bitmap); }
static int bit_used(unsigned int b) { return (bitmap[b / 8] >> (b % 8)) & 1; }
static void bit_set(unsigned int b) { bitmap[b / 8] |= (unsigned char) (1u << (b % 8)); }
static void bit_clear(unsigned int b) { bitmap[b / 8] &= (unsigned char) ~(1u << (b % 8)); }

static int name_equal(const char *a, const char *b) {
    while (*a && *b) { if (*a++ != *b++) return 0; }
    return *a == 0 && *b == 0;
}

static int find_inode(const char *name) {
    int i;
    struct fs_inode in;
    for (i = 0; i < INODE_COUNT; i++) {
        if (read_inode(i, &in) != 0) return -1;
        if (!in.used) continue;
        if (name_equal(in.name, name)) return i;
    }
    return -1;
}

static int free_run(unsigned int count, unsigned int *out) {
    unsigned int i, run = 0, start = 0;
    for (i = 0; i < DATA_BLOCKS; i++) {
        if (!bit_used(i)) {
            if (run == 0) start = i;
            run++;
            if (run == count) { *out = start; return 0; }
        } else {
            run = 0;
        }
    }
    return -1;
}

static void free_blocks(unsigned int first, unsigned int count) {
    unsigned int i;
    for (i = 0; i < count; i++) bit_clear(first + i);
}

int fs_format(void) {
    unsigned char zero[512];
    int i;
    if (!disk) return -1;
    memset(zero, 0, sizeof(zero));
    memset(&super, 0, sizeof(super));
    memcpy(super.magic, FS_MAGIC, 8);
    super.version = 1;
    super.total_sectors = FS_SECTORS;
    super.inode_lba = INODE_LBA;
    super.inode_count = INODE_COUNT;
    super.bitmap_lba = BITMAP_LBA;
    super.data_lba = DATA_LBA;
    super.data_blocks = DATA_BLOCKS;
    super.checksum = 0;
    super.checksum = sum_super();
    if (write_sector(SB_LBA, &super) != 0) return -1;
    for (i = 0; i < INODE_SECTORS; i++)
        if (write_sector(INODE_LBA + i, zero) != 0) return -1;
    if (write_sector(BITMAP_LBA, zero) != 0) return -1;
    memset(bitmap, 0, sizeof(bitmap));
    return 0;
}

int fs_init(void) {
    disk = blockdev_find("ata0");
    if (!disk || !blockdev_writable(disk)) return 0;
    if (read_sector(SB_LBA, &super) != 0) return 0;
    if (memcmp(super.magic, FS_MAGIC, 8) != 0 || super.version != 1 ||
        super.checksum != sum_super() || super.data_blocks != DATA_BLOCKS) {
        serial_write_string("fs: no valid superblock, formatting\n");
        if (fs_format() != 0) return 0;
    }
    if (load_bitmap() != 0) return 0;
    ready = 1;
    serial_write_string("zeroAOS kernel v0.32: fs ready (600 sectors, 32 inodes)\n");
    fs_seed_demo();
    return 1;
}

int fs_ready(void) { return ready; }

/* v0.32：第一次格式化后放几个演示文件，让 shell / App 有内容可用 */
static unsigned char demo_img[4 + 64 * 48 * 3];

static void build_demo_img(void) {
    unsigned int w = 64, h = 48, x, y;
    demo_img[0] = (unsigned char) (w & 0xFF); demo_img[1] = (unsigned char) (w >> 8);
    demo_img[2] = (unsigned char) (h & 0xFF); demo_img[3] = (unsigned char) (h >> 8);
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            unsigned char *p = &demo_img[4 + (y * w + x) * 3];
            int dx = (int) x - 32, dy = (int) y - 20;
            if (dy > 14) {                        /* 地面 */
                p[0] = 18; p[1] = 26; p[2] = 42;
            } else if (dx * dx + dy * dy < 100) {  /* 太阳 */
                p[0] = 255; p[1] = 226; p[2] = 150;
            } else {                               /* 天空渐变 */
                unsigned int t = y * 255 / h;
                p[0] = (unsigned char) (230 - t / 2);
                p[1] = (unsigned char) (140 - t / 3);
                p[2] = (unsigned char) (90 + t / 2);
            }
        }
    }
}

int fs_seed_demo(void) {
    static const char song[] =
        "523 300\n659 300\n784 300\n1047 600\n988 300\n784 300\n659 600\n0 300\n";
    if (!ready) return -1;
    if (fs_exists("hello.bin")) return 0;
    build_demo_img();
    fs_write_file("hello.bin", (const char *) userprog_start, (unsigned int) (userprog_end - userprog_start));
    fs_write_file("demo.img", (const char *) demo_img, sizeof(demo_img));
    fs_write_file("song.txt", song, (unsigned int) (sizeof(song) - 1));
    {
        static const char home[] =
            "<h1>zeroAOS Browser</h1>"
            "<p>This page lives on the zeroAOS filesystem. Edit it from the shell:</p>"
            "<p>write home.html &lt;new html&gt;</p>"
            "<h2>Pages</h2>"
            "<li><a href=\"fs://about.html\">fs://about.html</a> - about this build</li>"
            "<li><a href=\"aos://about\">aos://about</a> - built-in about page</li>"
            "<p>Keys: h home, r reload, j/k scroll, 1-8 follow link.</p>";
        static const char about[] =
            "<h1>About zeroAOS</h1>"
            "<p>zeroAOS v0.32 - a 32-bit x86 bare-metal OS with a desktop, apps, "
            "a small filesystem and an AOS agent layer.</p>"
            "<li><a href=\"fs://home.html\">back to fs://home.html</a></li>";
        fs_write_file("home.html", home, (unsigned int) (sizeof(home) - 1));
        fs_write_file("about.html", about, (unsigned int) (sizeof(about) - 1));
    }
    serial_write_string("fs: seeded demo files (hello.bin, demo.img, song.txt, home.html, about.html)\n");
    return 0;
}

static int name_valid(const char *name) {
    unsigned int n = strlen(name);
    if (n == 0 || n > 31) return 0;
    while (*name) {
        char c = *name++;
        if (c == '/' || c == ' ' || c == '\\') return 0;
    }
    return 1;
}

int fs_list(char *out, unsigned int cap) {
    int i;
    unsigned int pos = 0;
    struct fs_inode in;
    if (!ready || !out || cap == 0) return -1;
    out[0] = 0;
    for (i = 0; i < INODE_COUNT; i++) {
        char num[12]; unsigned int n = 0, v;
        if (read_inode(i, &in) != 0) return -1;
        if (!in.used) continue;
        if (pos + 64 >= cap) break;
        /* name */
        { const char *p = in.name; while (*p && pos < cap - 1) out[pos++] = *p++; }
        if (pos < cap - 1) out[pos++] = ' ';
        v = in.size;
        if (!v) { num[n++] = '0'; }
        else { while (v && n < 11) { num[n++] = (char) ('0' + v % 10); v /= 10; } }
        while (n) { if (pos < cap - 1) out[pos++] = num[--n]; }
        if (pos < cap - 1) out[pos++] = '\n';
    }
    out[pos] = 0;
    return 0;
}

int fs_create(const char *name) {
    int i;
    struct fs_inode in;
    if (!ready || !name_valid(name)) return -1;
    if (find_inode(name) >= 0) return 0;
    for (i = 0; i < INODE_COUNT; i++) {
        if (read_inode(i, &in) != 0) return -1;
        if (!in.used) {
            memset(&in, 0, sizeof(in));
            memcpy(in.name, name, strlen(name) + 1);
            in.used = 1;
            return write_inode(i, &in);
        }
    }
    return -1;
}

int fs_write_file(const char *name, const char *data, unsigned int len) {
    int idx;
    struct fs_inode in;
    unsigned int blocks, first;
    unsigned char sec[512];
    unsigned int i;
    if (!ready || !name_valid(name)) return -1;
    idx = find_inode(name);
    if (idx < 0) { if (fs_create(name) != 0) return -1; idx = find_inode(name); if (idx < 0) return -1; }
    if (read_inode(idx, &in) != 0) return -1;
    if (in.used && in.blocks) free_blocks(in.first_block, in.blocks);
    blocks = (len + 511) / 512;
    if (blocks == 0) { in.size = 0; in.blocks = 0; in.first_block = 0; return write_inode(idx, &in); }
    if (blocks > DATA_BLOCKS) return -1;
    if (free_run(blocks, &first) != 0) return -1;
    for (i = 0; i < blocks; i++) {
        unsigned int off = i * 512;
        unsigned int n = len - off > 512 ? 512 : len - off;
        memset(sec, 0, sizeof(sec));
        memcpy(sec, data + off, n);
        if (write_sector(DATA_LBA + first + i, sec) != 0) return -1;
        bit_set(first + i);
    }
    in.size = len;
    in.first_block = first;
    in.blocks = (unsigned short) blocks;
    in.used = 1;
    if (store_bitmap() != 0) return -1;
    return write_inode(idx, &in);
}

int fs_read_file(const char *name, char *buf, unsigned int cap, unsigned int *out_len) {
    int idx;
    struct fs_inode in;
    unsigned char sec[512];
    unsigned int i, n, pos = 0;
    if (!ready || !buf) return -1;
    idx = find_inode(name);
    if (idx < 0) return -2;
    if (read_inode(idx, &in) != 0) return -1;
    n = in.size < cap ? in.size : cap;
    for (i = 0; i < in.blocks && pos < n; i++) {
        unsigned int take;
        if (read_sector(DATA_LBA + in.first_block + i, sec) != 0) return -1;
        take = n - pos > 512 ? 512 : n - pos;
        memcpy(buf + pos, sec, take);
        pos += take;
    }
    if (out_len) *out_len = pos;
    return 0;
}

int fs_delete(const char *name) {
    int idx;
    struct fs_inode in;
    if (!ready) return -1;
    idx = find_inode(name);
    if (idx < 0) return -1;
    if (read_inode(idx, &in) != 0) return -1;
    if (in.blocks) free_blocks(in.first_block, in.blocks);
    memset(&in, 0, sizeof(in));
    if (store_bitmap() != 0) return -1;
    return write_inode(idx, &in);
}

int fs_exists(const char *name) { return ready ? (find_inode(name) >= 0) : 0; }

int fs_info(char *out, unsigned int cap) {
    unsigned int i, used = 0, files = 0, pos = 0;
    struct fs_inode in;
    if (!ready || !out || cap < 64) return -1;
    for (i = 0; i < DATA_BLOCKS; i++) if (bit_used(i)) used++;
    for (i = 0; i < INODE_COUNT; i++) { if (read_inode((int) i, &in) == 0 && in.used) files++; }
    /* 手写拼接：out 至少 64 字节 */
    { const char *p = "fs: blocks="; while (*p && pos < cap - 1) out[pos++] = *p++; }
    { char t[12]; unsigned int n = 0, v = DATA_BLOCKS;
      while (v) { t[n++] = (char) ('0' + v % 10); v /= 10; }
      while (n && pos < cap - 1) out[pos++] = t[--n]; }
    { const char *p = " used="; while (*p && pos < cap - 1) out[pos++] = *p++; }
    { char t[12]; unsigned int n = 0, v = used;
      if (!v) t[n++] = '0'; else while (v) { t[n++] = (char) ('0' + v % 10); v /= 10; }
      while (n && pos < cap - 1) out[pos++] = t[--n]; }
    { const char *p = " files="; while (*p && pos < cap - 1) out[pos++] = *p++; }
    { char t[12]; unsigned int n = 0, v = files;
      if (!v) t[n++] = '0'; else while (v) { t[n++] = (char) ('0' + v % 10); v /= 10; }
      while (n && pos < cap - 1) out[pos++] = t[--n]; }
    out[pos] = 0;
    return 0;
}
