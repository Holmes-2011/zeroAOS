#include "shell.h"
#include "console.h"
#include "keyboard.h"
#include "pit.h"
#include "boot_info.h"
#include "io.h"
#include "pmm.h"
#include "paging.h"
#include "heap.h"
#include "memtest.h"
#include "cpu.h"
#include "floattest.h"
#include "time.h"
#include "disktest.h"
#include "telemetry.h"
#include "telcmd.h"
#include "toolcmd.h"
#include "os_agent.h"
#include "fs.h"
#include "fscmd.h"
#include "stack.h"
#include "bridge.h"
#include "usermode.h"
#include "sched.h"
#include "idt.h"
#include "gfx.h"
#include "wm.h"
#include "net.h"
#include "netapi.h"
#include "tools.h"
#include "kjson.h"
#include "settings.h"

extern const char *kernel_version_string(void);   /* kernel.c：唯一的版本串来源 */

#define LINE_MAX 69   /* 一行 80 列 = 提示符 "zeroAOS> " 10 列 + 输入 69 列 + 光标 1 列，长命令不会折行 */

struct shell_command {
    const char *name;
    const char *help;
    void (*run)(const char *args);
};

/* ---------------- 各个命令 ---------------- */

static void cmd_help(const char *args);

static void cmd_clear(const char *args) {
    (void) args;
    vga_clear();
}

static void cmd_echo(const char *args) {
    console_write(args);
    console_putc('\n');
}

static void cmd_version(const char *args) {
    (void) args;
    console_write("zeroAOS kernel ");
    console_write(kernel_version_string());
    console_write(" (x86, 32-bit protected mode, higher-half, SSE2, ATA PIO, telemetry, tools, agent bridge, shutdown, user mode, scheduler)\n");
}

static void cmd_uptime(const char *args) {
    unsigned int ms = time_ms();
    (void) args;
    console_write("uptime: ");
    console_write_dec(ms / 1000);
    console_putc('.');
    console_putc((char) ('0' + (ms % 1000) / 100));
    console_putc((char) ('0' + (ms % 100) / 10));
    console_write(" s (clock: ");
    console_write(time_source());
    /* 也列出时钟中断的次数：满负荷时它会比实际时间少（丢中断），可以和上面的时间对比 */
    console_write("; ");
    console_write_dec(pit_ticks());
    console_write(" timer interrupts)\n");
}

static const char *e820_type_name(unsigned int type) {
    switch (type) {
    case 1:  return "usable";
    case 2:  return "reserved";
    case 3:  return "ACPI reclaimable";
    case 4:  return "ACPI NVS";
    case 5:  return "bad memory";
    default: return "unknown";
    }
}

extern char __kernel_end[];   /* link.ld 导出：内核（含 .bss）在内存里的末端 */

