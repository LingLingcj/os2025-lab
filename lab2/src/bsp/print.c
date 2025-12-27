#include <stdarg.h>
#include "prt_typedef.h"


#define UART_0_REG_BASE 0x09000000 // pl011 设备寄存器地址
// 寄存器及其位定义参见：https://developer.arm.com/documentation/ddi0183/g/programmers-model/summary-of-registers
#define DW_UART_THR 0x00 // UARTDR(Data Register) 寄存器
#define DW_UART_FR 0x18  // UARTFR(Flag Register) 寄存器
#define DW_UART_LCR_HR 0x2c  // UARTLCR_H(Line Control Register) 寄存器
#define UART_FR_TXFE 0x80    // TXFE (bit 7): 发送FIFO空标志，1表示空，可以发送
#define UART_LCR_FEN 0x10    // FEN (bit 4): FIFO使能位

#define UART_BUSY_TIMEOUT   1000000
#define OS_MAX_SHOW_LEN 0x200


#define UART_REG_READ(addr)          (*(volatile U32 *)(((uintptr_t)addr)))  // 读设备寄存器
#define UART_REG_WRITE(value, addr)  (*(volatile U32 *)((uintptr_t)addr) = (U32)value) // 写设备寄存器

U32 PRT_UartInit(void)
{
    U32 lcr_value;
    
    // 读取UARTLCR_H寄存器
    lcr_value = UART_REG_READ((unsigned long)(UART_0_REG_BASE + DW_UART_LCR_HR));
    
    // 禁用FIFO：清除FEN位(bit 4)
    lcr_value &= ~UART_LCR_FEN;
    
    // 写回UARTLCR_H寄存器
    UART_REG_WRITE(lcr_value, (unsigned long)(UART_0_REG_BASE + DW_UART_LCR_HR));
    
    return OS_OK;
}

void uart_poll_send(unsigned char ch)
{
    U32 fr_value;
    
    // 轮询等待发送FIFO为空（TXFE = 1）
    do {
        fr_value = UART_REG_READ((unsigned long)(UART_0_REG_BASE + DW_UART_FR));
    } while ((fr_value & UART_FR_TXFE) == 0);  // 当TXFE=0时继续等待
    
    // TXFE=1，发送FIFO为空，可以写入数据
    UART_REG_WRITE(ch, (unsigned long)(UART_0_REG_BASE + DW_UART_THR));
}

// 轮询的方式发送字符到串口，且转义换行符
void TryPutc(unsigned char ch)
{
    uart_poll_send(ch);
    if (ch == '\n') {
        uart_poll_send('\r');
    }
}

extern int vsnprintf_s(char *buff, int buff_size, int count, char const *fmt, va_list arg);
int TryPrintf(const char *format, va_list vaList)
{
    int len;
    char buff[OS_MAX_SHOW_LEN];
    for(int i = 0; i < OS_MAX_SHOW_LEN; i++) {
        buff[i] = 0;
    }
    char *str = buff;

    len = vsnprintf_s(buff, OS_MAX_SHOW_LEN, OS_MAX_SHOW_LEN, format, vaList);
    if (len == -1) {
        return len;
    }
    
    while (*str != '\0') {
        TryPutc(*str);
        str++;
    }

    return OS_OK;
}

U32 PRT_Printf(const char *format, ...)
{
    va_list vaList;
    S32 count;
    
    va_start(vaList, format);
    count = TryPrintf(format, vaList);
    va_end(vaList);

    return count;
}

// 以下函数为旧版实现，作业要求已改为轮询TXFE方式
/*
S32 uart_reg_read(S32 uartno, U32 offset, U32 *val)
{
    S32 ret;
    U32 reg_base = UART_0_REG_BASE;

    *val = UART_REG_READ((unsigned long)(reg_base + offset));
    return OS_OK;
}

S32 uart_is_txfifo_full(S32 uartno)
{
    S32 ret;
    U32 usr = 0;

    ret = uart_reg_read(uartno, DW_FIFO_ENABLE, &usr);
    if (ret) {
        return OS_OK;
    }

    return (usr & DW_XFIFO_NOT_FULL);
}

void uart_reg_write(S32 uartno, U32 offset, U32 val)
{
    S32 ret;
    U32 reg_base = UART_0_REG_BASE;

    UART_REG_WRITE(val, (unsigned long)(reg_base + offset));
    return;
}
*/

