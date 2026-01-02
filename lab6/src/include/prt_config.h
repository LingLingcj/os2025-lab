/* Tick中断时间间隔，tick处理时间不能超过1/OS_TICK_PER_SECOND(s) */
#define OS_TICK_PER_SECOND                              1000

#define OS_TSK_PRIORITY_LOWEST 63
#define OS_TIME_SLICE_TICKS                            10   // 时间片长度（tick）
