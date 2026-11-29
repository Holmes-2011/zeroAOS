#ifndef FSCMD_H
#define FSCMD_H

void cmd_ls(const char *args);
void cmd_cat(const char *args);
void cmd_write(const char *args);
void cmd_rm(const char *args);
void cmd_mkfs(const char *args);
void cmd_fsinfo(const char *args);

#endif
