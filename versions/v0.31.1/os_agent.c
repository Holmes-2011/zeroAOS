/* v0.31.1：OS Agent 实现 —— 操作系统作为第二层 Agent，回答硬件信息、做资源优化判断。 */

#include "os_agent.h"
#include "tools.h"        /* tool_out */
#include "heap.h"
#include "pmm.h"
#include "time.h"
#include "blockdev.h"
#include "kstring.h"

#define OA_PERIOD_MS   1000   /* 决策周期 */
#define OA_LOW_PAGES   256    /* 空闲页低于这个值 = 内存压力（约 1 MB） */
#define OA_HEAP_HIGH   80     /* 堆使用率超过这个百分比 = 碎片/压力 */

static unsigned int last_tick_ms;
static unsigned int decisions;
static char         last_advice[64];

static int starts(const char *s, const char *p) {
    while (*p) { if (*s++ != *p++) return 0; }
    return 1;
}

static void copy_bounded(char *dst, const char *src, unsigned int cap) {
    unsigned int i = 0;
    if (!cap) return;
    while (i + 1 < cap && src[i]) { dst[i] = src[i]; i++; }
    dst[i] = 0;
}

void os_agent_init(void) {
    last_tick_ms = 0;
    decisions = 0;
    last_advice[0] = 0;
}

static int write_report(char *out, unsigned int cap) {
    struct tool_out o;
    struct heap_stats hs;

    heap_get_stats(&hs);
    tout_init(&o, out, cap);
    tout_str(&o, "os_agent report: uptime_ms="); tout_dec(&o, time_ms());
    tout_str(&o, " free_pages=");  tout_dec(&o, pmm_free_pages());
    tout_str(&o, " total_pages="); tout_dec(&o, pmm_total_pages());
    tout_str(&o, " heap_used=");   tout_dec(&o, hs.used);
    tout_str(&o, " heap_mapped="); tout_dec(&o, hs.mapped);
    tout_str(&o, " disks=");       tout_dec(&o, (unsigned int) blockdev_count());
    return 0;
}

static int write_optimize(char *out, unsigned int cap) {
    struct tool_out o;
    struct heap_stats hs;
    unsigned int used_pct = 0;
    unsigned int pages = pmm_free_pages();
    const char *advice;

    heap_get_stats(&hs);
    if (hs.mapped) used_pct = hs.used * 100 / hs.mapped;

    tout_init(&o, out, cap);
    tout_str(&o, "os_agent optimize: free_pages="); tout_dec(&o, pages);
    tout_str(&o, " heap_used_pct="); tout_dec(&o, used_pct);

    if (pages < OA_LOW_PAGES) {
        advice = " advice=memory_pressure:close_windows_or_tasks";
    } else if (used_pct > OA_HEAP_HIGH) {
        advice = " advice=heap_fragmentation:run_heap_check";
    } else {
        advice = " advice=none";
    }
    tout_str(&o, advice);
    copy_bounded(last_advice, advice, sizeof(last_advice));
    return 0;
}

static int write_policy(char *out, unsigned int cap) {
    struct tool_out o;
    tout_init(&o, out, cap);
    tout_str(&o, "os_agent policy: low_pages<"); tout_dec(&o, OA_LOW_PAGES);
    tout_str(&o, " heap_high_pct>"); tout_dec(&o, OA_HEAP_HIGH);
    tout_str(&o, " period_ms="); tout_dec(&o, OA_PERIOD_MS);
    return 0;
}

int os_agent_directive(const char *cmd, char *out, unsigned int cap) {
    while (cmd && *cmd == ' ') cmd++;
    if (!out || !cap) return -1;
    out[0] = 0;
    if (!cmd || !cmd[0] || starts(cmd, "report") || starts(cmd, "status"))
        return write_report(out, cap);
    if (starts(cmd, "optimize")) return write_optimize(out, cap);
    if (starts(cmd, "policy")) return write_policy(out, cap);
    tout_init((struct tool_out *) 0, out, cap);
    out[0] = 0;
    return -2;
}

void os_agent_tick(void) {
    unsigned int now = time_ms();
    unsigned int pages;
    struct heap_stats hs;
    unsigned int used_pct = 0;

    if (now - last_tick_ms < OA_PERIOD_MS) return;
    last_tick_ms = now;
    pages = pmm_free_pages();
    heap_get_stats(&hs);
    if (hs.mapped) used_pct = hs.used * 100 / hs.mapped;
    if (pages < OA_LOW_PAGES || used_pct > OA_HEAP_HIGH) {
        decisions++;
        copy_bounded(last_advice, pages < OA_LOW_PAGES ? "memory pressure" : "heap pressure",
                     sizeof(last_advice));
    }
}

unsigned int os_agent_decisions(void) { return decisions; }
