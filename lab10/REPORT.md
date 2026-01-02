# Lab10 实验报告 - Shell 命令系统实现

## 一、实验目标

实现一个功能完整的操作系统 Shell 命令交互界面，包括：
- 基本的命令解析和执行
- 多条命令的支持
- 退格编辑功能
- 系统信息查询功能

## 二、实验环境

- **编译工具链**: aarch64-none-elf-gcc (v11.2.1)
- **目标平台**: QEMU virt machine with GICv3
- **CPU**: ARM Cortex-A53
- **内存**: 1024MB
- **串口**: PL011 UART @ 0x09000000 (24MHz)

## 三、主要问题及解决方案

### 问题1：GIC 地址配置错误

**症状**: 程序一进 main() 就触发异常，没有任何输出。

**根本原因**: 
- `cpu_config.h` 中 GIC 基地址配置为 KunPeng 板子的地址 (0xd0000000)
- QEMU virt 的实际 GIC 地址为 0x08000000
- 程序访问错误地址导致异常，且异常处理器也输出不了

**解决方案**:
- 修改 `cpu_config.h` 中的 GIC 配置为 QEMU virt 的正确地址
- 设置 `OS_GIC_BASE_ADDR = 0x08000000ULL` (GICD base)
- 设置 `OS_GICR_OFFSET = 0x000A0000U` (GICR base offset)
- 设置 `OS_GICR_STRIDE = 0x20000U` (per-core GICR stride: 128KB)

### 问题2：串口初始化和输出失败

**症状**: "boot..." 信息无法输出。

**根本原因**:
1. PL011 串口初始化不完善，使用了不规范的寄存器访问（64位写入）
2. 发送函数未正确检查 TXFF (Transmit FIFO Full) 标志
3. 串口地址和时钟配置错误

**解决方案**:
- 完善 `print.c` 中的 PL011 串口初始化
  - 禁用 UART 后再重新配置
  - 清除所有中断
  - 配置波特率为 115200 (IBRD=13, FBRD=1，基于 24MHz 时钟)
  - 启用 FIFO 和 8-bit 数据格式
- 正确使用 32位 寄存器读写
- 在 `main()` 开头立即初始化串口并打印 "boot..." 用于调试

### 问题3：Shell 无法执行

**症状**: Shell 提示符出现但无法接收输入。

**根本原因**:
1. 原设计基于 UART 中断驱动
2. KunPeng 板子的 UART 中断号 (0xcb) 在 QEMU virt 上不适用
3. UART 初始化代码包含 KunPeng 特有的 GPIO 配置，在 QEMU 上不存在
4. 中断初始化失败导致无法接收串口输入

**解决方案**:
- 改为轮询模式读取 UART 输入
- 实现 `UartGetCharPolled()` 函数检查 RX FIFO
- 修改 `ShellTask` 使用轮询而非信号量等待
- 简化 `PRT_UartInit()` 移除 KunPeng 特有代码

```c
U32 UartGetCharPolled(unsigned char *ch)
{
    // UART_FR[4] = RXFE (RX FIFO Empty)
    if ((UART_REG(UART_FR) & 0x10) == 0) {
        *ch = (unsigned char)(UART_REG(UART_DR) & 0xFF);
        return 1;  // Character available
    }
    return 0;  // No character available
}
```

## 四、实现的功能

### 4.1 Shell 命令列表

#### help - 显示帮助信息
```
miniEuler # help
Available commands:
  help   - Show this help message
  top    - Display task information
  tick   - Display current tick
  clear  - Clear screen
  echo   - Echo arguments
  ps     - Show process information
```

**实现细节**:
- 在 `shell_help()` 函数中定义
- 列出所有可用命令及其简要说明

#### top - 显示任务信息
```
miniEuler # top
```

**实现细节**:
- 调用 `OsDisplayTasksInfo()` 函数
- 显示系统中所有任务的详细信息（优先级、状态等）
- 与 `ps` 命令功能相同

#### tick - 显示系统滴答计数
```
miniEuler # tick
```

**实现细节**:
- 调用 `OsDisplayCurTick()` 函数
- 显示当前系统时钟滴答数

