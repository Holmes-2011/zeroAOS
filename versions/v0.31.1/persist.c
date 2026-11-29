/* v0.31.1：启动盘上的持久化扇区（设置 + 图标位置；v2 布局支持 4 个图标）。 */

#include "persist.h"
#include "blockdev.h"
#include "kstring.h"
#include "serial.h"
#include "settings.h"

#define PERSIST_MAGIC   "zeroAOS1"      /* 正好 8 字节 */
#define PERSIST_VERSION 2

struct persist_blob {
    char           magic[8];
    unsigned int   version;
    unsigned int   reserved;
    unsigned int   checksum;            /* offset 20 之后所有字节的和（不用 crc，够用） */
    unsigned int   settings[SET_KEY_COUNT];
    int            icon_x[PERSIST_ICONS];
    int            icon_y[PERSIST_ICONS];
    unsigned char  pad[PERSIST_SECTOR - 20 - SET_KEY_COUNT * 4 - PERSIST_ICONS * 4 * 2];
};

static struct persist_blob blob;
static int ready;
static int loaded;
static int cur_icon_x[PERSIST_ICONS];
static int cur_icon_y[PERSIST_ICONS];

static unsigned int calc_checksum(void) {
    const unsigned char *p = (const unsigned char *) &blob;
    unsigned int i, sum = 0;
    for (i = 20; i < PERSIST_SECTOR; i++) sum += p[i];   /* 跳过 magic/version/reserved/checksum 本身 */
    return sum;
}

static void write_log(const char *s) { serial_write_string(s); }

void persist_init(void) {
    struct block_device *d;
    int k;

    ready = 0;
    loaded = 0;
    for (k = 0; k < PERSIST_ICONS; k++) { cur_icon_x[k] = -1; cur_icon_y[k] = -1; }

    d = blockdev_find("ata0");
    if (!d || !blockdev_writable(d)) {
        write_log("zeroAOS kernel v0.31.1: persist: no writable boot disk, settings stay in RAM\n");
        return;
    }
    ready = 1;

    memset(&blob, 0, sizeof(blob));
    if (blockdev_read(d, PERSIST_LBA, 1, &blob) != 0) {
        write_log("zeroAOS kernel v0.31.1: persist: cannot read saved state\n");
        return;
    }
    if (memcmp(blob.magic, PERSIST_MAGIC, 8) != 0 || blob.version != PERSIST_VERSION ||
        blob.checksum != calc_checksum()) {
        write_log("zeroAOS kernel v0.31.1: persist: no saved state (first boot)\n");
        return;
    }

    for (k = 0; k < SET_KEY_COUNT; k++)
        settings_restore((enum settings_key) k, (int) blob.settings[k]);
    for (k = 0; k < PERSIST_ICONS; k++) {
        cur_icon_x[k] = blob.icon_x[k];
        cur_icon_y[k] = blob.icon_y[k];
    }
    loaded = 1;
    write_log("zeroAOS kernel v0.31.1: persist: loaded settings + icon positions from disk\n");
}

int persist_ready(void) { return ready; }
int persist_loaded(void) { return loaded; }

int persist_icon_x(int i) { return (i >= 0 && i < PERSIST_ICONS) ? cur_icon_x[i] : -1; }
int persist_icon_y(int i) { return (i >= 0 && i < PERSIST_ICONS) ? cur_icon_y[i] : -1; }

void persist_set_icon(int i, int x, int y) {
    if (i < 0 || i >= PERSIST_ICONS) return;
    cur_icon_x[i] = x;
    cur_icon_y[i] = y;
}

void persist_save(void) {
    struct block_device *d;
    int k;

    if (!ready) return;
    d = blockdev_find("ata0");
    if (!d) return;

    memset(&blob, 0, sizeof(blob));
    memcpy(blob.magic, PERSIST_MAGIC, 8);
    blob.version = PERSIST_VERSION;
    blob.reserved = 0;
    for (k = 0; k < SET_KEY_COUNT; k++) blob.settings[k] = (unsigned int) settings_get((enum settings_key) k);
    for (k = 0; k < PERSIST_ICONS; k++) {
        blob.icon_x[k] = cur_icon_x[k];
        blob.icon_y[k] = cur_icon_y[k];
    }
    blob.checksum = calc_checksum();
    blockdev_write(d, PERSIST_LBA, 1, &blob);
}
