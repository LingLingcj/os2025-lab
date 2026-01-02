# lab5 2.5 作业说明文档

> 说明：这个实验运行在 AArch64 架构上，用 QEMU 的 `virt` 虚拟机模拟。咱们用的是 GICv3 中断控制器（通过 `ICC_*_EL1` 系统寄存器来操作）。
> 作业题目里提到的是 GICv2.0 规范（第 4.3/4.4 章讲分发器和 CPU 接口寄存器），但我们这里用的是 GICv3。概念都是一样的，就是寄存器名字不太一样。

### GICv2 章节与本实验实现对照（便于对照 4.3/4.4）

| 规范章节（GICv2） | GICv2 寄存器 | GICv3 对应 | 本实验代码位置 |
|---|---|---|---|
| 4.3.1 | `GICD_CTLR` | `GICD_CTLR` | `lab5/src/bsp/hwi_init.c` `OsSicdInit()` |
| 4.4.1 | `GICC_CTLR` | `ICC_IGRPEN1_EL1`（+`ICC_*` 体系） | `lab5/src/bsp/hwi_init.c` `OsSiccEnableGroup1()` |
| 4.4.2 | `GICC_PMR` | `ICC_PMR_EL1` | `lab5/src/bsp/hwi_init.c` `OsSiccCfgPriorityMask()` |
| 4.4.3 | `GICC_BPR` | `ICC_BPR1_EL1` | `lab5/src/bsp/hwi_init.c` `OsSiccCfgIntPreempt()` |

## 作业 1：分析 `OsHwiInit()`（本实验对应 `lab5/src/bsp/hwi_init.c`）

### 1.1 初始化目标

`OsHwiInit()` 这个函数的目的很简单：让 GIC（中断控制器）配置好，让 CPU 能正常收到中断，并且能按优先级和分组来转发中断。主要做这几件事：

- **唤醒 Redistributor**（每个核心独有的部分）：把它从睡眠状态唤醒，配置好 SGI/PPI（核心私有中断）属于哪个安全组；
- **配置 CPU Interface**：通过 `ICC_*_EL1` 寄存器打开接口、开启 Group1 中断、设置优先级门槛；
- **配置 Distributor**（全局共享的部分）：开启 Affinity routing（中断路由）、允许 Group1NS 中断转发，配置 SPI（共享外设中断）的分组；

代码路径（简化）：

- `OsHwiInit()`
  - `OsSicInitLocal()`：初始化当前核心的 GICR 和 CPU Interface，把中断号 < 32 的（SGI/PPI）都设置成 Group1NS
  - `OsSicInitGlobal()`（只有 core0 执行）：初始化全局的 GICD，把中断号 >= 32 的（SPI）设置成 Group1NS

### 1.2 关键步骤与对应寄存器/语义

#### (1) GICR 唤醒：`OsSicrInit()`

- 寄存器：`GICR_WAKER`
- 操作：清 `SleepReq`，并轮询 `ChildrenAsleep/IsSleep` 直到为 0
- 作用：确保 redistributor 已可访问；否则后续对 GICR_SGI/PPI 区域寄存器写入可能无效。

#### (2) 配置 SGI/PPI 的 Group：`OsSicrSetIntGroup()`

- 寄存器：`GICR_IGROUPR0`、`GICR_IGRPMODR0`
- 操作：根据 `SIC_GROUP_G1NS`（实验使用）设置：
  - `IGROUPR0` 对应 bit 置 1（Group1NS）
  - `IGRPMODR0` 对应 bit 置 0（非 Group1S）
- 作用：把 SGI/PPI 归入非安全 Group1，使其通过 `ICC_IGRPEN1_EL1` 控制转发。

#### (3) 打开 System Register Interface：`OsSiccEnableSre()`

