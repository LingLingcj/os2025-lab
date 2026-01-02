# Lab7 Semaphore Delete & Concurrency Demos

## 需求概览
- 作业1：实现信号量删除操作并进行验证
- 作业2：各种并发问题模拟，至少 3 种

## 作业1：信号量删除（`PRT_SemDelete`）
### 行为约定
`prt_sem.h` 中对删除接口的描述是：
- 删除指定信号量；
- **若有任务阻塞在该信号量上，则删除失败**。

### 实现位置与要点
- 实现函数：`PRT_SemDelete`
- 关键文件：`lab7/src/kernel/sem/prt_sem_init.c`
- 关键逻辑：
  - 句柄范围检查（`semHandle < g_maxSem`）
  - 控制块状态检查（`semStat != OS_SEM_UNUSED`）
  - 阻塞队列检查（`semList` 非空则返回 `OS_ERRNO_SEM_PENDED`）
  - 清理控制块字段并回收到 `g_unusedSemList`

### 验证方式
`lab7/src/lab7_demo.c` 的 `DemoSemDelete()` 做了两次删除验证：
1. 创建计数为 0 的信号量 `sem`，启动高优先级任务对其 `PRT_SemPend(OS_WAIT_FOREVER)` 形成阻塞；
2. driver 任务调用 `PRT_SemDelete(sem)`，预期返回 `OS_ERRNO_SEM_PENDED`；
3. driver `PRT_SemPost(sem)` 唤醒阻塞任务，等待其退出；
4. 再次调用 `PRT_SemDelete(sem)`，预期返回 `OS_OK`；
5. 第三次删除同一 handle，预期返回 `OS_ERRNO_SEM_INVALID`。

## 作业2：并发问题模拟（至少 3 种）
所有 demo 由 `lab7/src/lab7_demo.c` 的 `Lab7DemoDriver()` 顺序触发；不修改 `main()` 的函数形式，仅在 `lab7/src/main.c` 中调用 `Lab7DemoInit()` 来创建 demo driver 任务。

### 1) 竞态条件（Lost Update）
- 入口：`DemoRaceCondition()`
- 思路：用信号量强制构造“两个任务先读后写”的交错：
  - Task1/Task2 在每轮都先读取共享变量，再互相同步后写回；
  - 两边写回基于同一个旧值，导致一次迭代只增加 1（而不是 2）。
- 现象：打印 `expected` 与 `actual`，`actual < expected` 即为丢失更新。

### 2) 死锁（Circular Wait）
- 入口：`DemoDeadlock()`
- 资源：`semA` / `semB`（初始计数为 1）
- 思路：
  - TaskA 先拿 `semA`，TaskB 先拿 `semB`；
  - barrier 放行后，A 再等 `semB`、B 再等 `semA`，形成循环等待；
  - demo 中由 driver 任务 `post semA/semB` 进行“外部干预”以恢复系统继续运行。

### 3) 饥饿（Starvation / Priority Wakeup）
- 入口：`DemoStarvation()`
- 思路：
  - 使用内部接口 `OsSemCreate(..., SEM_MODE_PRIOR, ...)` 创建“按优先级唤醒”的信号量；
  - 高优先级任务被反复唤醒并重新 `pend`，低优先级长期拿不到资源；
  - 等高优先级任务结束后，再额外 `post` 让低优先级获得一次，观察“长期等待后才拿到”的饥饿现象。

## 构建与运行
1. 构建：
   - `cd lab7 && sh ./makeMiniEuler.sh`
2. QEMU（示例）：
   ```bash
   qemu-system-aarch64 \
     -machine virt,gic-version=3 \
     -m 1024M -cpu cortex-a53 -nographic \
     -kernel build/miniEuler.elf
   ```
3. 观察串口输出：
   - Demo1 会打印 `PRT_SemDelete` 在“有阻塞/无阻塞”两种情况下的返回值；
   - Demo2/3/4 会分别打印竞态/死锁/饥饿的关键现象与统计。