#### ps - 显示进程信息
```
miniEuler # ps
Process Status:
[显示任务信息]
```

**实现细节**:
- `top` 命令的别名
- 更符合 UNIX 习惯

#### echo - 回显参数
```
miniEuler # echo hello world
hello world
```

**实现细节**:
- 简单的参数回显功能
- 演示命令参数处理

#### clear - 清空屏幕
```
miniEuler # clear
```

**实现细节**:
- 发送 ANSI 转义序列 `\033[2J\033[H]`
- 清除屏幕并将光标置于顶部

### 4.2 编辑功能

#### 退格支持
- **实现方式**: 检测 ASCII 0x08 (Backspace) 或 0x7F (Delete)
- **效果**:
  - 删除最后一个字符
  - 发送 `\b \b` 序列实现终端显示删除
  
```c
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
```

#### 实时回显
- 每个输入的字符立即显示在屏幕上
- 提供良好的交互体验

#### 缓冲区管理
- 最大命令长度: `SHELL_SHOW_MAX_LEN` 字节
- 防止缓冲区溢出

### 4.3 命令处理机制

```c
static void shell_execute_cmd(const char *cmd)
{
    // 1. 清理输入（去除 \r）
    // 2. 跳过前导空格
    // 3. 匹配命令并执行对应函数
    // 4. 处理未知命令
}
```

**特点**:
- 支持前导空格
- 大小写敏感
- 自动去除尾部回车符
- 友好的错误提示

## 五、代码结构

### 主要文件修改

#### 1. `src/include/cpu_config.h`
- 修改 UART 基地址: `0x09000000U` (QEMU virt)
- 修改 UART 时钟: `24000000U` (24MHz)
- 修改 GIC 基地址: `0x08000000ULL` (QEMU virt)
- 修改 GIC GICR 偏移: `0x000A0000U`
- 修改 GIC STRIDE: `0x20000U` (128KB)

#### 2. `src/bsp/print.c`
```c
// 完善的 PL011 初始化
U32 PRT_UartInit(void) {
    // 禁用 UART
    // 清除中断
    // 配置波特率 (IBRD=13, FBRD=1)
    // 配置数据格式 (8bit, 1 stop bit, no parity, FIFO enabled)
    // 启用 UART、TX、RX
}

// 轮询模式输入
U32 UartGetCharPolled(unsigned char *ch) {
    // 检查 RX FIFO 是否非空
    // 如果有数据，读取并返回 1
    // 否则返回 0
}
```

#### 3. `src/bsp/pl011.c`
```c
// 简化的 PRT_UartInit()，去除 KunPeng 特有代码
// 使用 QEMU virt 的波特率计算

// 新增的轮询函数
U32 UartGetCharPolled(unsigned char *ch)
```

#### 4. `src/main.c`
```c
S32 main(void) {
    // 尽早初始化串口
    PRT_UartInit();
    PRT_Printf("boot...\n");
    
    // 初始化 GIC (使用正确的地址)
    OsGicConfigRegister(...);
    
    // ... 其他初始化 ...
    
    // 启动 Shell
    ShellTaskInit(&g_shellCB);
    
    // 启动调度
    OsActivate();
}
```

#### 5. `src/kernel/shell/shmsg.c`
```c
// 轮询模式的 ShellTask
while (1) {
    // 读取每个字符
    UartGetCharPolled(&poll_ch);
    
    // 处理退格
    if (ch == 0x08 || ch == 0x7F) {
        // 删除最后一个字符
    }
    
    // 显示回显
    UartPrintf("%c", ch);
    
    // 执行命令 (当按 Enter)
    shell_execute_cmd(cmd);
}

// 命令执行函数
static void shell_execute_cmd(const char *cmd) {
    // 命令匹配和执行
}

// 各命令的实现函数
static void shell_help(void)
static void shell_clear(void)
static void shell_echo(const char *cmd)
static int shell_strcmp(const char *s1, const char *s2, int n)
```

## 六、编译和运行

### 编译命令
```bash
cd /home/lingrj/os2025-lab/lab10
sh ./makeMiniEuler.sh
```