static void cmd_mem(const char *args) {
    const struct e820_entry *map = (const struct e820_entry *) P2V(E820_MAP_ADDR);
    unsigned int count = *(const unsigned short *) P2V(E820_COUNT_ADDR), i;
    struct heap_stats hs;
    (void) args;

    console_write("BIOS memory map (E820):\n");
    for (i = 0; i < count && i < E820_MAX; i++) {
        unsigned long long len = (unsigned long long) map[i].len_hi << 32 | map[i].len_lo;
        unsigned long long end = ((unsigned long long) map[i].base_hi << 32 | map[i].base_lo) + len;
        console_write("  ");
        if (map[i].base_hi) {   /* 4GB 以上：32 位的 zeroAOS 用不到，只报大小 */
            console_write("above 4GB, ");
            console_write_dec((unsigned int) (len >> 20));
            console_write(" MB  ");
            console_write(e820_type_name(map[i].type));
            console_write(" (not used by 32-bit zeroAOS)\n");
            continue;
        }
        console_write_hex(map[i].base_lo);
        console_write(" - ");
        console_write_hex(end > 0xFFFFFFFFULL ? 0xFFFFFFFF : (unsigned int) end);
        console_write("  ");
        console_write(e820_type_name(map[i].type));
        console_putc('\n');
    }

    console_write("pages:  ");
    console_write_dec(pmm_free_pages());
    console_write(" free / ");
    console_write_dec(pmm_total_pages());
    console_write(" usable (");
    console_write_dec(pmm_free_pages() * 4);
    console_write(" KB free)\n");

    console_write("kernel: phys ");
    console_write_hex(0x100000);
    console_write(" - ");
    console_write_hex(V2P(__kernel_end));
    console_write(" (virt ");
    console_write_hex(KERNEL_VBASE + 0x100000);
    console_write("), page bitmap up to ");
    console_write_hex(pmm_bitmap_end());
    console_putc('\n');

    console_write("paging: on, physical window ");
    console_write_hex(KERNEL_VBASE);
    console_write(" covers up to ");
    console_write_hex(pmm_max_addr());
    console_write(", ");
    console_write_dec(paging_table_count());
    console_write(" page tables\n");

    console_write("stack:  ");
    console_write_dec(stack_size() / 1024);
    console_write(" KB at ");
    console_write_hex(stack_base());
    console_write(", high-water ");
    console_write_dec(stack_high_water());
    console_write(stack_overflowed() ? " bytes, OVERFLOWED\n" : " bytes\n");

    heap_get_stats(&hs);
    console_write("heap:   ");
    console_write_hex(HEAP_START);
    console_write(", ");
    console_write_dec(hs.mapped / 1024);
    console_write(" KB mapped, ");
    console_write_dec(hs.used);
    console_write(" bytes in use, ");
    console_write_dec(hs.blocks);
    console_write(" blocks\n");
}

static void cmd_memtest(const char *args) {
    (void) args;
    memtest_run();
}

static void cmd_cpu(const char *args) {
    const struct cpu_info *c = cpu_get_info();
    (void) args;
    console_write("vendor: ");
    console_write(c->vendor);
    console_write("\nmodel:  ");
    console_write(c->brand[0] ? c->brand : "(not reported)");
    console_write("\nfeatures:");
    if (c->has_fpu)  console_write(" fpu");
    if (c->has_fxsr) console_write(" fxsr");
    if (c->has_sse)  console_write(" sse");
    if (c->has_sse2) console_write(" sse2");
    if (c->has_sse3) console_write(" sse3");
    if (c->has_tsc)  console_write(c->invariant_tsc ? " tsc(invariant)" : " tsc");
    console_write(c->float_enabled ? "\nfloating point: enabled (x87 + SSE2)\n"
                                   : "\nfloating point: disabled (needs fpu, fxsr, sse, sse2)\n");
    console_write("clock: ");
    if (time_tsc_khz()) {
        console_write("TSC at ");
        console_write_dec(time_tsc_khz() / 1000);
        console_write(" MHz\n");
    } else {
        console_write("counting timer interrupts (no TSC)\n");
    }
}

static void cmd_mathtest(const char *args) {
    (void) args;
    mathtest_run();
}

/* sleep <毫秒>：什么都不做地等一会儿（hlt 省电，期间照常处理中断和采样）。
   键盘输入会在缓冲区里排队——测试用它来验证确认框会丢弃提前敲好的按键 */
static void cmd_sleep(const char *args) {
    unsigned int ms = 0, t0;
    const char *p = args;
    if (!*p) { console_write("usage: sleep <ms>\n"); return; }
    for (; *p; p++) {
        if (*p < '0' || *p > '9') { console_write("usage: sleep <ms>\n"); return; }
        ms = ms * 10 + (unsigned int) (*p - '0');
    }
    t0 = time_ms();
    while (time_ms() - t0 < ms) {
        tel_poll();
        bridge_poll();
        __asm__ __volatile__("cli");
        tel_idle_begin();                 /* v0.13.2：睡着的时间算空闲，metrics 才准 */
        __asm__ __volatile__("sti; hlt");
        tel_idle_end();
    }
}

