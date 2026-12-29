/* SPDX-License-Identifier: MIT */
    .text

/* uint64_t openkrw_arch_at_s1e1r(uint64_t va) */
    .p2align 2
    .globl _openkrw_arch_at_s1e1r
_openkrw_arch_at_s1e1r:
    bti     c
    mrs     x9, daif
    msr     daifset, #2
    at      s1e1r, x0
    isb
    mrs     x0, par_el1
    msr     daif, x9
    ret

/* uint64_t openkrw_arch_at_s1e1w(uint64_t va) */
    .p2align 2
    .globl _openkrw_arch_at_s1e1w
_openkrw_arch_at_s1e1w:
    bti     c
    mrs     x9, daif
    msr     daifset, #2
    at      s1e1w, x0
    isb
    mrs     x0, par_el1
    msr     daif, x9
    ret

/* Width-exact MMIO reads */
    .p2align 2
    .globl _openkrw_arch_mmio_read8
_openkrw_arch_mmio_read8:
    bti     c
    ldrb    w0, [x0]
    dsb     sy
    ret

    .p2align 2
    .globl _openkrw_arch_mmio_read16
_openkrw_arch_mmio_read16:
    bti     c
    ldrh    w0, [x0]
    dsb     sy
    ret

    .p2align 2
    .globl _openkrw_arch_mmio_read32
_openkrw_arch_mmio_read32:
    bti     c
    ldr     w0, [x0]
    dsb     sy
    ret

    .p2align 2
    .globl _openkrw_arch_mmio_read64
_openkrw_arch_mmio_read64:
    bti     c
    ldr     x0, [x0]
    dsb     sy
    ret

/* Width-exact MMIO writes */
    .p2align 2
    .globl _openkrw_arch_mmio_write8
_openkrw_arch_mmio_write8:
    bti     c
    dsb     sy
    strb    w1, [x0]
    dsb     sy
    ret

    .p2align 2
    .globl _openkrw_arch_mmio_write16
_openkrw_arch_mmio_write16:
    bti     c
    dsb     sy
    strh    w1, [x0]
    dsb     sy
    ret

    .p2align 2
    .globl _openkrw_arch_mmio_write32
_openkrw_arch_mmio_write32:
    bti     c
    dsb     sy
    str     w1, [x0]
    dsb     sy
    ret

    .p2align 2
    .globl _openkrw_arch_mmio_write64
_openkrw_arch_mmio_write64:
    bti     c
    dsb     sy
    str     x1, [x0]
    dsb     sy
    ret

/* void openkrw_arch_cache_flush_exec(uint64_t addr, uint64_t size) */
    .p2align 2
    .globl _openkrw_arch_cache_flush_exec
_openkrw_arch_cache_flush_exec:
    bti     c
    cbz     x1, Lcache_done
    add     x2, x0, x1
    mrs     x3, ctr_el0

    /* D-cache line size = 4 << ((ctr_el0 >> 16) & 0xf) */
    ubfx    x4, x3, #16, #4
    mov     x5, #4
    lsl     x5, x5, x4
    sub     x6, x5, #1
    bic     x7, x0, x6
Ldc_loop:
    dc      cvau, x7
    add     x7, x7, x5
    cmp     x7, x2
    b.lo    Ldc_loop
    dsb     ish

    /* I-cache line size = 4 << (ctr_el0 & 0xf) */
    and     x4, x3, #0xf
    mov     x5, #4
    lsl     x5, x5, x4
    sub     x6, x5, #1
    bic     x7, x0, x6
Lic_loop:
    ic      ivau, x7
    add     x7, x7, x5
    cmp     x7, x2
    b.lo    Lic_loop
    dsb     ish
    isb
Lcache_done:
    ret

/* FPAC-safe PAC primitives */
    .p2align 2
    .globl _openkrw_arch_xpaci
_openkrw_arch_xpaci:
    bti     c
    xpaci   x0
    ret

    .p2align 2
    .globl _openkrw_arch_xpacd
_openkrw_arch_xpacd:
    bti     c
    xpacd   x0
    ret

    .p2align 2
    .globl _openkrw_arch_pacia
_openkrw_arch_pacia:
    bti     c
    pacia   x0, x1
    ret

    .p2align 2
    .globl _openkrw_arch_pacib
_openkrw_arch_pacib:
    bti     c
    pacib   x0, x1
    ret

    .p2align 2
    .globl _openkrw_arch_pacda
_openkrw_arch_pacda:
    bti     c
    pacda   x0, x1
    ret

    .p2align 2
    .globl _openkrw_arch_pacdb
_openkrw_arch_pacdb:
    bti     c
    pacdb   x0, x1
    ret

/* uint64_t openkrw_arch_read_ttbr0_el1(void) */
    .p2align 2
    .globl _openkrw_arch_read_ttbr0_el1
