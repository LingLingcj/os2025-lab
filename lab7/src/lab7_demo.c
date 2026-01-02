#include "lab7_demo.h"

#include "prt_sem.h"
#include "prt_task.h"
#include "prt_sem_external.h"

extern U32 PRT_Printf(const char *format, ...);

static void Lab7PrintRet(const char *what, U32 ret)
{
    if (ret == OS_OK) {
        PRT_Printf("[OK ] %s\n", what);
    } else {
        PRT_Printf("[ERR] %s ret=0x%08x\n", what, ret);
    }
}

static U32 Lab7CreateTask(TskHandle *taskHandle, TskEntryFunc entry, TskPrior prio,
                          uintptr_t arg0, uintptr_t arg1, uintptr_t arg2, uintptr_t arg3)
{
    struct TskInitParam param = {0};

    param.stackAddr = 0;
    param.taskEntry = entry;
    param.taskPrio = prio;
    param.stackSize = 0x1000;
    param.args[0] = arg0;
    param.args[1] = arg1;
    param.args[2] = arg2;
    param.args[3] = arg3;

    U32 ret = PRT_TaskCreate(taskHandle, &param);
    if (ret != OS_OK) {
        return ret;
    }
    return PRT_TaskResume(*taskHandle);
}

/*
 * Demo 1: 验证 PRT_SemDelete
 * - 有任务阻塞：删除失败（OS_ERRNO_SEM_PENDED）
 * - 解除阻塞后：删除成功（OS_OK）
 */
static void SemDeletePendTask(uintptr_t semHandle, uintptr_t doneSem, uintptr_t unused2, uintptr_t unused3)
{
    (void)unused2;
    (void)unused3;

    PRT_Printf("[SemDelete] pend task: pend sem=%u ...\n", (U32)semHandle);
    (void)PRT_SemPend((SemHandle)semHandle, OS_WAIT_FOREVER);
    PRT_Printf("[SemDelete] pend task: resumed\n");
    (void)PRT_SemPost((SemHandle)doneSem);
}

static void DemoSemDelete(void)
{
    U32 ret;
    SemHandle sem = 0;
    SemHandle doneSem = 0;

    PRT_Printf("\n=== Demo1: Semaphore Delete Verification ===\n");

    ret = PRT_SemCreate(0, &sem);
    Lab7PrintRet("PRT_SemCreate(count=0)", ret);
    if (ret != OS_OK) {
        return;
    }

    ret = PRT_SemCreate(0, &doneSem);
    Lab7PrintRet("PRT_SemCreate(doneSem)", ret);
    if (ret != OS_OK) {
        return;
    }

    TskHandle pendTask = 0;
    /* pend task 优先级高于 driver，确保先运行并阻塞在 sem 上 */
    ret = Lab7CreateTask(&pendTask, SemDeletePendTask, 5, (uintptr_t)sem, (uintptr_t)doneSem, 0, 0);
    Lab7PrintRet("create/resume pend task", ret);
    if (ret != OS_OK) {
        return;
    }

    ret = PRT_SemDelete(sem);
    if (ret == OS_ERRNO_SEM_PENDED) {
        PRT_Printf("[OK ] PRT_SemDelete blocked-by-penders ret=0x%08x\n", ret);
    } else {
        PRT_Printf("[ERR] PRT_SemDelete blocked-by-penders ret=0x%08x (expected 0x%08x)\n",
                   ret, (U32)OS_ERRNO_SEM_PENDED);
    }

    Lab7PrintRet("PRT_SemPost(sem) to wake pend task", PRT_SemPost(sem));
    Lab7PrintRet("wait pend task done", PRT_SemPend(doneSem, OS_WAIT_FOREVER));

    Lab7PrintRet("PRT_SemDelete(sem) after wake", PRT_SemDelete(sem));
    ret = PRT_SemDelete(sem);
    if (ret == OS_ERRNO_SEM_INVALID) {
        PRT_Printf("[OK ] PRT_SemDelete second delete ret=0x%08x\n", ret);
    } else {
        PRT_Printf("[ERR] PRT_SemDelete second delete ret=0x%08x (expected 0x%08x)\n",
                   ret, (U32)OS_ERRNO_SEM_INVALID);
    }

    (void)PRT_SemDelete(doneSem);
}

