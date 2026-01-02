#include "prt_typedef.h"
#include "prt_tick.h"
#include "cpu_config.h"
#include "prt_gic_external.h"

extern U32 PRT_Printf(const char *format, ...);
extern void PRT_UartInit(void);
extern void CoreTimerInit(void);
extern U32 OsHwiInit(void);
extern volatile U32 g_hwiDispatchCount;
extern volatile U32 g_hwiLastIar;
extern volatile U32 g_hwiLastIrqNum;
extern U64 g_timerFrequency;

U64 delay_time = 10000;

INLINE U64 ReadCntvct(void)
{
    U64 cntvct = 0;
    OS_EMBED_ASM("MRS %0, CNTVCT_EL0" : "=r"(cntvct) : : "memory", "cc");
    return cntvct;
}

S32 main(void)
{
    PRT_UartInit();
    PRT_Printf("Starting lab5...\n");

    // 初始化GIC
    OsGicConfigRegister((uintptr_t)OS_GIC_BASE_ADDR, (uintptr_t)OS_GICR_OFFSET, (uintptr_t)OS_GICR_STRIDE);
    PRT_Printf("GIC config: GICD=0x%lx GICR_OFF=0x%lx STRIDE=0x%lx\n", 
               (unsigned long)OS_GIC_BASE_ADDR, 
               (unsigned long)OS_GICR_OFFSET, 
               (unsigned long)OS_GICR_STRIDE);
    OsHwiInit();

    OsGicSetPriority(TEST_CLK_INT, 0);
    OsGicClearInt(TEST_CLK_INT); // 清除中断pending
    OsGicEnableInt(TEST_CLK_INT);

    // 启用Timer
    CoreTimerInit();

    PRT_UartInit();

    PRT_Printf("lab5: wait first tick interrupt...\n");

    U64 start = ReadCntvct();
    U64 deadline = start + (g_timerFrequency / 5); // ~200ms
    while (ReadCntvct() < deadline) {
        if (g_hwiDispatchCount > 0) {
            break;
        }
    }

    PRT_Printf("tick=%u hwiCount=%u lastIrq=%u lastIAR=0x%x\n",
               (U32)PRT_TickGetCount(),
               (U32)g_hwiDispatchCount,
               (U32)g_hwiLastIrqNum,
               (U32)g_hwiLastIar);

    PRT_Printf("\nTimer interrupt working! Printing tick count every second:\n");
    
    U64 lastPrintTime = ReadCntvct();
    while(1) {
        U64 now = ReadCntvct();
        // 每秒打印一次（g_timerFrequency 是每秒的 tick 数）
        if (now - lastPrintTime >= g_timerFrequency) {
            PRT_Printf("tick=%u hwiCount=%u\n",
                       (U32)PRT_TickGetCount(),
                       (U32)g_hwiDispatchCount);
            lastPrintTime = now;
        }
    }
    
    return 0;
}