static void cmd_bench(const char *args) {
    (void) args;
    bench_run();
}

/* 关机：写 ACPI 的 PM1a 控制寄存器（PM1a_CNT）让宿主机断电。
   S5 的规范写法是 SLP_TYP=5（0x1400）| SLP_EN（0x2000）= 0x3400；
   QEMU 的 ACPI 实现只认 SLP_EN 位，所以再补写一次 0x2000。
   真机（或 ACPI 不可用）关不掉时退化成停机，不会假装成功。
   现在没有要保存的东西（无文件系统），所以不做任何清理。 */
extern const unsigned char userprog_start[],  userprog_end[];
extern const unsigned char userfault_start[], userfault_end[];
extern const unsigned char userloop_start[],  userloop_end[];

/* v0.31.1：从文件系统加载 flat binary 到 ring 3 执行 */
static void cmd_exec(const char *args) {
    static unsigned char img[8192];
    char name[40];
    unsigned int len = 0, n = 0;
    int id;
    while (*args == ' ') args++;
    while (*args && *args != ' ' && n + 1 < sizeof(name)) name[n++] = *args++;
    name[n] = 0;
    if (!name[0]) { console_write("usage: exec <file>\n"); return; }
    if (fs_read_file(name, (char *) img, sizeof(img), &len) != 0) {
        console_write("exec: no such file: "); console_write(name); console_putc('\n'); return;
    }
    id = sched_spawn(img, len, name);
    if (id >= 0) {
        console_write("[task ");
        console_write_dec((unsigned int) id);
        console_write("] exec "); console_write(name);
        console_write(" started; type 'jobs' to list\n");
    }
}

static void cmd_run(const char *args) {
    /* v0.17：run 只是创建一个后台任务，立刻回到命令行。
       run         —— 演示程序（很快结束）
       run loop    —— 每 100ms 打一行 tick，共 10 行，用来观察"后台跑 + 命令行照常可用"
       run fault   —— 故意触发缺页，验证只杀掉这个任务 */
    int id;
    if (args[0] == 'l') {
        id = sched_spawn(userloop_start, (unsigned int) (userloop_end - userloop_start), "loop");
    } else if (args[0] == 'f') {
        id = sched_spawn(userfault_start, (unsigned int) (userfault_end - userfault_start), "fault");
    } else {
        id = sched_spawn(userprog_start, (unsigned int) (userprog_end - userprog_start), "hello");
    }
    if (id >= 0) {
        console_write("[task ");
        console_write_dec((unsigned int) id);
        console_write("] started in background; type 'jobs' to list\n");
    }
}

static const char *state_name(int st) {
    switch (st) {
    case ST_READY:   return "ready";
    case ST_RUNNING: return "running";
    case ST_ZOMBIE:  return "zombie";
    default:         return "free";
    }
}

static void cmd_jobs(const char *args) {
    int i, n = 0;
    (void) args;
    sched_reap();
    for (i = 1; i < MAX_TASKS; i++) {
        const struct task *t = sched_task(i);
        if (!t || t->state == ST_FREE) continue;
        console_write("  ");
        console_write_dec((unsigned int) i);
        console_write("  ");
        console_write(t->name);
        console_write(t->state == ST_ZOMBIE
                      ? (t->fault_no ? "  killed: " : "  exited")
                      : "  ");
        if (t->state == ST_ZOMBIE) {
            if (t->fault_no) console_write(exception_message((unsigned int) t->fault_no));
            else console_write_dec((unsigned int) t->exit_code);
        } else {
            console_write(state_name(t->state));
        }
        console_write("\n");
        n++;
    }
    if (!n) console_write("no background tasks\n");
}

