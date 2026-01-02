#include "prt_typedef.h"
#include "prt_shell.h"
#include "os_attr_armv8_external.h"
#include "prt_task.h"
#include "prt_sem.h"

extern SemHandle sem_uart_rx;
extern U32 UartPrintf(const char *format, ...);
extern void OsDisplayTasksInfo(void);
extern void OsDisplayCurTick(void);

static void shell_help(void)
{
    UartPrintf("Available commands:\n");
    UartPrintf("  help   - Show this help message\n");
    UartPrintf("  top    - Display task information\n");
    UartPrintf("  tick   - Display current tick\n");
    UartPrintf("  clear  - Clear screen\n");
    UartPrintf("  echo   - Echo arguments\n");
    UartPrintf("  ps     - Show process information\n");
}

static void shell_clear(void)
{
    // Send ANSI clear screen command
    UartPrintf("\033[2J\033[H");
}

static void shell_echo(const char *cmd)
{
    // Simple echo: just print everything after "echo "
    const char *ptr = cmd + 4;  // Skip "echo"
    while (*ptr && *ptr != '\r') {
        UartPrintf("%c", *ptr);
        ptr++;
    }
    UartPrintf("\n");
}

static int shell_strcmp(const char *s1, const char *s2, int n)
{
    for (int i = 0; i < n && s1[i] && s2[i]; i++) {
        if (s1[i] != s2[i]) return 0;
    }
    return 1;
}

static void shell_execute_cmd(const char *cmd)
{
    // Remove trailing \r
    char cmd_clean[SHELL_SHOW_MAX_LEN];
    int len = 0;
    for (int i = 0; cmd[i] && cmd[i] != '\r'; i++) {
        cmd_clean[i] = cmd[i];
        len = i + 1;
    }
    cmd_clean[len] = 0;

    // Skip leading spaces
    const char *cmd_ptr = cmd_clean;
    while (*cmd_ptr == ' ') cmd_ptr++;

    if (shell_strcmp(cmd_ptr, "top", 3)) {
        OsDisplayTasksInfo();
    } else if (shell_strcmp(cmd_ptr, "tick", 4)) {
        OsDisplayCurTick();
    } else if (shell_strcmp(cmd_ptr, "help", 4)) {
        shell_help();
    } else if (shell_strcmp(cmd_ptr, "clear", 5)) {
        shell_clear();
    } else if (shell_strcmp(cmd_ptr, "ps", 2)) {
        UartPrintf("Process Status:\n");
        OsDisplayTasksInfo();
    } else if (shell_strcmp(cmd_ptr, "echo", 4)) {
        shell_echo(cmd_clean);
    } else if (cmd_clean[0] == 0) {
        // Empty command, do nothing
    } else {
        UartPrintf("Unknown command: %s\n", cmd_clean);
        UartPrintf("Type 'help' for available commands\n");
    }
}

OS_SEC_TEXT void ShellTask(uintptr_t param1, uintptr_t param2, uintptr_t param3, uintptr_t param4)
{
    U32 ret;
    char ch;
    char cmd[SHELL_SHOW_MAX_LEN];
    U32 idx;
    ShellCB *shellCB = (ShellCB *)param1;

    while (1) {
        UartPrintf("\nminiEuler # ");
        idx = 0;
        for(int i = 0; i < SHELL_SHOW_MAX_LEN; i++)
        {
            cmd[i] = 0;
        }

        while (1){
            // Polling mode for QEMU virt UART input
            extern U32 UartGetCharPolled(unsigned char *ch);
            unsigned char poll_ch = 0;
            
            while (!UartGetCharPolled(&poll_ch)) {
                // Busy-wait with yield
                asm volatile("yield" ::: "memory");
            }
            ch = poll_ch;
            
            // Handle backspace (ASCII 0x08 or 0x7F)
            if (ch == 0x08 || ch == 0x7F) {
                if (idx > 0) {
                    idx--;
                    cmd[idx] = 0;
                    // Send backspace, space, backspace to erase on terminal
                    UartPrintf("\b \b");
                }
                continue;  // Don't add backspace to command
            }
            
            cmd[idx] = ch;
            idx++;

            UartPrintf("%c", ch); //回显
            
            if (ch == '\r'){
                shell_execute_cmd(cmd);
                break;
            }
            
            // Prevent buffer overflow
            if (idx >= SHELL_SHOW_MAX_LEN - 1) {
                idx = SHELL_SHOW_MAX_LEN - 1;
            }
        }
    }
}

OS_SEC_TEXT U32 ShellTaskInit(ShellCB *shellCB)
{
    U32 ret = 0;
    struct TskInitParam param = {0};

    // task 1
    // param.stackAddr = 0;
    param.taskEntry = (TskEntryFunc)ShellTask;
    param.taskPrio = 9;
    // param.name = "Test1Task";
    param.stackSize = 0x1000; //固定4096，参见prt_task_init.c的OsMemAllocAlign
    param.args[0] = (uintptr_t)shellCB;

    TskHandle tskHandle1;
    ret = PRT_TaskCreate(&tskHandle1, &param);
    if (ret) {
        return ret;
    }

    ret = PRT_TaskResume(tskHandle1);
    if (ret) {
        return ret;
    }
}