#ifndef OS_AGENT_H
#define OS_AGENT_H

/* v0.28：OS Agent —— 按 AOS 分层，**操作系统本身就是第二层 Agent**。

   顶层 Agent（用户侧 / 宿主模型）通过指令调用它，它负责：
     * 汇报硬件与资源状态（CPU / 内存 / 堆 / 磁盘 / 运行时长）
     * 根据遥测数据做资源优化判断（内存压力、堆碎片、空闲情况）
     * 记录决策，供上层 Agent / 用户查看

   它不绕过工具层：顶层 Agent 通过工具 `os_agent` 调它，和其它工具一样过权限 / 审计。 */

void         os_agent_init(void);
void         os_agent_tick(void);          /* 主循环里调用；内部按 1 秒节流做一次决策 */
unsigned int os_agent_decisions(void);     /* 开机以来做了多少次决策 */

/* 指令入口（给工具 / 命令行 / 顶层 Agent 用）：
     report   硬件与资源状态
     optimize 做一次资源优化判断并给出建议
     policy   当前策略阈值
   返回 0 成功，负数失败；结果写进 out（cap 字节，含结尾 0） */
int          os_agent_directive(const char *cmd, char *out, unsigned int cap);

#endif