static void cmd_kill(const char *args) {
    int id = 0;
    while (*args == ' ') args++;
    if (!*args) { console_write("usage: kill <id>\n"); return; }
    while (*args >= '0' && *args <= '9') { id = id * 10 + (*args - '0'); args++; }
    if (sched_kill(id)) {
        console_write("killed task ");
        console_write_dec((unsigned int) id);
        console_write("\n");
    } else {
        console_write("no such task\n");
    }
}

static void cmd_gfx(const char *args) {
    (void) args;
    gfx_demo();
}

static int streq_n(const char *a, const char *b, int n) {
    int i;
    for (i = 0; i < n; i++) if (a[i] != b[i]) return 0;
    return a[n] == 0 || a[n] == ' ';
}

static void cmd_api(const char *args) {
    char resp[1400];
    int n;
    if (!*args) {
        console_write("api: 直接输入一条 JSON 请求，例如\n");
        console_write("  api {\"cmd\":\"status\"}\n");
        console_write("  api {\"cmd\":\"tools\"}\n");
        console_write("  api {\"cmd\":\"call\",\"name\":\"get_uptime\",\"args\":\"\"}\n");
        console_write("网络入口: udp://10.0.2.15:7000\n");
        return;
    }
    if (*args != '{') {                    /* 简写：api status / tools / call <name> [args] */
        char req[400];
        struct tool_out o;
        const char *a = args;
        tout_init(&o, req, sizeof(req));
        if (streq_n(a, "status", 6)) {
            tout_str(&o, "{\"cmd\":\"status\"}");
        } else if (streq_n(a, "tools", 5)) {
            tout_str(&o, "{\"cmd\":\"tools\"}");
        } else if (streq_n(a, "call", 4)) {
            const char *name;
            a += 4; while (*a == ' ') a++;
            name = a;
            while (*a && *a != ' ') a++;
            tout_str(&o, "{\"cmd\":\"call\",\"name\":");
            kjson_put_str(&o, name);
            tout_str(&o, ",\"args\":");
            kjson_put_str(&o, *a ? a + 1 : "");
            tout_str(&o, "}");
        } else {
            console_write("api: unknown command (status / tools / call <name> [args])\n");
            return;
        }
        args = req;
    }
    n = netapi_exec(args, resp, sizeof(resp));
    if (n > 0) { console_write(resp); console_write("\n"); }
    else console_write("api: empty response\n");
}

static void cmd_net(const char *args) {
    (void) args;
    net_info();
}

static void cmd_ping(const char *args) {
    unsigned int ip, rtt;
    if (!*args) { console_write("usage: ping <a.b.c.d>\n"); return; }
    if (!net_parse_ip(args, &ip)) { console_write("bad ip\n"); return; }
    if (net_ping(ip, &rtt)) {
        console_write("reply from ");
        console_write(args);
        console_write(": time=");
        console_write_dec(rtt);
        console_write(" ms\n");
    } else {
        console_write("no reply\n");
    }
}

static void cmd_dns(const char *args) {
    unsigned int ip;
    if (!*args) { console_write("usage: dns <name>\n"); return; }
    if (net_dns(args, &ip)) {
        console_write(args);
        console_write(" -> ");
        console_write_dec((ip >> 24) & 0xFF); console_write(".");
        console_write_dec((ip >> 16) & 0xFF); console_write(".");
        console_write_dec((ip >> 8) & 0xFF); console_write(".");
        console_write_dec(ip & 0xFF); console_write("\n");
    } else {
        console_write("dns: no answer\n");
    }
}

static void cmd_desktop(const char *args) {
    (void) args;
    wm_run(0);                    /* 从命令行进：ESC 可以退回命令行 */
}

static void cmd_wminfo(const char *args) {
    (void) args;
    wm_info();
}