/*
 * Demo 2: 竞态条件（丢失更新）
 * 两个任务对共享变量做“读-改-写”，中间主动让出CPU，制造交错。
 */
static volatile U32 g_raceCounter;
static U32 g_raceIters;

static SemHandle g_raceT1ReadSem;
static SemHandle g_raceT2ReadSem;
static SemHandle g_raceT1WriteSem;
static SemHandle g_raceT2WriteSem;

static void RaceTask1(uintptr_t doneSem, uintptr_t unused1, uintptr_t unused2, uintptr_t unused3)
{
    (void)unused1;
    (void)unused2;
    (void)unused3;

    for (U32 i = 0; i < g_raceIters; i++) {
        U32 tmp = g_raceCounter;
        (void)PRT_SemPost(g_raceT1ReadSem);
        (void)PRT_SemPend(g_raceT2ReadSem, OS_WAIT_FOREVER);
        g_raceCounter = tmp + 1;
        (void)PRT_SemPost(g_raceT1WriteSem);
        (void)PRT_SemPend(g_raceT2WriteSem, OS_WAIT_FOREVER);
    }

    (void)PRT_SemPost((SemHandle)doneSem);
}

static void RaceTask2(uintptr_t doneSem, uintptr_t unused1, uintptr_t unused2, uintptr_t unused3)
{
    (void)unused1;
    (void)unused2;
    (void)unused3;

    for (U32 i = 0; i < g_raceIters; i++) {
        (void)PRT_SemPend(g_raceT1ReadSem, OS_WAIT_FOREVER);
        U32 tmp = g_raceCounter;
        (void)PRT_SemPost(g_raceT2ReadSem);
        (void)PRT_SemPend(g_raceT1WriteSem, OS_WAIT_FOREVER);
        g_raceCounter = tmp + 1;
        (void)PRT_SemPost(g_raceT2WriteSem);
    }

    (void)PRT_SemPost((SemHandle)doneSem);
}

static void DemoRaceCondition(void)
{
    U32 ret;
    SemHandle doneSem = 0;

    PRT_Printf("\n=== Demo2: Race Condition (Lost Update) ===\n");

    g_raceCounter = 0;
    g_raceIters = 5;

    ret = PRT_SemCreate(0, &doneSem);
    Lab7PrintRet("PRT_SemCreate(doneSem)", ret);
    if (ret != OS_OK) {
        return;
    }

    if (PRT_SemCreate(0, &g_raceT1ReadSem) != OS_OK ||
        PRT_SemCreate(0, &g_raceT2ReadSem) != OS_OK ||
        PRT_SemCreate(0, &g_raceT1WriteSem) != OS_OK ||
        PRT_SemCreate(0, &g_raceT2WriteSem) != OS_OK) {
        PRT_Printf("[ERR] create race sync sems failed\n");
        return;
    }

    TskHandle t1 = 0;
    TskHandle t2 = 0;
    Lab7PrintRet("create/resume race task1", Lab7CreateTask(&t1, RaceTask1, 25, (uintptr_t)doneSem, 0, 0, 0));
    Lab7PrintRet("create/resume race task2", Lab7CreateTask(&t2, RaceTask2, 25, (uintptr_t)doneSem, 0, 0, 0));

    (void)PRT_SemPend(doneSem, OS_WAIT_FOREVER);
    (void)PRT_SemPend(doneSem, OS_WAIT_FOREVER);

    U32 expected = g_raceIters * 2;
    PRT_Printf("[Race] expected=%u actual=%u (actual<expected means race)\n", expected, (U32)g_raceCounter);

    (void)PRT_SemDelete(doneSem);
    (void)PRT_SemDelete(g_raceT1ReadSem);
    (void)PRT_SemDelete(g_raceT2ReadSem);
    (void)PRT_SemDelete(g_raceT1WriteSem);
    (void)PRT_SemDelete(g_raceT2WriteSem);
}

/*
 * Demo 3: 死锁（循环等待）
 * 两个任务分别先拿到不同资源，再等待对方资源，形成死锁；演示中由“监控”主动释放资源以恢复系统继续运行。
 */
static SemHandle g_deadlockReadySem;
static SemHandle g_deadlockGoSem;

