# Lab8：启用 TTBR1，将外设映射到高半区

## 实验目标
- 启用 EL1 的 TTBR1 翻译区间，把外设（UART、GIC）映射到虚拟地址高半区；
- 串口与 GIC 的寄存器访问改用高地址，系统仍能正常打印并工作。

本实验面向 AArch64（QEMU `virt,gic-version=3`）的 Stage-1 地址翻译机制：低地址通常走 `TTBR0_EL1`，高地址走 `TTBR1_EL1`。要让高地址能被正确翻译，关键是：
- 页表中要存在“高虚拟地址 -> 外设物理地址”的映射；
- `TCR_EL1` 必须同时配置好 TTBR0/TTBR1 的 `TxSZ/TGx/SHx/ORGNx/IRGNx` 等字段。

## 关键设计
### 1) 选择一个高半区 MMIO 基址
在 `lab8/src/include/cpu_config.h` 增加：
- `OS_IO_VIRT_BASE`：高半区映射基址（本实验使用 `0xFFFFFFF000000000ULL`）
- `UART_BASE_ADDR_VIRT`、`OS_GIC_BASE_ADDR_VIRT`：外设的高虚拟地址

说明：`OS_IO_VIRT_BASE` 需要落在“canonical 的高半区”范围内（对 48-bit VA，需满足 bit47=1 且高位符号扩展正确）。截图里“高位多少个 f”与 MMU 配置有关，本实验按 48-bit VA 的常见用法选择了 `0xFFFFFFF000000000`。

### 2) 页表映射：virt != phys
在 `lab8/src/bsp/mmu.c` 的 `g_mem_map_info` 中：
- Image 仍做恒等映射（`virt=phys=0x40000000`）
- GIC/UART 做高地址映射：
  - `virt=MMU_GIC_ADDR(高)`，`phys=MMU_GIC_PHYS_ADDR(0x08000000)`
  - `virt=MMU_UART_ADDR(高)`，`phys=MMU_UART_PHYS_ADDR(0x09000000)`

### 3) 正确配置 TCR_EL1（启用 TTBR1）
在 `lab8/src/include/mmu.h` 补全 TTBR1 相关宏（`TCR_T1SZ/TCR_TG1_* / IRGN1/ORGN1/SH1`）。

在 `lab8/src/bsp/mmu.c`：
- `mmu_get_tcr()` 同时计算 `max_virt` 与 `max_phys`：
  - `IPS` 必须由最大**物理**地址决定（不能用虚拟地址，否则高虚拟地址会把 IPS 误判到硬件不支持的档位）
  - `va_bits` 由最大**虚拟**地址决定（本实验因引入高地址，最终会选择 48-bit VA）
- 同时设置 `TCR_T0SZ(va_bits)` 与 `TCR_T1SZ(va_bits)`，并配置 TG1/SH1/IRGN1/ORGN1，使 TTBR1 区间可用。

另外：原代码中 `TCR_EL1_RSVD` 会占用 `TCR_EL1[31]`（实际上这是 `TG1` 的一部分），会把 `TG1` 编码破坏成非法值，导致高半区翻译失败。本实验在 `lab8/src/include/mmu.h` 将 `TCR_EL1_RSVD` 置为 `0`，并显式设置 `TCR_TG1_*`。

## 外设访问改造
- 串口：`lab8/src/bsp/print.c` 把 `UART_0_REG_BASE` 改为 `UART_BASE_ADDR_VIRT`，从而通过 TTBR1 高地址访问 PL011。
- GIC：`lab8/src/main.c` 调用 `OsGicConfigRegister()` 时，基址改为 `OS_GIC_BASE_ADDR_VIRT`；同时 `lab8/src/include/cpu_config.h` 中与 GIC 相关的寄存器宏改为基于 `OS_GIC_BASE_ADDR_VIRT` 计算。

## 构建与运行
1) 构建：
- `cd lab8 && sh ./makeMiniEuler.sh`

2) QEMU 运行（示例）：
```bash
qemu-system-aarch64 \
  -machine virt,gic-version=3 \
  -m 1024M -cpu cortex-a53 -nographic \
  -kernel build/miniEuler.elf
```

3) 预期现象：
- 串口能正常打印 `boot...` 以及后续 ASCII 图案；
- 任务与中断相关逻辑可继续运行（持续输出 task/IDLE 等信息），证明高地址 UART/GIC 访问与 TTBR1 翻译生效。

## 代码改动汇总
- `lab8/src/include/mmu.h`：补全 TTBR1 的 TCR 宏；修正 `TCR_EL1_RSVD` 不应占用 TG1 位域
- `lab8/src/bsp/mmu.c`：外设高地址映射；`TCR_EL1` 同时配置 TTBR0/TTBR1；IPS 用物理地址上界计算
- `lab8/src/include/cpu_config.h`：新增高半区虚拟地址基址与 UART/GIC 虚拟基址；GIC 相关寄存器宏改用虚拟基址
- `lab8/src/bsp/print.c`：UART 寄存器基址改用高虚拟地址
- `lab8/src/main.c`：GIC 基址配置改用高虚拟地址

