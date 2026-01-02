#include "prt_typedef.h"
#include "os_exc_armv8.h"

extern void TryPutc(unsigned char ch);

#if defined(__aarch64__)
#define GENERAL_REGS_ONLY __attribute__((target("general-regs-only")))
#else
#define GENERAL_REGS_ONLY
#endif

static GENERAL_REGS_ONLY void ExcPutc(char ch)
{
    TryPutc((unsigned char)ch);
}

static GENERAL_REGS_ONLY void ExcPuts(const char *s)
{
    if (s == NULL) {
        return;
    }
    while (*s != '\0') {
        ExcPutc(*s++);
    }
}

static GENERAL_REGS_ONLY void ExcPutHexU64(U64 v)
{
    static const char kHex[] = "0123456789abcdef";
    ExcPuts("0x");
    for (int shift = 60; shift >= 0; shift -= 4) {
        ExcPutc(kHex[(v >> (unsigned)shift) & 0xFULL]);
    }
}

static GENERAL_REGS_ONLY uintptr_t ExcRegX(const struct ExcRegInfo *excRegs, unsigned int regNum)
{
    if (excRegs == NULL || regNum >= XREGS_NUM) {
        return 0;
    }
    return excRegs->xregs[(XREGS_NUM - 1U) - regNum]; // x0在高地址，x30在低地址
}

static GENERAL_REGS_ONLY void ExcDumpRegs(U32 excType, const struct ExcRegInfo *excRegs)
{
    if (excRegs == NULL) {
        ExcPuts("EXC: null frame\n");
        return;
    }

    ExcPuts("\n=== EXCEPTION ===\n");
    ExcPuts("vecId="); ExcPutHexU64((U64)excType);
    ExcPuts(" frame="); ExcPutHexU64((U64)(uintptr_t)excRegs);
    ExcPuts("\n");

    ExcPuts("ELR="); ExcPutHexU64((U64)excRegs->elr);
    ExcPuts(" SPSR="); ExcPutHexU64((U64)excRegs->spsr);
    ExcPuts("\n");
    ExcPuts("FAR="); ExcPutHexU64((U64)excRegs->far);
    ExcPuts(" ESR="); ExcPutHexU64((U64)excRegs->esr);
    ExcPuts("\n");

    U32 ec = (U32)((excRegs->esr >> 26) & 0x3fU);
    U32 il = (U32)((excRegs->esr >> 25) & 0x1U);
    U32 iss = (U32)(excRegs->esr & 0x01ffffffU);
    ExcPuts("ESR.EC="); ExcPutHexU64((U64)ec);
    ExcPuts(" IL="); ExcPutHexU64((U64)il);
    ExcPuts(" ISS="); ExcPutHexU64((U64)iss);
    ExcPuts("\n");

    ExcPuts("x0="); ExcPutHexU64((U64)ExcRegX(excRegs, 0));
    ExcPuts(" x1="); ExcPutHexU64((U64)ExcRegX(excRegs, 1));
    ExcPuts(" x2="); ExcPutHexU64((U64)ExcRegX(excRegs, 2));
    ExcPuts(" x3="); ExcPutHexU64((U64)ExcRegX(excRegs, 3));
    ExcPuts("\n");
    ExcPuts("x8="); ExcPutHexU64((U64)ExcRegX(excRegs, 8));
    ExcPuts(" x29="); ExcPutHexU64((U64)ExcRegX(excRegs, 29));
    ExcPuts(" x30="); ExcPutHexU64((U64)ExcRegX(excRegs, 30));
    ExcPuts("\n");

    const uintptr_t *words = (const uintptr_t *)excRegs;
    ExcPuts("frame[0..7]:\n");
    for (int i = 0; i < 8; i++) {
        ExcPuts("  [");
        ExcPutHexU64((U64)(uintptr_t)(&words[i]));
        ExcPuts("] = ");
        ExcPutHexU64((U64)words[i]);
        ExcPuts("\n");
    }
}

static GENERAL_REGS_ONLY void ExcHang(void)
{
    for (;;) {
        __asm__ __volatile__("wfe" ::: "memory");
    }
}

// ExcRegInfo 格式与 OsExcDispatch 中寄存器存储顺序对应
GENERAL_REGS_ONLY void OsExcHandleEntry(U32 excType, struct ExcRegInfo *excRegs)
{
    ExcDumpRegs(excType, excRegs);
    ExcHang();
}

static GENERAL_REGS_ONLY void MyFirstSyscall(const char *str)
{
    ExcPuts("syscall(1): ");
    ExcPuts(str);
    ExcPuts("\n");
}

// ExcRegInfo 格式与 OsExcDispatchFromLowEl 中寄存器存储顺序对应
GENERAL_REGS_ONLY void OsExcHandleFromLowElEntry(U32 excType, struct ExcRegInfo *excRegs)
{
    if (excRegs == NULL) {
        ExcPuts("EXC: null frame\n");
        ExcHang();
    }
    U32 excClass = (U32)((excRegs->esr & 0xfc000000U) >> 26);
    if (excClass == 0x15U) { // SVC instruction execution in AArch64 state
        ExcPuts("\n=== SVC ===\n");
        ExcDumpRegs(excType, excRegs);

        U64 syscallNum = (U64)ExcRegX(excRegs, 8);
        uintptr_t param0 = ExcRegX(excRegs, 0);
        ExcPuts("syscallNum="); ExcPutHexU64(syscallNum);
        ExcPuts(" param0="); ExcPutHexU64((U64)param0);
        ExcPuts("\n");

        switch ((U32)syscallNum) {
            case 1U:
                MyFirstSyscall((const char *)param0);
                break;
            default:
                ExcPuts("Unimplemented syscall.\n");
                break;
        }
        return;
    }

    ExcDumpRegs(excType, excRegs);
    ExcHang();
}
