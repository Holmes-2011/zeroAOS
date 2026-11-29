/* v0.31.1：文件系统命令：ls / cat / write / rm / mkfs / fsinfo */

#include "fscmd.h"
#include "fs.h"
#include "console.h"
#include "kstring.h"

static void copy_word(char *dst, unsigned int cap, const char **src) {
    unsigned int n = 0;
    while (**src == ' ') (*src)++;
    while (**src && **src != ' ' && n + 1 < cap) dst[n++] = *(*src)++;
    dst[n] = 0;
}

void cmd_ls(const char *args) {
    static char out[1024];
    (void) args;
    if (!fs_ready()) { console_write("fs: not ready\n"); return; }
    if (fs_list(out, sizeof(out)) != 0) { console_write("fs: list failed\n"); return; }
    if (!out[0]) console_write("(empty)\n");
    else console_write(out);
}

void cmd_cat(const char *args) {
    static char buf[8192];
    char name[40];
    unsigned int len = 0, i;
    copy_word(name, sizeof(name), &args);
    if (!name[0]) { console_write("usage: cat <file>\n"); return; }
    if (fs_read_file(name, buf, sizeof(buf), &len) != 0) { console_write("cat: no such file: "); console_write(name); console_putc('\n'); return; }
    for (i = 0; i < len; i++) {
        if (buf[i] == '\n') console_putc('\n');
        else if (buf[i] >= 32 && buf[i] < 127) console_putc(buf[i]);
        else console_putc('.');
    }
    if (len && buf[len - 1] != '\n') console_putc('\n');
}

void cmd_write(const char *args) {
    char name[40];
    const char *p = args;
    unsigned int len;
    copy_word(name, sizeof(name), &p);
    if (!name[0]) { console_write("usage: write <file> <text>\n"); return; }
    while (*p == ' ') p++;
    len = strlen(p);
    if (fs_write_file(name, p, len) != 0) { console_write("write: failed\n"); return; }
    console_write("ok: wrote ");
    console_write(name);
    console_putc('\n');
}

void cmd_rm(const char *args) {
    char name[40];
    copy_word(name, sizeof(name), &args);
    if (!name[0]) { console_write("usage: rm <file>\n"); return; }
    if (fs_delete(name) != 0) { console_write("rm: no such file: "); console_write(name); console_putc('\n'); return; }
    console_write("ok: removed ");
    console_write(name);
    console_putc('\n');
}

void cmd_mkfs(const char *args) {
    (void) args;
    if (fs_format() != 0) { console_write("mkfs: failed\n"); return; }
    fs_init();   /* 重新加载超级块/位图，清 ready */
    console_write("ok: filesystem formatted\n");
}

void cmd_fsinfo(const char *args) {
    static char out[128];
    (void) args;
    if (!fs_ready() || fs_info(out, sizeof(out)) != 0) { console_write("fs: not ready\n"); return; }
    console_write(out);
    console_putc('\n');
}