void machine_poweroff(void) {
    console_write("\npowering off...\n");
    console_write("zeroAOS: shutdown requested, writing ACPI PM1a_CNT\n");
    /* 两种机器的 ACPI 实现不一样：规范 16 位写 S5 + SLP_EN；pc 的 PM1a_CNT 只认字节写 */
    outw(0x604, 0x3400);
    outb(0x604, 0x00);
    outb(0x605, 0x20);
    outw(0x604, 0x2000);
    console_write("zeroAOS: ACPI power off not available; halted\n");
    for (;;) __asm__ __volatile__("cli; hlt");
}

static void cmd_shutdown(const char *args) {
    (void) args;
    machine_poweroff();
}

/* ---------------- v0.31.1：settings 命令 ----------------
   settings                          列出所有设置
   settings get <key>                看一个键
   settings set <key> <value>        改一个键（名字或序号都行：ocean / 1）
   settings reset                    全部恢复默认
   桌面里的「设置」app 调的是同一组 settings_set / settings_get，改完立即生效。 */

static int settings_word_eq(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == '\0' && *b == '\0';
}

static int settings_take(const char **pp, char *buf, int cap) {
    const char *p = *pp;
    int n = 0;
    while (*p == ' ') p++;
    if (!*p) { *pp = p; return 0; }
    while (*p && *p != ' ') {
        if (n < cap - 1) buf[n++] = *p;
        p++;
    }
    buf[n] = '\0';
    *pp = p;
    return 1;
}

static void settings_keys_hint(void) {
    int k;
    console_write("keys: ");
    for (k = 0; k < SET_KEY_COUNT; k++) {
        if (k) console_write(", ");
        console_write(settings_name((enum settings_key) k));
    }
    console_putc('\n');
}

static void settings_usage(void) {
    console_write("usage: settings | settings get <key> | settings set <key> <value> | settings reset\n");
    settings_keys_hint();
}

static void cmd_settings(const char *args) {
    char w1[16], w2[16], w3[16];
    const char *p = args;
    enum settings_key k;
    int v;

    if (!settings_take(&p, w1, sizeof(w1))) {     /* 光敲 settings：打印全部 */
        settings_print();
        return;
    }

    if (settings_word_eq(w1, "get")) {
        if (!settings_take(&p, w2, sizeof(w2))) {
            console_write("settings: which key?\n");
            settings_keys_hint();
            return;
        }
        if (settings_parse(w2, &k) != 0) {
            console_write("settings: unknown key '");
            console_write(w2);
            console_write("'\n");
            settings_keys_hint();
            return;
        }
        settings_print_line(k);
        return;
    }

    if (settings_word_eq(w1, "set")) {
        if (!settings_take(&p, w2, sizeof(w2)) || !settings_take(&p, w3, sizeof(w3))) {
            settings_usage();
            return;
        }
        if (settings_parse(w2, &k) != 0) {
            console_write("settings: unknown key '");
            console_write(w2);
            console_write("'\n");
            settings_keys_hint();
            return;
        }
        if (settings_parse_value(k, w3, &v) != 0) {
            int i, n = settings_value_count(k);
            console_write("settings: bad value '");
            console_write(w3);
            console_write("' for ");
            console_write(settings_name(k));
            console_write(" (");
            for (i = 0; i < n; i++) {
                if (i) console_write("|");
                console_write(settings_value_name(k, i));
            }
            console_write(")\n");
            return;
        }
        settings_set(k, v);
        console_write("settings: ");
        console_write(settings_name(k));
        console_write(" = ");
        console_write(settings_value_name(k, v));
        console_putc('\n');
        return;
    }

    if (settings_word_eq(w1, "reset")) {
        int n = settings_reset();
        console_write("settings: reset ");
        console_write_dec((unsigned int) n);
        console_write(" key(s) to defaults\n");
        return;
    }

    console_write("settings: unknown subcommand '");
    console_write(w1);
    console_write("'\n");
    settings_usage();
}

