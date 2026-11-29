#ifndef AGENT_SERVICE_H
#define AGENT_SERVICE_H

/* v0.28：AOS 的 Agent 服务层。

   架构（对应 docs/aos-architecture.md 里的分层图）：
     用户  →  应用程序  →  Agent 服务层  →  操作系统（工具层 / 内核服务）  →  硬件

   - 应用程序可以把自己登记到 Agent（agent_register_app）
   - 应用 / 宿主 Agent / 命令行 通过 agent_request() 请求系统能力
   - Agent 服务自己不直接碰硬件、也不绕过权限：
     所有请求最终都走 tools_invoke()（权限等级 / 确认框 / 审计日志都在那里）
   - 宿主机上的 Agent（agent/ 目录的 Python 脚本）通过串口桥接协议走到这里 */

#define AGENT_MAX_CLIENTS 4

void         agent_service_init(void);
int          agent_register_app(const char *name);   /* 返回 id；-1 = 失败 */
int          agent_request(int app_id, const char *tool, const char *args, char *out);
                                                 /* 0 = 成功，负数 = 失败（详见 tools.h 的 outcome） */
unsigned int agent_requests(void);                   /* 开机以来 Agent 处理的请求数 */
int          agent_client_count(void);
const char  *agent_client_name(int index);
unsigned int agent_client_requests(int index);

#endif
