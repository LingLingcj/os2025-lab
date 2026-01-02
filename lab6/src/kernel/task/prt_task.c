#include "prt_task_external.h"
#include "prt_typedef.h"
#include "os_attr_armv8_external.h"
#include "prt_asm_cpu_external.h"
#include "os_cpu_armv8_external.h"
#include "prt_amp_task_internal.h"

OS_SEC_BSS struct TagOsRunQue g_runQueue;  // 核的局部运行队列
OS_SEC_BSS struct TagListObject g_tskDelayList = LIST_OBJECT_INIT(g_tskDelayList);  // 延迟任务链表

/*
* 描述：将任务添加到就绪队列, 调用者确保不会换核，并锁上rq
*/
OS_SEC_L0_TEXT void OsTskReadyAdd(struct TagTskCb *task)
{
    struct TagOsRunQue *rq = &g_runQueue;
    TSK_STATUS_SET(task, OS_TSK_READY);

    OS_TSK_EN_QUE(rq, task, 0);
    OsTskHighestSet();

    return;
}

/*
* 描述：将任务从就绪队列中移除，关中断外部保证
*/
OS_SEC_L0_TEXT void OsTskReadyDel(struct TagTskCb *taskCb)
{
    struct TagOsRunQue *runQue = &g_runQueue;
    TSK_STATUS_CLEAR(taskCb, OS_TSK_READY);

    OS_TSK_DE_QUE(runQue, taskCb, 0);
    OsTskHighestSet();

    return;
}

extern U32 PRT_Printf(const char *format, ...);
extern U64 PRT_TickGetCount(void);

/*
* 描述：将任务加入延迟队列
*/
OS_SEC_L0_TEXT void OsTskDelayAdd(struct TagTskCb *task, U64 delayTicks)
{
    task->expirationTick = PRT_TickGetCount() + delayTicks;
    TSK_STATUS_SET(task, OS_TSK_DELAY);
    
    // 将任务按到期时间排序插入延迟链表
    struct TagListObject *list = &g_tskDelayList;
    struct TagListObject *node = list->next;
    
    if (ListEmpty(list)) {
        ListTailAdd(&task->timerList, list);
        return;
    }
    
    // 找到合适的插入位置
    while (node != list) {
        struct TagTskCb *tmp = LIST_COMPONENT(node, struct TagTskCb, timerList);
        if (task->expirationTick < tmp->expirationTick) {
            ListAdd(&task->timerList, node->prev);
            return;
        }
        node = node->next;
    }
    
    // 插入到链表尾部
    ListTailAdd(&task->timerList, list);
}

/*
* 描述：扫描延迟任务链表，唤醒到期的任务
*/
OS_SEC_L0_TEXT void OsTskDelayListScan(void)
{
    U64 currentTick = PRT_TickGetCount();
    struct TagListObject *list = &g_tskDelayList;
    struct TagListObject *node;
    struct TagListObject *tmp;
    
    if (ListEmpty(list)) {
        return;
    }
    
    // 遍历延迟链表，唤醒到期的任务
    node = list->next;
    while (node != list) {
        struct TagTskCb *task = LIST_COMPONENT(node, struct TagTskCb, timerList);
        tmp = node->next;  // 保存下一个节点
        
        if (task->expirationTick <= currentTick) {
            // 任务延迟到期，从延迟链表移除
            ListDelete(&task->timerList);
            TSK_STATUS_CLEAR(task, OS_TSK_DELAY);
            
            // 加入就绪队列
            OsTskReadyAdd(task);
            
            // 设置调度标志，确保能够切换到刚唤醒的任务
            UNI_FLAG |= OS_FLG_TSK_REQ;
        } else {
            // 由于链表是排序的，后面的任务都未到期
            break;
        }
        
        node = tmp;
    }
}

/*
* 描述：任务延迟函数
*/
OS_SEC_L4_TEXT U32 PRT_TaskDelay(U32 tick)
{
    if (tick == 0) {
        return OS_OK;
    }
    
    uintptr_t intSave = OsIntLock();
    
    struct TagTskCb *runTask = RUNNING_TASK;
    if (runTask == NULL) {
        OsIntRestore(intSave);
        return OS_ERRNO_TSK_ID_INVALID;
    }
    
    // 从就绪队列移除
    OsTskReadyDel(runTask);
    
    // 加入延迟队列
    OsTskDelayAdd(runTask, tick);
    
    // 触发调度
    OsTskSchedule();
    
    OsIntRestore(intSave);
    
    return OS_OK;
}

// src/core/kernel/task/prt_task_del.c
/*
* 描述：任务结束退出
*/
OS_SEC_L4_TEXT void OsTaskExit(struct TagTskCb *tsk)
{

    uintptr_t intSave = OsIntLock();

    OsTskReadyDel(tsk);

    PRT_Printf("exit\n");
    OsTskSchedule();

    OsIntRestore(intSave);

}