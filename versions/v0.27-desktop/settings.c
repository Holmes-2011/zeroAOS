/* 系统设置（v0.25）：一张小的键值表 + 校验 + 事件。

   这一版没有文件系统，设置只活在内存里：重启回默认。
   等文件系统（审计日志落盘）那一版，把 serialize / restore 接到这里的
   settings_get / settings_set 上就行，上层（终端 / 设置 app / 工具）不用动。 */

#include "settings.h"
#include "telemetry.h"
#include "console.h"
#include "kstring.h"
#include "persist.h"

struct setting_def {
    const char *key;                                  /* 命令行 / 工具里用的名字 */
    const char *desc;                                 /* 一句话说明 */
    const char *values[8];                            /* 可选值名字，以 0 结尾 */
    int         def;                                  /* 默认值 */
};

static const struct setting_def defs[SET_KEY_COUNT] = {
    { "bg",        "desktop background theme",        { "dark", "ocean", "sunset", 0 },            0 },
    { "accent",    "accent color (title bars / taskbar)", { "blue", "green", "purple", "orange", 0 }, 0 },
    { "term_fg",   "terminal text color",             { "white", "green", "amber", 0 },            0 },
    { "shadow",    "window shadows",                  { "off", "on", 0 },                          1 },
    { "grid",      "background grid",                 { "off", "on", 0 },                          1 },
    { "idle_exit", "return to shell after 60 s idle", { "off", "on", 0 },                          1 },
    { "telstream", "telemetry stream on COM1",        { "off", "on", 0 },                          0 },
    { "api",       "kernel UDP API (10.0.2.15:7000)", { "off", "on", 0 },                          1 },
    { "widget_clock", "desktop clock widget",         { "off", "on", 0 },                          1 },
    { "clock_24h", "clock uses 24-hour format",       { "off", "on", 0 },                          1 },
    { "clock_tz", "clock time zone",                  { "UTC", "UTC+1", "UTC+3", "UTC+5:30", "UTC+8", "UTC-5", "UTC-8", 0 }, 0 },
    { "widget_stats", "desktop system stats widget",  { "off", "on", 0 },                          0 },
};

static int vals[SET_KEY_COUNT];
static unsigned int changes;

static int streq(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

void settings_init(void) {
    int k;
    for (k = 0; k < SET_KEY_COUNT; k++) vals[k] = defs[k].def;
    changes = 0;
}

int settings_get(enum settings_key k) {
    return (k >= 0 && k < SET_KEY_COUNT) ? vals[k] : 0;
}

int settings_get_default(enum settings_key k) {
    return (k >= 0 && k < SET_KEY_COUNT) ? defs[k].def : 0;
}

int settings_value_count(enum settings_key k) {
    int n = 0;
    if (k < 0 || k >= SET_KEY_COUNT) return 0;
    while (defs[k].values[n]) n++;
    return n;
}

const char *settings_name(enum settings_key k) {
    return (k >= 0 && k < SET_KEY_COUNT) ? defs[k].key : "?";
}

const char *settings_desc(enum settings_key k) {
    return (k >= 0 && k < SET_KEY_COUNT) ? defs[k].desc : "?";
}

const char *settings_value_name(enum settings_key k, int v) {
    if (k < 0 || k >= SET_KEY_COUNT) return "?";
    if (v < 0 || v >= settings_value_count(k)) return "?";
    return defs[k].values[v];
}

int settings_parse(const char *key_text, enum settings_key *out) {
    int k;
    if (!key_text) return -1;
    for (k = 0; k < SET_KEY_COUNT; k++) {
        if (streq(key_text, defs[k].key)) { *out = (enum settings_key) k; return 0; }
    }
    return -1;
}

int settings_parse_value(enum settings_key k, const char *text, int *out) {
    int n, v;
    if (k < 0 || k >= SET_KEY_COUNT || !text) return -1;

    /* 先试名字，再试序号（"0" / "1" / "2"） */
    n = settings_value_count(k);
    for (v = 0; v < n; v++) {
        if (streq(text, defs[k].values[v])) { *out = v; return 0; }
    }
    if (text[0] >= '0' && text[0] <= '9' && text[1] == '\0') {
        v = text[0] - '0';
        if (v < n) { *out = v; return 0; }
    }
    return -1;
}

/* 有些设置不只是"画的时候读"：遥测流要真的开关，API 开关由 netapi_exec 自己查 */
static void apply_side_effect(enum settings_key k, int v) {
    if (k == SET_TELSTREAM) tel_stream(v);
}

int settings_set(enum settings_key k, int v) {
    if (k < 0 || k >= SET_KEY_COUNT) return 0;
    if (v < 0 || v >= settings_value_count(k)) return 0;
    if (vals[k] == v) return 1;                       /* 值没变：算成功，但不记事件 */
    vals[k] = v;
    changes++;
    /* 事件里 a = 键序号 << 8 | 新值，方便以后回放 */
    tel_event(EV_SETTINGS, (unsigned int) ((k << 8) | v));
    apply_side_effect(k, v);
    if (persist_ready()) persist_save();      /* v0.26：改完立即落盘 */
    return 1;
}

int settings_restore(enum settings_key k, int v) {
    if (k < 0 || k >= SET_KEY_COUNT) return 0;
    if (v < 0 || v >= settings_value_count(k)) return 0;
    vals[k] = v;
    apply_side_effect(k, v);
    return 1;
}

int settings_reset(void) {
    int k, n = 0;
    for (k = 0; k < SET_KEY_COUNT; k++) {
        if (vals[k] != defs[k].def) {
            vals[k] = defs[k].def;
            apply_side_effect((enum settings_key) k, vals[k]);
            n++;
        }
    }
    if (n) {
        changes++;
        tel_event(EV_SETTINGS, 0xFFFF);               /* 0xFFFF = 全部恢复默认 */
        if (persist_ready()) persist_save();          /* v0.26：恢复默认也落盘 */
    }
    return n;
}

unsigned int settings_changes(void) {
    return changes;
}

/* ---- 打印 ---- */

static void pad_to(const char *s, int width, char fill) {
    int n = 0;
    console_write(s);
    while (s[n]) n++;
    while (n++ < width) console_putc(fill);
}

void settings_print_line(enum settings_key k) {
    int i, n = settings_value_count(k);
    console_write("  ");
    pad_to(settings_name(k), 10, ' ');
    console_write("= ");
    pad_to(settings_value_name(k, settings_get(k)), 7, ' ');
    console_write("[");
    for (i = 0; i < n; i++) {
        if (i) console_write("|");
        console_write(settings_value_name(k, i));
    }
    console_write("]  ");
    console_write(settings_desc(k));
    console_putc('\n');
}

void settings_print(void) {
    int k;
    console_write("settings: ");
    console_write_dec(SET_KEY_COUNT);
    console_write(" keys, saved to boot disk (LBA 1000)\n");
    for (k = 0; k < SET_KEY_COUNT; k++) settings_print_line((enum settings_key) k);
}