static void DeadlockTaskA(uintptr_t semA, uintptr_t semB, uintptr_t doneSem, uintptr_t unused)
{
    (void)unused;

    PRT_Printf("[Deadlock] A: pend A\n");
    (void)PRT_SemPend((SemHandle)semA, OS_WAIT_FOREVER);
    PRT_Printf("[Deadlock] A: got A\n");
    (void)PRT_SemPost(g_deadlockReadySem);
    (void)PRT_SemPend(g_deadlockGoSem, OS_WAIT_FOREVER);
    PRT_Printf("[Deadlock] A: try pend B\n");
    (void)PRT_SemPend((SemHandle)semB, OS_WAIT_FOREVER);
    PRT_Printf("[Deadlock] A: got B (deadlock broken)\n");
    (void)PRT_SemPost((SemHandle)semB);
    (void)PRT_SemPost((SemHandle)semA);
    (void)PRT_SemPost((SemHandle)doneSem);
}

static void DeadlockTaskB(uintptr_t semA, uintptr_t semB, uintptr_t doneSem, uintptr_t unused)
{
    (void)unused;

    PRT_Printf("[Deadlock] B: pend B\n");
    (void)PRT_SemPend((SemHandle)semB, OS_WAIT_FOREVER);
    PRT_Printf("[Deadlock] B: got B\n");
    (void)PRT_SemPost(g_deadlockReadySem);
    (void)PRT_SemPend(g_deadlockGoSem, OS_WAIT_FOREVER);
    PRT_Printf("[Deadlock] B: try pend A\n");
    (void)PRT_SemPend((SemHandle)semA, OS_WAIT_FOREVER);
    PRT_Printf("[Deadlock] B: got A (deadlock broken)\n");
    (void)PRT_SemPost((SemHandle)semA);
    (void)PRT_SemPost((SemHandle)semB);
    (void)PRT_SemPost((SemHandle)doneSem);
}

static void DemoDeadlock(void)
{
    SemHandle semA = 0;
    SemHandle semB = 0;
    SemHandle doneSem = 0;

    PRT_Printf("\n=== Demo3: Deadlock (Circular Wait) ===\n");

    if (PRT_SemCreate(1, &semA) != OS_OK || PRT_SemCreate(1, &semB) != OS_OK) {
        PRT_Printf("[ERR] create semA/semB failed\n");
        return;
    }
    if (PRT_SemCreate(0, &doneSem) != OS_OK) {
        PRT_Printf("[ERR] create doneSem failed\n");
        return;
    }
    if (PRT_SemCreate(0, &g_deadlockReadySem) != OS_OK || PRT_SemCreate(0, &g_deadlockGoSem) != OS_OK) {
        PRT_Printf("[ERR] create readySem failed\n");
        return;
    }

    TskHandle a = 0;
    TskHandle b = 0;
    (void)Lab7CreateTask(&a, DeadlockTaskA, 28, semA, semB, doneSem, 0);
    (void)Lab7CreateTask(&b, DeadlockTaskB, 28, semA, semB, doneSem, 0);

    (void)PRT_SemPend(g_deadlockReadySem, OS_WAIT_FOREVER);
    (void)PRT_SemPend(g_deadlockReadySem, OS_WAIT_FOREVER);
    PRT_Printf("[Deadlock] both tasks hold one resource, release barrier\n");
    (void)PRT_SemPost(g_deadlockGoSem);
    (void)PRT_SemPost(g_deadlockGoSem);

    PRT_Printf("[Deadlock] deadlock formed, force post A/B to break\n");
    (void)PRT_SemPost((SemHandle)semA);
    (void)PRT_SemPost((SemHandle)semB);

    (void)PRT_SemPend(doneSem, OS_WAIT_FOREVER);
    (void)PRT_SemPend(doneSem, OS_WAIT_FOREVER);
    PRT_Printf("[Deadlock] both tasks finished\n");

    (void)PRT_SemDelete(doneSem);
    (void)PRT_SemDelete(g_deadlockReadySem);
    (void)PRT_SemDelete(g_deadlockGoSem);
    (void)PRT_SemDelete(semA);
    (void)PRT_SemDelete(semB);
}

/*
 * Demo 4: 饥饿（Starvation）
 * 在优先级唤醒模式下，高优先级任务不断被唤醒并重新pend，低优先级长期得不到资源。
 */
static volatile U32 g_starveHighCnt;
static volatile U32 g_starveLowCnt;
static SemHandle g_starveAckSem;

