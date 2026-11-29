#include "netapi.h"
#include "settings.h"
#include "net.h"
#include "kjson.h"
#include "tools.h"
#include "kstring.h"
#include "time.h"

#define API_RESP_MAX 1400

static int streq(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

static void put_level(struct tool_out *o, enum tool_level l) {
    kjson_put_str(o, tool_level_name(l));
}

/* 本地执行一条 API 请求，把响应写进 resp（含结尾 0），返回长度。
   UDP 入口和终端 `api` 命令共用这一条路径。 */
int netapi_exec(const char *req, char *resp, unsigned int cap) {
    if (!settings_get(SET_API)) {
        /* 设置里关掉 API：内核 UDP 入口和终端 `api` 命令都拒绝 */
        if (cap > 40) {
            static const char off[] = "{\"ok\":0,\"error\":\"api_disabled\"}";
            unsigned int i;
            for (i = 0; i < sizeof(off) - 1 && i + 1 < cap; i++) resp[i] = off[i];
            resp[i] = 0;
            return (int) i;
        }
        resp[0] = 0;
        return 0;
    }
    char buf[900];
    char out[TOOL_OUT_MAX];
    struct kjson j;
    struct tool_out o;
    const char *cmd;
    unsigned int n;

    if (cap < 32) return 0;
    n = (unsigned int) strlen(req);
    if (n >= sizeof(buf)) n = sizeof(buf) - 1;
    memcpy(buf, req, n);
    buf[n] = 0;

    tout_init(&o, resp, cap);
    if (kjson_parse(buf, &j) != 0) {
        tout_str(&o, "{\"ok\":0,\"error\":\"bad_json\"}");
        return (int) o.len;
    }

    cmd = kjson_str(&j, "cmd");
    if (!cmd) cmd = "status";

    if (streq(cmd, "status")) {
        tout_str(&o, "{\"ok\":1,\"kernel\":\"v0.31.1\",\"uptime_ms\":");
        tout_dec(&o, time_ms());
        tout_str(&o, ",\"devmode\":");
        tout_dec(&o, (unsigned int) tools_devmode());
        tout_str(&o, ",\"tools\":");
        tout_dec(&o, (unsigned int) tools_count());
        tout_str(&o, ",\"api\":\"udp\",\"port\":");
        tout_dec(&o, NETAPI_PORT);
    } else if (streq(cmd, "tools")) {
        int i;
        tout_str(&o, "{\"ok\":1,\"tools\":[");
        for (i = 0; i < tools_count(); i++) {
            const struct tool *t = tools_get(i);
            if (i) tout_str(&o, ",");
            tout_str(&o, "{\"name\":");
            kjson_put_str(&o, t->name);
            tout_str(&o, ",\"level\":");
            put_level(&o, t->level);
            tout_str(&o, ",\"description\":");
            kjson_put_str(&o, t->description);
            tout_str(&o, "}");
        }
        tout_str(&o, "]");
    } else if (streq(cmd, "call")) {
        const char *name = kjson_str(&j, "name");
        const char *args = kjson_str(&j, "args");
        enum tool_outcome outcome;
        if (!name) {
            tout_str(&o, "{\"ok\":0,\"error\":\"missing_name\"");
        } else {
            outcome = tools_invoke(name, args ? args : "", "api", out);
            tout_str(&o, outcome == TOOL_OK ? "{\"ok\":1" : "{\"ok\":0");
            tout_str(&o, ",\"outcome\":");
            kjson_put_str(&o, tool_outcome_name(outcome));
            tout_str(&o, ",\"output\":");
            kjson_put_str(&o, out);
        }
    } else {
        tout_str(&o, "{\"ok\":0,\"error\":\"unknown_cmd\"");
    }
    tout_str(&o, "}");
    return (int) o.len;
}

void netapi_handle(unsigned int src_ip, unsigned int src_port,
                   const unsigned char *data, unsigned int len) {
    char req[900];
    char resp[API_RESP_MAX];
    int n;

    if (len >= sizeof(req) || len == 0) return;
    memcpy(req, data, len);
    req[len] = 0;

    n = netapi_exec(req, resp, sizeof(resp));
    if (n > 0) net_udp_send(src_ip, NETAPI_PORT, src_port, resp, (unsigned int) n);
}
