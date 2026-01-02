#include <stdarg.h>
#include "prt_typedef.h"
#include "cpu_config.h"


// QEMU virt uses PL011 at 0x0900_0000.
// PL011 register offsets: https://developer.arm.com/documentation/ddi0183/
#define UART_0_REG_BASE UART_BASE_ADDR_VIRT
#define UARTDR          0x00U
#define UARTFR          0x18U
#define UARTIBRD        0x24U
#define UARTFBRD        0x28U
#define UARTLCR_H       0x2CU
#define UARTCR          0x30U
#define UARTICR         0x44U

#define UARTFR_TXFF     (1U << 5)  // Transmit FIFO full
#define UARTLCRH_FEN    (1U << 4)  // Enable FIFOs
#define UARTLCRH_WLEN_8 (3U << 5)  // 8-bit word length
#define UARTCR_UARTEN   (1U << 0)
#define UARTCR_TXE      (1U << 8)
#define UARTCR_RXE      (1U << 9)

#define UART_BUSY_TIMEOUT   1000000
#define OS_MAX_SHOW_LEN 0x200


#define UART_REG_READ(addr)          (*(volatile U32 *)(((uintptr_t)addr)))  // 读设备寄存器
#define UART_REG_WRITE(value, addr)  (*(volatile U32 *)((uintptr_t)addr) = (U32)value) // 写设备寄存器

U32 PRT_UartInit(void)
{
    /* Disable UART before reprogramming. */
    UART_REG_WRITE(0, UART_0_REG_BASE + UARTCR);
    UART_REG_WRITE(0x7FF, UART_0_REG_BASE + UARTICR); /* Clear interrupts */

    /* Default QEMU PL011 UARTCLK is 24MHz: set to 115200 8N1. */
    UART_REG_WRITE(13, UART_0_REG_BASE + UARTIBRD);
    UART_REG_WRITE(1, UART_0_REG_BASE + UARTFBRD);
    UART_REG_WRITE(UARTLCRH_WLEN_8 | UARTLCRH_FEN, UART_0_REG_BASE + UARTLCR_H);

    /* Enable UART, TX and RX. */
    UART_REG_WRITE(UARTCR_UARTEN | UARTCR_TXE | UARTCR_RXE, UART_0_REG_BASE + UARTCR);
    return OS_OK;
}

void uart_poll_send(unsigned char ch)
{
    U32 timeout = UART_BUSY_TIMEOUT;
    while ((UART_REG_READ(UART_0_REG_BASE + UARTFR) & UARTFR_TXFF) != 0U) {
        if (timeout-- == 0U) {
            return;
        }
    }
    UART_REG_WRITE((U32)ch, UART_0_REG_BASE + UARTDR);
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