static void StarveHighTask(uintptr_t priorSem, uintptr_t rounds, uintptr_t unused2, uintptr_t unused3)
{
    (void)unused2;
    (void)unused3;

    for (U32 i = 0; i < (U32)rounds; i++) {
        (void)PRT_SemPend((SemHandle)priorSem, OS_WAIT_FOREVER);
        g_starveHighCnt++;
        (void)PRT_SemPost(g_starveAckSem);
    }
    PRT_Printf("[Starve] H: done, acquired=%u\n", (U32)g_starveHighCnt);
}

static void StarveLowTask(uintptr_t priorSem, uintptr_t doneSem, uintptr_t unused2, uintptr_t unused3)
{
    (void)unused2;
    (void)unused3;

    (void)PRT_SemPend((SemHandle)priorSem, OS_WAIT_FOREVER);
    g_starveLowCnt++;
    PRT_Printf("[Starve] L: finally acquired once\n");
    (void)PRT_SemPost((SemHandle)doneSem);
}

static void StarvePosterTask(uintptr_t priorSem, uintptr_t rounds, uintptr_t doneSem, uintptr_t unused3)
{
    (void)unused3;

    for (U32 i = 0; i < (U32)rounds; i++) {
        (void)PRT_SemPost((SemHandle)priorSem);
        (void)PRT_SemPend(g_starveAckSem, OS_WAIT_FOREVER);
    }
    PRT_Printf("[Starve] poster: posted %u times, H_acquired=%u, L_acquired=%u\n",
               (U32)rounds, (U32)g_starveHighCnt, (U32)g_starveLowCnt);

    /* 高优先级任务已退出后，再post一次让低优先级获得资源 */
    (void)PRT_SemPost((SemHandle)priorSem);
    (void)PRT_SemPost((SemHandle)doneSem);
}

static void DemoStarvation(void)
{
    const U32 rounds = 5;
    U32 ret;
    SemHandle priorSem = 0;
    SemHandle doneSem = 0;

    PRT_Printf("\n=== Demo4: Starvation (Priority Wakeup) ===\n");

    g_starveHighCnt = 0;
    g_starveLowCnt = 0;

    ret = PRT_SemCreate(0, &doneSem);
    Lab7PrintRet("PRT_SemCreate(doneSem)", ret);
    if (ret != OS_OK) {
        return;
    }
    ret = PRT_SemCreate(0, &g_starveAckSem);
    Lab7PrintRet("PRT_SemCreate(ackSem)", ret);
    if (ret != OS_OK) {
        return;
    }

    ret = OsSemCreate(0, SEM_TYPE_COUNT, SEM_MODE_PRIOR, &priorSem, 0);
    Lab7PrintRet("OsSemCreate(SEM_MODE_PRIOR)", ret);
    if (ret != OS_OK) {
        return;
    }

    TskHandle high = 0;
    TskHandle low = 0;
    TskHandle poster = 0;
    (void)Lab7CreateTask(&high, StarveHighTask, 5, priorSem, rounds, 0, 0);
    (void)Lab7CreateTask(&low, StarveLowTask, 6, priorSem, doneSem, 0, 0);
    (void)Lab7CreateTask(&poster, StarvePosterTask, 10, priorSem, rounds, doneSem, 0);

    (void)PRT_SemPend(doneSem, OS_WAIT_FOREVER); /* 等待低优先级获得一次 */
    (void)PRT_SemPend(doneSem, OS_WAIT_FOREVER); /* 等待poster结束 */

    (void)PRT_SemDelete(priorSem);
    (void)PRT_SemDelete(g_starveAckSem);
    (void)PRT_SemDelete(doneSem);
}

static void Lab7DemoDriver(uintptr_t p1, uintptr_t p2, uintptr_t p3, uintptr_t p4)
{
    (void)p1;
    (void)p2;
    (void)p3;
    (void)p4;

    DemoSemDelete();
    DemoRaceCondition();
    DemoDeadlock();
    DemoStarvation();

    PRT_Printf("\n=== Lab7 demos done ===\n");
    while (1) {
    }
}

void Lab7DemoInit(void)
{
    TskHandle driver = 0;
    Lab7PrintRet("create/resume Lab7DemoDriver", Lab7CreateTask(&driver, Lab7DemoDriver, 50, 0, 0, 0, 0));
}
