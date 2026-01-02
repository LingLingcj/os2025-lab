# Lab6 Scheduling Enhancements

## 需求概览
- 作业1：优化优先级调度，避免线性遍历查找最高优先级任务。
- 作业2：实现分时（时间片）调度，同优先级任务轮转执行。

## 方案与实现
- **就绪队列重构**：
  - 引入 `TagOsRunQue` 结构，包含 64 级优先级的就绪链表与 `readyBitmap` 位图。
  - 通过 `__builtin_ctzll` 在 O(1) 时间定位最高优先级就绪任务，取代原先的线性遍历。
  - 在任务入队/出队时维护位图，空队列自动清零对应 bit。
- **时间片调度**：
  - 为任务控制块新增 `timeSlice` 字段，配置默认时间片 `OS_TIME_SLICE_TICKS`（当前为 10 tick，可在 `include/prt_config.h` 调整）。
  - Tick 中断调用 `OsSchedTimeTick`，对当前运行任务的时间片递减；耗尽后将该任务移至同优先级队尾并设置调度请求，实现同优先级轮转。
  - 在任务入队、上下文切换、首次调度时重置时间片。

## 关键改动文件
- 调度核心：
  - `include/prt_task_external.h`: 引入位图就绪队列、时间片字段、O(1) 最高优先级选择。
  - `include/prt_amp_task_internal.h`: 入队/出队维护位图与时间片。
  - `kernel/sched/prt_sched_single.c`: 时间片递减、轮转逻辑，切换时重置时间片。
- Tick 驱动：
  - `kernel/tick/prt_tick.c`: Tick 中断触发时间片调度。
- 配置：
  - `include/prt_config.h`: 增加 `OS_TIME_SLICE_TICKS`。

## 验证思路
1. 重新构建：`cd lab6 && sh ./makeMiniEuler.sh`（已通过）。
2. 运行 QEMU：
   ```bash
   qemu-system-aarch64 \
     -machine virt,gic-version=3 \
     -m 1024M -cpu cortex-a53 -nographic \
     -kernel build/miniEuler.elf -s
   ```
3. 观察输出：
   - 应看到启动 banner 与任务打印。
   - 创建两个相同优先级的测试任务时，打印应交替出现，体现时间片轮转。
4. 如需调整轮转快慢，修改 `OS_TIME_SLICE_TICKS` 后重建。

## 后续可选优化
- 为不同优先级设置独立时间片长度。
- 在空闲任务上省略入队，进一步精简位图维护。
- 增加统计信息（上下文切换计数、时间片耗尽次数）便于调试。