- 寄存器：`ICC_SRE_EL1`
- 操作：设置 `SRE/DFB/DIB/PRT`
- 作用：允许 EL1 通过 `MRS/MSR ICC_*_EL1` 访问 CPU Interface（代替 GICv2 的 `GICC_*` MMIO 接口）。

#### (4) 配置抢占/分组：`OsSiccCfgIntPreempt()`

- 寄存器：`ICC_BPR1_EL1`
- 操作：设置 Binary Point
- 作用：决定 Group1 的优先级字段如何拆分为抢占优先级/子优先级（本实验保持默认 0）。

#### (5) 使能 Group1 中断：`OsSiccEnableGroup1()`

- 寄存器：`ICC_IGRPEN1_EL1`
- 操作：写 1
- 作用：允许 Group1 中断转发到 CPU（类似 GICv2 的 `GICC_CTLR.EnableGrp1`）。

#### (6) 设置优先级屏蔽：`OsSiccCfgPriorityMask()`

- 寄存器：`ICC_PMR_EL1`
- 操作：设置 `PMR`（本实验设为 `0xF8`）
- 作用：屏蔽低优先级中断（数值越大放行越多）；若阈值过低可能导致看似“中断不来”。

#### (7) 初始化 Distributor：`OsSicdInit()` + `OsSicdSetIntGroup()`

- 寄存器：`GICD_CTLR`、`GICD_IGROUPR*`、`GICD_IGRPMODR*`
- 操作：
  - 配置 `ARE_NS/ARE_S`，开启 `EnableGrp1NS`；
  - 把 SPI（`intId >= 32`）设置为 Group1NS；
- 作用：允许 SPI 通过 distributor 转发，并采用 affinity routing 路由到目标核。

## 作业 2：分析 `OsGicEnableInt()` 与 `OsGicClearInt()`（本实验在 `lab5/src/kernel/hwi/prt_gic_init.c`）

### 2.1 `OsGicEnableInt(U32 intId)`

分支逻辑：

- `intId <= 31`：SGI/PPI（含 NNSPI 的兼容范围），调用 `OsGicrEnableInt(coreId, intId)`
  - 写寄存器：`GICR_ISENABLER0` 对应 bit 写 1
  - 语义：使能本核私有中断
- `32 <= intId <= 1019`：SPI，调用 `OsGicdEnableInt(intId)`
  - 写寄存器：`GICD_ISENABLERn` 对应 bit 写 1
  - 语义：使能全局共享中断

注意点：

- ISENABLER 写 1 生效、写 0 无效；对应的去使能用 ICENABLER。
- 代码里通过 `OsGicSetReg(base, 32, intId, 1)` 计算寄存器偏移并写 bit。

### 2.2 `OsGicClearInt(U32 intId)`

实现语义：清除 GIC 侧 pending 位（外设侧的中断源需另外清除）。

- `intId <= 31`：写 `GICR_ICPENDR0` 清 pending
- `intId >= 32`：写 `GICD_ICPENDR0/ICPENDRn` 清 pending

注意点：

- “清 pending”不等于“EOI”：EOI 是清 active 状态并推进中断生命周期（由 `OsHwiClear()` 写 `ICC_EOIR1_EL1` 完成）。
- 对于边沿触发外设，中断 pending 可能由外设再次置位；因此常见做法是“先屏蔽/清外设源，再 EOI”。

## 作业 3：定时器中断从产生到处理的完整流程

### 3.0 实验环境配置

咱们用的是 QEMU 的 `virt` 虚拟机，GICv3 的地址映射是：
- `GICD`（分发器）基地址：`0x08000000`
- `GICR`（重分发器）基地址：`0x080A0000`（所以偏移量 `gicrOffset=0x0A0000`）
- `GICR` 每个核心的间距（stride）：`0x20000`

这些配置都在 `lab5/src/include/cpu_config.h` 里定义好了。

### 3.1 完整流程（以定时器 PPI 30 为例）


