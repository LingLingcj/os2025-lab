#include "prt_typedef.h"

#define UART_REG_WRITE(value, addr)  (*(volatile U32 *)((uintptr_t)addr) = (U32)value)
#define UART0_BASE 0x09000000  // QEMU virt 机器的 PL011 UART 地址

char out_str[] = "AArch64 Bare Metal";

S32 main(void)
{
    int length = sizeof(out_str) / sizeof(out_str[0]);
    // 逐个输出字符
    for (int i = 0; i < length; i++) {
        UART_REG_WRITE(out_str[i], UART0_BASE);
    }
}