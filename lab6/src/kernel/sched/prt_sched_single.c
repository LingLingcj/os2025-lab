#include "prt_task_external.h"
#include "os_attr_armv8_external.h"
#include "prt_asm_cpu_external.h"
#include "os_cpu_armv8_external.h"
#include "prt_config.h"

OS_SEC_ALW_INLINE INLINE void OsRotateReadyQueue(struct TagOsRunQue *rq, U32 priority)
{
    struct TagListObject *list = &rq->readyList[priority];

    if (ListEmpty(list)) {
        return;
    }

    /* 将当前运行任务移到同优先级队尾，形成轮转 */
    ListDelete(&RUNNING_TASK->pendList);
    ListTailAdd(&RUNNING_TASK->pendList, list);
}

OS_SEC_TEXT void OsSchedTimeTick(void)
{
    /* 调度未激活前，不进行时间片处理（此时RUNNING_TASK可能是占位任务） */
    if ((UNI_FLAG & OS_FLG_BGD_ACTIVE) == 0) {
        return;
    }

    /* 空闲任务或未运行任务不参与时间片调度 */
    if ((RUNNING_TASK == NULL) || (RUNNING_TASK->priority >= OS_TSK_NUM_OF_PRIORITIES) ||
        (RUNNING_TASK->priority == OS_TSK_PRIORITY_LOWEST)) {
        return;
    }

    if (RUNNING_TASK->timeSlice > 0) {
        RUNNING_TASK->timeSlice--;
    }

    if (RUNNING_TASK->timeSlice == 0) {
        RUNNING_TASK->timeSlice = OS_TIME_SLICE_TICKS;
        OsRotateReadyQueue(&g_runQueue, RUNNING_TASK->priority);
        UNI_FLAG |= OS_FLG_TSK_REQ;
    }
}

/*
* 描述：任务调度，切换到最高优先级任务
*/
OS_SEC_TEXT void OsTskSchedule(void)
{
    /* 外层已经关中断 */
    /* Find the highest task */
    OsTskHighestSet();

    /* In case that running is not highest then reschedule */
    if ((g_highestTask != RUNNING_TASK) && (g_uniTaskLock == 0)) {
        UNI_FLAG |= OS_FLG_TSK_REQ;

        /* only if there is not HWI or TICK the trap */
        if (OS_INT_INACTIVE) { // 不在中断上下文中，否则应该在中断返回时切换
            OsTaskTrap();
            return;
        }
    }

    return;
}

/*
* 描述: 调度的主入口
* 备注: NA
*/
OS_SEC_L0_TEXT void OsMainSchedule(void)
{
    struct TagTskCb *prevTsk;
    if ((UNI_FLAG & OS_FLG_TSK_REQ) != 0) {
        prevTsk = RUNNING_TASK;

        /* 清除OS_FLG_TSK_REQ标记位 */
        UNI_FLAG &= ~OS_FLG_TSK_REQ;

        RUNNING_TASK->taskStatus &= ~OS_TSK_RUNNING;
        g_highestTask->taskStatus |= OS_TSK_RUNNING;

        g_highestTask->timeSlice = OS_TIME_SLICE_TICKS;

        RUNNING_TASK = g_highestTask;
    }
    // 如果中断没有驱动一个任务ready，直接回到被打断的任务
    OsTskContextLoad((uintptr_t)RUNNING_TASK);
}

/*
* 描述: 切换任务
* 备注: 包含任务切换钩子，和任务上下文恢复操作
*/
// OS_SEC_L0_TEXT void OsContextSwitch(struct TagTskCb *prev, struct TagTskCb *next)
// {
//     /* 有任务切换钩子&最高优先级任务等待调度 */
//     // if (prev != next) {
//     //     OsTskSwitchHookCaller(prev->taskPid, next->taskPid);
//     // }
//     /* 正式切换,prev已经在putprev经过处理，这里跳过 */
//     OsTskContextLoad((uintptr_t)next);
// }

/*
* 描述: 系统启动时的首次任务调度
* 备注: NA
*/
OS_SEC_L4_TEXT void OsFirstTimeSwitch(void)
{
    OsTskHighestSet();
    RUNNING_TASK = g_highestTask;
    TSK_STATUS_SET(RUNNING_TASK, OS_TSK_RUNNING);
    RUNNING_TASK->timeSlice = OS_TIME_SLICE_TICKS;

    OsTskContextLoad((uintptr_t)RUNNING_TASK);
    // never get here
    return;
}