/* v0.31.1：aos —— 把操作系统当 Agent 用：汇报硬件 / 资源优化判断 / 策略 */
static void cmd_aos(const char *args) {
    static char out[768];
    const char *cmd = (args && *args) ? args : "report";
    int r = os_agent_directive(cmd, out, sizeof(out));
    if (r != 0) {
        console_write("usage: aos [report|optimize|policy]\n");
        return;
    }
    console_write(out);
    console_putc('\n');
}

static const struct shell_command commands[] = {
    { "help",    "list commands",                    cmd_help },
    { "clear",   "clear the screen",                 cmd_clear },
    { "echo",    "print the rest of the line",       cmd_echo },
    { "uptime",  "time since boot",                  cmd_uptime },
    { "sleep",   "sleep <ms>: wait (keys typed meanwhile are queued)", cmd_sleep },
    { "mem",     "memory map, free pages, heap",     cmd_mem },
    { "memtest", "self-test pages, paging and heap", cmd_memtest },
    { "cpu",     "processor model and features",     cmd_cpu },
    { "mathtest","self-test floating point and math",cmd_mathtest },
    { "bench",   "measure matrix speed, estimate LLM speed", cmd_bench },
    { "disks",   "list disks",                       cmd_disks },
    { "diskread","diskread <disk> <sector>: show a sector", cmd_diskread },
    { "diskcheck","diskcheck <disk> <first> <count>: verify test pattern", cmd_diskcheck },
    { "diskbench","diskbench <disk> <MB>: measure read speed", cmd_diskbench },
    { "metrics", "counters, rates and CPU load (last 1 s)", cmd_metrics },
    { "events",  "recent notable events",            cmd_events },
    { "telstream","telstream on|off: one sample per line on COM1", cmd_telstream },
    { "tools",   "list tools and their permission levels", cmd_tools },
    { "tool",    "tool <name> [args]: call a tool through the permission layer", cmd_tool },
    { "devmode", "devmode on|off: developer mode (unlocks system-level tools)", cmd_devmode },
    { "settings","settings [get <key>|set <key> <value>|reset]: system settings", cmd_settings },
    { "audit",   "audit log of tool calls",           cmd_audit },
    { "aos",     "AOS: OS-as-Agent report / optimize / policy",        cmd_aos },
    { "ls",      "list files",                        cmd_ls },
    { "cat",     "cat <file>: print file content",    cmd_cat },
    { "write",   "write <file> <text>: create/overwrite a file", cmd_write },
    { "rm",      "rm <file>: delete a file",          cmd_rm },
    { "mkfs",    "format the filesystem (LBA 400)",   cmd_mkfs },
    { "fsinfo",  "filesystem blocks / files",         cmd_fsinfo },
    { "agent",   "AOS agent service: layers/clients/count; agent call <tool> [args]", cmd_agent },
    { "gfx",     "draw the framebuffer demo (gradient / rects / circles)", cmd_gfx },
    { "net",     "show network interface",                          cmd_net },
    { "api",     "api [json]: run an API request locally, or show usage", cmd_api },
    { "ping",    "ping <a.b.c.d>",                                  cmd_ping },
    { "dns",     "dns <name>: resolve an A record",                 cmd_dns },
    { "desktop", "enter the desktop (mouse + windows); ESC returns",    cmd_desktop },
    { "wminfo",  "print window positions and focus (for tests)",         cmd_wminfo },
    { "run",     "run [loop|fault]: start a ring 3 task in the background", cmd_run },
    { "exec",    "exec <file>: run a flat binary from the filesystem (ring 3)", cmd_exec },
    { "jobs",    "list background tasks",                            cmd_jobs },
    { "kill",    "kill <id>: stop a background task",                cmd_kill },
    { "shutdown","power off the machine (ACPI S5; falls back to halt)", cmd_shutdown },
    { "version", "kernel version",                   cmd_version },
};
#define NUM_COMMANDS ((int) (sizeof(commands) / sizeof(commands[0])))

