#ifndef NETAPI_H
#define NETAPI_H

/* v0.24：内核内的 API 入口（UDP JSON，端口 7000）。
   zeroAOS 目前没有 TCP，所以管理 API 走 UDP；宿主机可用 QEMU/UTM 的端口转发访问。
   请求：{"cmd":"status"} / {"cmd":"tools"} / {"cmd":"call","name":"get_uptime","args":""}
   回复：一行 JSON。工具调用仍然走 tools_invoke（权限、确认框、审计不变）。 */

#define NETAPI_PORT 7000

void netapi_handle(unsigned int src_ip, unsigned int src_port,
                   const unsigned char *data, unsigned int len);

/* 本地执行一条请求（终端 `api` 命令用），返回响应长度 */
int  netapi_exec(const char *req, char *resp, unsigned int cap);

#endif
