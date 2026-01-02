# lab4 2.3 作业说明文档

## 1. 内联汇编里 Clobbers 的用途是什么

在 GCC Extended ASM 里，`clobbers`（破坏描述）用于告诉编译器：这段汇编除了显式的输出操作数以外，还会“额外修改/影响”哪些机器状态。编译器据此做两件事：

- 不再假设被声明的寄存器/标志位/内存内容在 asm 前后保持不变。
- 在寄存器分配与指令重排时，避免把仍需使用的值放到会被这段 asm 破坏的寄存器里，并在必要时做保存/恢复或重新加载。

常见 clobber 类型：

- 通用寄存器：例如 AArch64 的 `"x0"`, `"x1"`，表示 asm 会改写这些寄存器。
- `cc`：表示 asm 会改写条件码（NZCV），编译器不会把依赖 flags 的代码与该 asm 错误重排。
- `memory`：表示 asm 可能读写未知内存（或对内存顺序有副作用）。它会阻止编译器把内存访问跨越该 asm 重排（相当于对编译器的“内存屏障”）。

本实验 `lab4/src/main.c` 的 `OS_EMBED_ASM(...)` 里，汇编显式改写了 `x0/x1/x8`，并写系统寄存器（`SPSR_EL1/ELR_EL1`）再 `eret` 切换异常级；因此需要 clobber 告诉编译器这些寄存器与内存语义不可被假设为不变。

## 2.（禁用 FPU 前）异常入栈/出栈处理流程图

下面流程对应 `lab4/src/bsp/prt_vector.S` 的 `EXC_HANDLE -> OsExcDispatch/OsExcDispatchFromLowEl`：

```mermaid
graph TD
    A[SVC 0 指令执行] --> B[CPU 触发同步异常]
    B --> C[跳转到 VBAR_EL1 + 0x400]
    C --> D[执行 EXC_HANDLE 8 OsExcDispatchFromLowEl]
    D --> E[SAVE_EXC_REGS 保存上下文]
    E --> F[读取异常信息寄存器]
    F --> G[调用 OsExcHandleFromLowElEntry]
    G --> H[C 函数处理异常]
    H --> I[恢复异常寄存器]
    I --> J[RESTORE_EXC_REGS 恢复上下文]
    J --> K[eret 返回 EL0]
    
    F -.设置参数.-> G
    style F fill:#f9f,stroke:#333
    style G fill:#bbf,stroke:#333
```

说明：

- “禁用 FPU”指未在 `CPACR_EL1.FPEN` 打开 EL0/EL1 的 FP/SIMD 访问权限时，编译器生成的 FP/SIMD 指令会触发同步异常（常见为 `ESR_EL1.EC = 0x07` 的 FP/SIMD access trap）。此时 `PRT_Printf` 可能无法工作。
- 为了在禁用 FPU 时仍能观察异常现场，`lab4/src/bsp/prt_exc.c` 使用 `TryPutc` 直接串口输出寄存器与栈帧信息，避免再次进入 `PRT_Printf` 引发嵌套异常。

## 3. 从异常向量表到 `eret` 前：栈/内存变化与关键字段含义

### 3.1 栈帧是如何形成的

异常入口处先执行 `SAVE_EXC_REGS`，把通用寄存器保存到栈上；随后 `OsExcDispatch`/`OsExcDispatchFromLowEl` 读取系统寄存器并继续压栈：

- `ELR_EL1`：异常返回地址（返回到哪条指令继续执行）。
- `SPSR_EL1`：保存异常发生前的 `PSTATE`（DAIF 屏蔽位、当前 EL、SP 选择等状态）。
- `FAR_EL1`：Fault Address Register，发生地址相关异常（如 Data Abort）时记录故障虚拟地址；对某些异常类型该值可能无意义。
- `ESR_EL1`：Exception Syndrome Register，记录异常类别（EC）、指令长度（IL）、以及具体原因（ISS）。

压栈后的内存布局与 `lab4/src/include/os_exc_armv8.h` 的 `struct ExcRegInfo` 对齐一致：

```
sp -> elr
      spsr
      far
      esr
      xzr
      x30
      x29
      ...
      x0
```

其中 `xregs[0..30]` 的约定是：`xregs[0]=x30 ... xregs[30]=x0`（即从 x30 到 x0 的逆序保存）。

### 3.2 关键字段（err/far/spsr/elr）的含义

- `err`：实验描述里的 `err` 通常对应 `ESR_EL1`（本代码里字段名是 `esr`）。
  - `ESR_EL1[31:26] EC`：异常类型编码，例如：
    - `0x15`：AArch64 的 SVC（系统调用）同步异常。
    - `0x07`：FP/SIMD access trap（FPU/NEON 未使能或被 trap 时常见）。
  - `ESR_EL1[24:0] ISS`：与 EC 对应的更细节原因（如 Data Abort 原因、SVC immediate 等）。
- `far`：`FAR_EL1`，故障地址。对 instruction/data abort 这类“地址相关异常”非常关键；对 SVC 这类异常一般不需要它。
- `spsr`：`SPSR_EL1`，保存异常发生前的处理器状态（可用来判断当时的 EL、是否屏蔽中断、AArch64/AArch32 状态等）。
- `elr`：`ELR_EL1`，异常返回地址。异常处理结束后 `eret` 以它作为返回 PC。

### 3.3 观察与记录（推荐步骤）

1. （可选）在 `lab4/src/bsp/start.S` 临时注释/去掉 `Enable_FPU` 段，使 `CPACR_EL1.FPEN` 不被设置，然后重新编译运行。
2. 运行后若 `PRT_Printf` 触发异常，串口会输出异常向量号、`ELR/SPSR/FAR/ESR` 与部分通用寄存器，以及异常栈帧开头 8 个 64-bit word（见 `lab4/src/bsp/prt_exc.c` 的 `ExcDumpRegs`）。
3. 若使用 gdb 调试：
   - 在 `OsVectorTable` 对应入口或 `OsExcDispatch` 下断点；
   - 观察 `sp` 变化：先保存 x0~x30，再压入 `far/esr`、`elr/spsr`；
   - 对照 `struct ExcRegInfo` 验证每个字段在栈上的偏移与内容。