static void cmd_help(const char *args) {
    int i;
    (void) args;
    for (i = 0; i < NUM_COMMANDS; i++) {
        const char *p = commands[i].name;
        int len = 0;
        console_write("  ");
        console_write(p);
        while (p[len]) len++;
        while (len++ < 10) console_putc(' ');   /* 名字补齐到 10 列，说明对齐 */
        console_write(commands[i].help);
        console_putc('\n');
    }
}

/* ---------------- 解析 + 执行 ---------------- */

/* 比较命令名：name 必须和 line 开头的那个词完全一样（不能只是前缀） */
static int word_equals(const char *word, int word_len, const char *name) {
    int i;
    for (i = 0; i < word_len; i++) {
        if (name[i] != word[i]) return 0;
    }
    return name[word_len] == '\0';
}

static void execute(const char *line) {
    const char *word, *args;
    int word_len = 0, i;

    while (*line == ' ') line++;
    if (*line == '\0') return;                 /* 空行：什么都不做 */

    word = line;
    while (word[word_len] && word[word_len] != ' ') word_len++;
    args = word + word_len;
    while (*args == ' ') args++;

    for (i = 0; i < NUM_COMMANDS; i++) {
        if (word_equals(word, word_len, commands[i].name)) {
            commands[i].run(args);
            return;
        }
    }

    console_set_color(VGA_LIGHT_RED);
    console_write("unknown command: ");
    for (i = 0; i < word_len; i++) console_putc(word[i]);
    console_set_color(VGA_LIGHT_GREY);
    console_write(" (type 'help')\n");
}

void shell_prompt(void) {
    console_set_color(VGA_LIGHT_GREEN);
    console_write("zeroAOS> ");
    console_set_color(VGA_LIGHT_GREY);
}

/* 等下一个字符。关中断后再检查缓冲区：如果检查完、hlt 之前恰好来了中断，
   CPU 就会带着"已经有字符"的状态睡下去，要等下一次中断才醒。
   "sti; hlt" 连在一起没有这个问题：sti 之后的那一条指令执行完才会响应中断 */
/* v0.12：每次醒来先处理感知层的新采样（主循环上下文）；
   hlt 前后记 CPU 空闲时间 */
static int wait_char(int at_line_start) {
    while (1) {
        int c;
        /* v0.13.2：只在"这一行还没敲任何字"的时候处理采样。采样可能往串口写遥测行，
           敲到一半时写会把回显的半行命令切成两段（机器读的那一行本身是完整的，
           但人看着乱，测试脚本数提示符也会错）。敲字期间的采样攒在环里，回车后一并处理 */
        os_agent_tick();
        if (at_line_start) { tel_poll(); bridge_poll(); }   /* v0.14：串口来的协议行也在这里处理 */
        __asm__ __volatile__("cli");
        c = keyboard_getchar();
        if (c >= 0) {
            __asm__ __volatile__("sti");
            return c;
        }
        tel_idle_begin();
        __asm__ __volatile__("sti");
        if (!sched_idle()) {
            __asm__ __volatile__("hlt");     /* 没有后台任务：正常休眠等键盘 */
        }
        tel_idle_end();
    }
}

void shell_run(void) {
    char line[LINE_MAX + 1];
    int len = 0;

    shell_prompt();
    while (1) {
        int c = wait_char(len == 0);

        if (c == '\n') {
            console_putc('\n');
            line[len] = '\0';
            execute(line);
            len = 0;
            shell_prompt();
        } else if (c == '\b') {
            if (len > 0) {
                len--;
                console_write("\b \b");   /* 退一格、用空格盖掉、再退一格 */
            }
        } else if (c >= ' ' && c <= '~' && len < LINE_MAX) {
            line[len++] = (char) c;
            console_putc((char) c);
        }
    }
}

/* v0.24：图形终端执行一行。和 shell_run 里的路径完全一致。 */
void shell_exec_line(const char *line) {
    execute(line);
}