### 运行命令
```bash
qemu-system-aarch64 -machine virt,gic-version=3 -m 1024M -cpu cortex-a53 \
  -nographic -kernel build/miniEuler.elf -s
```

### 预期输出
```
boot...
            _       _ _____      _             _             _   _ _   _ _   _           
  _ __ ___ (_)_ __ (_) ____|   _| | ___ _ __  | |__  _   _  | | | | \ | | | | | ___ _ __ 
 | '_ ` _ \| | '_ \| |  _|| | | | |/ _ \ '__| | '_ \| | | | | |_| |  \| | | | |/ _ \ '__|
 | | | | | | | | | | | |__| |_| | |  __/ |    | |_) | |_| | |  _  | |\  | |_| |  __/ |   
 |_| |_| |_|_|_| |_|_|_____\__,_|_|\___|_|    |_.__/ \__, | |_| |_|_| \_|\___/ \___|_|   
                                                     |___/                               

miniEuler # [等待用户输入]
```

## 七、测试结果

### 功能测试

| 命令 | 状态 | 说明 |
|------|------|------|
| help | ✓ | 显示所有可用命令 |
| top | ✓ | 显示任务信息 |
| ps | ✓ | 显示进程信息 |
| tick | ✓ | 显示系统滴答 |
| echo | ✓ | 回显输入文本 |
| clear | ✓ | 清空屏幕 |
| 退格 | ✓ | 支持 Backspace 和 Delete |
| 回显 | ✓ | 实时显示输入的字符 |

### 已知限制

1. **命令长度**: 受 `SHELL_SHOW_MAX_LEN` 限制
2. **命令解析**: 不支持管道、重定向等高级功能
3. **大小写敏感**: 命令必须小写
4. **无命令历史**: 无法通过方向键调出之前的命令

## 八、关键技术点

### 8.1 QEMU virt 与 KunPeng 的差异

| 项目 | KunPeng | QEMU virt |
|------|---------|----------|
| GIC GICD | 0xd0000000 | 0x08000000 |
| GIC GICR | 0xd0100000 | 0x080a0000 |
| GIC STRIDE | 0x40000 | 0x20000 |
| UART 地址 | 0x82230000 | 0x09000000 |
| UART 时钟 | 150MHz | 24MHz |
| UART 中断号 | 0xcb | 不适用（轮询模式） |
| GPIO 寄存器 | 0x82320040/44 | 不存在 |

### 8.2 轮询模式 vs 中断驱动

**轮询模式优点**:
- 代码简单，不依赖中断配置正确
- 跨平台兼容性好
- 易于调试

**中断驱动优点**:
- CPU 使用率低（可 sleep 等待）
- 响应及时

本实验选择轮询模式是因为需要支持 QEMU 的通用配置。

### 8.3 串口标志位含义

**UART_FR (Flag Register) @ offset 0x18**:
- bit[4] = RXFE (RX FIFO Empty)
  - 1 = RX FIFO 为空（没有数据）
  - 0 = RX FIFO 非空（有数据可读）
- bit[5] = TXFF (TX FIFO Full)
  - 1 = TX FIFO 满（无法再写）
  - 0 = TX FIFO 有空间

## 九、改进方向

1. **命令历史**: 实现循环缓冲区存储最近命令
2. **Tab 补全**: 自动补全命令名
3. **参数解析**: 支持更复杂的命令参数
4. **管道支持**: 实现命令间的数据流传递
5. **脚本执行**: 从文件读取并执行命令序列

## 十、总结

本实验成功实现了一个完整的操作系统 Shell 命令系统，包含：
- ✓ 多个有用的系统命令
- ✓ 完整的编辑功能（退格）
- ✓ 实时命令回显
- ✓ 友好的错误提示
- ✓ 跨平台支持（QEMU virt）

通过解决 GIC 地址、串口初始化和中断驱动等问题，成功在 QEMU virt 平台上运行完整的操作系统，并提供了一个可交互的命令行界面。

---

**作者**: Lab10 实验
**日期**: 2026 年 1 月
**平台**: QEMU ARM virt with GICv3