_openkrw_arch_read_ttbr0_el1:
    bti     c
    mrs     x0, ttbr0_el1
    ret

/*
 * int openkrw_arch_read_sysreg(uint32_t reg_id, uint64_t *out_val)
 * Uses direct conditional branches (no indirect BR) so it is safe under
 * ARMv8.5-A BTI without requiring jump-table landing pads.
 */
    .p2align 2
    .globl _openkrw_arch_read_sysreg
_openkrw_arch_read_sysreg:
    bti     c
    cbz     x1, Lsysreg_err
    cmp     w0, #0
    b.eq    Lsysreg_0
    cmp     w0, #1
    b.eq    Lsysreg_1
    cmp     w0, #2
    b.eq    Lsysreg_2
    cmp     w0, #3
    b.eq    Lsysreg_3
    cmp     w0, #4
    b.eq    Lsysreg_4
    cmp     w0, #5
    b.eq    Lsysreg_5
    cmp     w0, #6
    b.eq    Lsysreg_6
    cmp     w0, #7
    b.eq    Lsysreg_7
    cmp     w0, #8
    b.eq    Lsysreg_8
    cmp     w0, #9
    b.eq    Lsysreg_9
    cmp     w0, #10
    b.eq    Lsysreg_10
    cmp     w0, #11
    b.eq    Lsysreg_11
    cmp     w0, #12
    b.eq    Lsysreg_12
    cmp     w0, #13
    b.eq    Lsysreg_13
    cmp     w0, #14
    b.eq    Lsysreg_14
    cmp     w0, #15
    b.eq    Lsysreg_15
    b       Lsysreg_err

Lsysreg_0:
    mrs     x2, midr_el1
    b       Lsysreg_ok
Lsysreg_1:
    mrs     x2, mpidr_el1
    b       Lsysreg_ok
Lsysreg_2:
    mrs     x2, id_aa64pfr0_el1
    b       Lsysreg_ok
Lsysreg_3:
    mrs     x2, id_aa64mmfr0_el1
    b       Lsysreg_ok
Lsysreg_4:
    mrs     x2, id_aa64mmfr1_el1
    b       Lsysreg_ok
Lsysreg_5:
    mrs     x2, s3_0_c0_c7_2         /* id_aa64mmfr2_el1 */
    b       Lsysreg_ok
Lsysreg_6:
    mrs     x2, id_aa64isar0_el1
    b       Lsysreg_ok
Lsysreg_7:
    mrs     x2, id_aa64isar1_el1
    b       Lsysreg_ok
Lsysreg_8:
    mrs     x2, s3_0_c0_c6_2         /* id_aa64isar2_el1 */
    b       Lsysreg_ok
Lsysreg_9:
    mrs     x2, sctlr_el1
    b       Lsysreg_ok
Lsysreg_10:
    mrs     x2, tcr_el1
    b       Lsysreg_ok
Lsysreg_11:
    mrs     x2, ttbr1_el1
    b       Lsysreg_ok
Lsysreg_12:
    mrs     x2, mair_el1
    b       Lsysreg_ok
Lsysreg_13:
    mrs     x2, vbar_el1
    b       Lsysreg_ok
Lsysreg_14:
    mrs     x2, CurrentEL
    b       Lsysreg_ok
Lsysreg_15:
    mrs     x2, tpidr_el1
    b       Lsysreg_ok

Lsysreg_ok:
    str     x2, [x1]
    mov     w0, #0
    ret

Lsysreg_err:
    mov     w0, #-1
    ret

/*
 * openkrw_kcall_ret_t openkrw_arch_kcall(
 *     uint64_t fn_ptr,          // x0
 *     const uint64_t args[8],   // x1
 *     uint64_t pac_context,     // x2
 *     uint32_t pac_mode)        // w3 (0=BLR, 1=BLRAA, 2=BLRAB)
 */
    .p2align 2
    .globl _openkrw_arch_kcall
_openkrw_arch_kcall:
    bti     c
    pacibsp
    stp     x29, x30, [sp, #-16]!
    mov     x29, sp

    mov     x16, x0
    mov     x9, x1
    mov     x17, x2
    mov     w10, w3

    ldp     x0, x1, [x9, #0]
    ldp     x2, x3, [x9, #16]
    ldp     x4, x5, [x9, #32]
    ldp     x6, x7, [x9, #48]

    cmp     w10, #1
    b.eq    Lkcall_blraa
    cmp     w10, #2
    b.eq    Lkcall_blrab

    blr     x16
    b       Lkcall_done

Lkcall_blraa:
    blraa   x16, x17
    b       Lkcall_done

Lkcall_blrab:
    blrab   x16, x17

Lkcall_done:
    ldp     x29, x30, [sp], #16
    retab

/* void openkrw_arch_yield(void) */
    .p2align 2
    .globl _openkrw_arch_yield
_openkrw_arch_yield:
    bti     c
    yield
    ret