1. **定时器倒计时到 0**：Generic Timer 的 `CNTP_TVAL` 寄存器减到 0，产生 PPI 30 号中断
2. **GICR 检查中断**：看看这个中断是否使能、属于哪个组、优先级够不够
3. **送到 CPU**：通过 CPU Interface 把 IRQ 信号发给 CPU
4. **CPU 跳转到中断向量**：从 `VBAR_EL1 + 0x280` 跳到 `OsHwiDispatcher`
5. **读中断号并确认**：读 `ICC_IAR1_EL1` 寄存器，拿到中断号，同时状态从 PENDING 变成 ACTIVE
6. **调用 Tick 处理函数**：`OsTickDispatcher()` 把 `g_uniTicks` 加 1，重新装载定时器
7. **发送 EOI**：写 `ICC_EOIR1_EL1`，告诉 GIC "我处理完了"，清掉 ACTIVE 状态
8. **返回**：执行 `eret` 指令返回，等下次中断

### 3.2 代码里的关键位置

- **中断向量表**：在 `lab5/src/bsp/prt_vector.S` 里
  - `VBAR_EL1 + 0x280`（当前 EL，IRQ 类型）会跳到 `OsHwiDispatcher`
  
- **中断确认和结束**：
  - `OsHwiNumGet()`：读 `ICC_IAR1_EL1` 确认中断，拿到中断号和一些状态信息（IAR）
  - `OsHwiClear(iar)`：写 `ICC_EOIR1_EL1` 发送 EOI
  - **注意**：处理时要用 `iar & GIC_INT_ID_MASK` 提取出真正的中断号，但 EOI 时要写回完整的 `iar` 值
  
- **Tick 处理**：在 `lab5/src/kernel/tick/prt_tick.c` 的 `OsTickDispatcher()` 里
  - 把 `g_uniTicks` 加 1（记录滴答数）
  - 重新设置 `CNTP_TVAL_EL0`（装载下次的倒计时值）
  - 重新使能 `CNTP_CTL_EL0`（让定时器继续跑）

### 3.3 测试

**编译**：

```bash
cd lab5 && bash makeMiniEuler.sh
```

**运行**（注意必须加 `gic-version=3` 参数）：

```bash
qemu-system-aarch64 -machine virt,gic-version=3 -m 1024M -cpu cortex-a53 -nographic -kernel build/miniEuler.elf -s
```

或者直接运行脚本：

```bash
bash run_qemu.sh
```

**观察**：

在 `lab5/src/main.c` 里，程序会每秒打印一次：
- `hwiCount`：中断处理的总次数
- `tick`：`g_uniTicks` 的值（系统滴答计数）

如果这两个数字在不断增加，说明定时器中断正常工作了！

**典型输出**：

```
Starting lab5...
GIC config: GICD=0x8000000 GICR_OFF=0xa0000 STRIDE=0x20000
lab5: wait first tick interrupt...
tick=1 hwiCount=1 lastIrq=30 lastIAR=0x1e

Timer interrupt working! Printing tick count every second:
tick=100 hwiCount=100
tick=200 hwiCount=200
tick=300 hwiCount=300
...
```

## 作业 4（可选）：UniProton Pro 的 GIC 中断处理思路


- **更完整的中断生命周期**：要管理 pending/active 状态、支持中断嵌套和抢占、精细配置优先级和路由，还要处理核间中断（IPI/SGI）；

- **更强的可扩展性**：提供中断注册/注销接口、维护中断号到处理函数的映射表、支持多个设备共享同一个中断号、提供统计和调试信息；

- **多核协同**：每个核心都要初始化自己的 GICR，GICD 只需全局初始化一次，SGI 要能正确路由到指定核心；

- **和内核其他部分配合**：Tick 中断会触发任务调度、软定时器、时间片轮转等一堆内核机制，硬中断处理完后还可能要处理软中断（延迟任务）。

总之，真实系统里的中断处理要考虑的东西多得多，但核心思路和咱们这个实验是一样的。
