/* v0.31.1：Agent 服务层实现（应用 / 用户 ⇄ Agent ⇄ 工具层）。 */

#include "agent_service.h"
#include "tools.h"

struct agent_client {
    const char  *name;
    unsigned int requests;
};

static struct agent_client clients[AGENT_MAX_CLIENTS];
static int          n_clients;
static unsigned int total_requests;

void agent_service_init(void) {
    n_clients = 0;
    total_requests = 0;
}

int agent_register_app(const char *name) {
    if (!name || n_clients >= AGENT_MAX_CLIENTS) return -1;
    clients[n_clients].name = name;
    clients[n_clients].requests = 0;
    return n_clients++;
}

int agent_request(int app_id, const char *tool, const char *args, char *out) {
    enum tool_outcome r;
    if (app_id < 0 || app_id >= n_clients || !tool || !out) return -1;
    r = tools_invoke(tool, args ? args : "", "agent", out);   /* 权限 / 确认 / 审计都在工具层 */
    clients[app_id].requests++;
    total_requests++;
    return (r == TOOL_OK) ? 0 : -1;
}

unsigned int agent_requests(void) { return total_requests; }
int agent_client_count(void) { return n_clients; }
const char *agent_client_name(int index) {
    return (index >= 0 && index < n_clients) ? clients[index].name : "?";
}
unsigned int agent_client_requests(int index) {
    return (index >= 0 && index < n_clients) ? clients[index].requests : 0;
}
