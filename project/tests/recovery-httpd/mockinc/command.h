#ifndef MOCK_COMMAND_H
#define MOCK_COMMAND_H
#define CMD_RET_SUCCESS 0
#define CMD_RET_FAILURE 1
#define CMD_RET_USAGE 2
int run_command(const char *cmd, int flag);
int run_commandf(const char *fmt, ...);
int ctrlc(void);
void clear_ctrlc(void);
#endif
