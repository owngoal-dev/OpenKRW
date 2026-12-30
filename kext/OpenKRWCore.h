/* SPDX-License-Identifier: MIT */
#ifndef OPENKRW_CORE_H
#define OPENKRW_CORE_H

#include <stddef.h>
#include <stdint.h>
#include <openkrw/openkrw_abi.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Pure, dependency-free ARM64 helpers shared between the kernel extension
 * and host unit tests.
 */

static inline int openkrw_par_is_fault(uint64_t par) {
    return (par & 1ULL) != 0ULL;
}

static inline uint8_t openkrw_par_attr(uint64_t par) {
    return (uint8_t)((par >> 56) & 0xFFU);
}

/*
 * ARMv8 MAIR attribute encoding:
 *   bits [7:4] == 0x0 -> Device memory (nGnRnE=0x00, nGnRE=0x04, nGRE=0x08, GRE=0x0C)
 *   bits [7:4] != 0x0 -> Normal memory
 */
static inline int openkrw_par_is_device(uint64_t par) {
    return (openkrw_par_attr(par) & 0xF0U) == 0U;
}

static inline uint64_t openkrw_par_to_pa(uint64_t par, uint64_t va) {
    return (par & 0x0000FFFFFFFFF000ULL) | (va & 0xFFFULL);
}

static inline uint32_t openkrw_tcr_tg1_page_shift(uint64_t tcr_el1) {
    uint32_t tg1 = (uint32_t)((tcr_el1 >> 30) & 0x3U);
    switch (tg1) {
        case 1U: return 14U; /* 16 KiB */
        case 2U: return 12U; /* 4 KiB */
        case 3U: return 16U; /* 64 KiB */
        default: return 14U;
    }
}

static inline uint32_t openkrw_tcr_tg0_page_shift(uint64_t tcr_el1) {
    uint32_t tg0 = (uint32_t)((tcr_el1 >> 14) & 0x3U);
    switch (tg0) {
        case 0U: return 12U; /* 4 KiB */
        case 1U: return 16U; /* 64 KiB */
        case 2U: return 14U; /* 16 KiB */
        default: return 14U;
    }
}

typedef int (*openkrw_phys_u64_reader_t)(void *ctx, uint64_t pa, uint64_t *out_val);

static inline void openkrw_core_memzero(void *dst, size_t len) {
    volatile uint8_t *p = (volatile uint8_t *)dst;
    for (size_t i = 0; i < len; i++) {
        p[i] = 0;
    }
}

/*
 * Pure ARMv8 stage-1 page table walker supporting 4 KiB, 16 KiB, and 64 KiB
 * granules, L0..L3 table/block/page descriptors, and hierarchical PXN/UXN/AP.
 */
static inline int openkrw_ptwalk_core(
    uint64_t va,
    uint64_t tcr_el1,
    uint64_t ttbr0_el1,
    uint64_t ttbr1_el1,
    uint64_t mair_el1,
    openkrw_phys_u64_reader_t read_u64,
    void *reader_ctx,
    openkrw_ptwalk_t *out)
{
    openkrw_core_memzero(out, sizeof(*out));
    out->va = va;
    out->leaf_level = 0xFFFFFFFFU;
    out->status = 1U;

    int is_upper = ((va >> 55) & 1ULL) != 0ULL;
    uint32_t txsz = is_upper ? (uint32_t)((tcr_el1 >> 16) & 0x3FU)
                             : (uint32_t)(tcr_el1 & 0x3FU);
    uint32_t pg_shift = is_upper ? openkrw_tcr_tg1_page_shift(tcr_el1)
                                 : openkrw_tcr_tg0_page_shift(tcr_el1);
    uint32_t granule = 1U << pg_shift;
    uint32_t stride = pg_shift - 3U; /* bits resolved per level: 9 (4K), 11 (16K), 13 (64K) */

    out->page_shift = pg_shift;
    out->granule_size = granule;

    if (txsz < 16U || txsz > 48U) {
        out->status = 2U;
        return -1;
    }

    uint32_t va_bits = 64U - txsz;
    uint64_t ttbr = is_upper ? ttbr1_el1 : ttbr0_el1;
    out->ttbr = ttbr;

    /* Determine starting translation level (0..3). */
    uint32_t start_level = 3U;
    for (uint32_t lvl = 0U; lvl < 4U; lvl++) {
        uint32_t level_shift = pg_shift + (3U - lvl) * stride;
        if (va_bits > level_shift) {
            start_level = lvl;
            break;
        }
    }

    uint64_t pg_mask = ~((uint64_t)granule - 1ULL);
    uint64_t oa_mask = 0x0000FFFFFFFFFFFFULL & pg_mask;
    uint64_t table_pa = ttbr & oa_mask;
    if (table_pa == 0ULL) {
        out->status = 3U;
        return -1;
    }

    uint8_t hier_pxn = 0U;
    uint8_t hier_uxn = 0U;
    uint8_t hier_ap_ro = 0U;

    for (uint32_t lvl = start_level; lvl < 4U; lvl++) {
        uint32_t shift = pg_shift + (3U - lvl) * stride;
        uint32_t idx_bits = stride;
        if (lvl == start_level && va_bits > shift && (va_bits - shift) < stride) {
            idx_bits = va_bits - shift;
        }
        uint64_t idx_mask = (1ULL << idx_bits) - 1ULL;
        uint64_t idx = (va >> shift) & idx_mask;
        uint64_t tte_pa = table_pa + idx * 8ULL;

        uint64_t tte = 0ULL;
        if (read_u64(reader_ctx, tte_pa, &tte) != 0) {
            out->tte_pa[lvl] = tte_pa;
            out->status = 4U;
            return -1;
        }

        out->tte[lvl] = tte;
        out->tte_pa[lvl] = tte_pa;

        if ((tte & 1ULL) == 0ULL) {
            out->status = 5U; /* invalid descriptor */
            return 0;
        }

        uint64_t desc_type = tte & 3ULL;
        if (lvl < 3U && desc_type == 3ULL) {
            /* Table descriptor */
            if ((tte >> 59) & 1ULL) {
                hier_pxn = 1U;
            }
            if ((tte >> 60) & 1ULL) {
                hier_uxn = 1U;
            }
            if ((tte >> 62) & 1ULL) {
                hier_ap_ro = 1U;
            }
            table_pa = tte & oa_mask;
            continue;
        }

        /* Leaf descriptor: block (desc_type == 1 at lvl < 3) or page (desc_type == 3 at lvl == 3) */
        if ((lvl == 3U && desc_type != 3ULL) || (lvl < 3U && desc_type != 1ULL)) {
            out->status = 6U;
            return 0;
        }

        uint64_t block_offset_mask = (1ULL << shift) - 1ULL;
        uint64_t block_oa_mask = 0x0000FFFFFFFFFFFFULL & ~block_offset_mask;
        out->pa = (tte & block_oa_mask) | (va & block_offset_mask);
        out->leaf_level = lvl;
        out->is_block = (lvl < 3U) ? 1U : 0U;
        out->ap = (uint8_t)(((tte >> 6) & 3ULL) | (hier_ap_ro ? 2U : 0U));
        out->sh = (uint8_t)((tte >> 8) & 3ULL);
        out->attr_index = (uint8_t)((tte >> 2) & 7ULL);
        out->mair_attr = (uint8_t)((mair_el1 >> (out->attr_index * 8U)) & 0xFFULL);
        out->pxn = (uint8_t)(((tte >> 53) & 1ULL) | hier_pxn);
        out->uxn = (uint8_t)(((tte >> 54) & 1ULL) | hier_uxn);
        out->valid = 1U;
        out->status = 0U;
        return 0;
    }

    out->status = 7U;
    return 0;
}

/*
 * The kernel's own linear mappings of physical memory.
 *
 * A page that belongs to the PPL or to the SPTM, such as a page table, must not get
 * a second mapping: the kernel panics. The kernel reads such pages through a mapping
 * it made at boot. That mapping is found here with address translations alone, by
 * sampling the kernel's half of the address space for long runs in which virtual and
 * physical addresses advance together.
 */
#define OPENKRW_APERTURE_STEP (32ULL << 20)
#define OPENKRW_APERTURE_RUNS 8U

/* Returns 0 and the physical address if `va` is mapped as Normal memory. */
typedef int (*openkrw_translate_t)(void *ctx, uint64_t va, int write, uint64_t *out_pa);

typedef struct openkrw_aperture_run {
    uint64_t offset;   /* virtual minus physical address */
    uint64_t first_pa; /* first and last sample; equal for the kernelcache */
    uint64_t last_pa;
} openkrw_aperture_run_t;

typedef struct openkrw_aperture {
    openkrw_aperture_run_t runs[OPENKRW_APERTURE_RUNS]; /* [0] is the kernelcache */
    uint32_t count;
} openkrw_aperture_t;

typedef enum openkrw_aperture_result {
    OPENKRW_APERTURE_FOUND = 0,
    OPENKRW_APERTURE_DENIED = 1, /* memory of the kernel without such access */
    OPENKRW_APERTURE_OUTSIDE = 2 /* not in these mappings: a device, or memory of another */
} openkrw_aperture_result_t;

static inline void openkrw_aperture_keep(openkrw_aperture_t *ap, const openkrw_aperture_run_t *run) {
    if (run->first_pa == run->last_pa) {
        return;
    }
    if (ap->count < OPENKRW_APERTURE_RUNS) {
        ap->runs[ap->count++] = *run;
        return;
    }
    uint32_t shortest = 1U;
    for (uint32_t i = 2U; i < ap->count; i++) {
        if (ap->runs[i].last_pa - ap->runs[i].first_pa <
            ap->runs[shortest].last_pa - ap->runs[shortest].first_pa) {
            shortest = i;
        }
    }
    if (run->last_pa - run->first_pa > ap->runs[shortest].last_pa - ap->runs[shortest].first_pa) {
        ap->runs[shortest] = *run;
    }
}

/* `kernel_va` is any address in the kernelcache. */
static inline void openkrw_aperture_build(
    openkrw_aperture_t *ap,
    uint64_t tcr_el1,
    uint64_t kernel_va,
    openkrw_translate_t translate,
    void *ctx)
{
    openkrw_core_memzero(ap, sizeof(*ap));
    uint64_t pa = 0ULL;
    if (translate(ctx, kernel_va, 0, &pa) != 0) {
        return;
    }
    ap->runs[0].offset = kernel_va - pa;
    ap->runs[0].first_pa = pa;
    ap->runs[0].last_pa = pa;
    ap->count = 1U;

    uint32_t txsz = (uint32_t)((tcr_el1 >> 16) & 0x3FU);
    if (txsz < 16U || txsz > 38U) {
        return;
    }
    openkrw_aperture_run_t run;
    int open = 0;
    openkrw_core_memzero(&run, sizeof(run));
    uint64_t steps = (1ULL << (64U - txsz)) / OPENKRW_APERTURE_STEP;
    uint64_t va = ~0ULL << (64U - txsz);
    for (uint64_t i = 0ULL; i < steps; i++, va += OPENKRW_APERTURE_STEP) {
        int mapped = translate(ctx, va, 0, &pa) == 0;
        if (mapped && open && va - pa == run.offset) {
            run.last_pa = pa;
            continue;
        }
        if (open) {
            openkrw_aperture_keep(ap, &run);
        }
        open = mapped;
        if (mapped) {
            run.offset = va - pa;
            run.first_pa = pa;
            run.last_pa = pa;
        }
    }
    if (open) {
        openkrw_aperture_keep(ap, &run);
    }
}

/*
 * Where the kernel has `pa` mapped with this access. Each answer is checked with a
 * translation, so a run that ends early gives no wrong address. `out_run` is the
 * mapping that was found, 0 for the kernelcache. `out_va` is set for a page that may
 * be read but not written too.
 */
static inline openkrw_aperture_result_t openkrw_aperture_find(
    const openkrw_aperture_t *ap,
    uint64_t pa,
    int write,
    openkrw_translate_t translate,
    void *ctx,
    uint64_t *out_va,
    uint32_t *out_run)
{
    openkrw_aperture_result_t result = OPENKRW_APERTURE_OUTSIDE;
    for (uint32_t i = 0U; i < ap->count; i++) {
        uint64_t va = pa + ap->runs[i].offset;
        uint64_t got = 0ULL;
        if (((va >> 55) & 1ULL) != 0ULL) {
            if (translate(ctx, va, write, &got) == 0 && got == pa) {
                *out_va = va;
                *out_run = i;
                return OPENKRW_APERTURE_FOUND;
            }
            if (write && translate(ctx, va, 0, &got) == 0 && got == pa) {
                *out_va = va;
                *out_run = i;
                result = OPENKRW_APERTURE_DENIED;
            }
        }
        if (result == OPENKRW_APERTURE_OUTSIDE && pa >= ap->runs[i].first_pa && pa < ap->runs[i].last_pa) {
            *out_run = i;
            result = OPENKRW_APERTURE_DENIED;
        }
    }
    return result;
}

/*
 * Whether a page of the kernelcache, which the kernel may only read, may get a second
 * mapping. The kernel marks each page of its own as never executable for a program; an
 * entry without that mark is one of the PPL's, such as the root page table.
 */
static inline int openkrw_may_map_again(const openkrw_ptwalk_t *w) {
    return w->valid != 0U && w->uxn != 0U;
}

static inline int openkrw_match_masked_bytes(
    const uint8_t *haystack,
    const uint8_t *pattern,
    const uint8_t *mask,
    uint32_t len)
{
    for (uint32_t i = 0; i < len; i++) {
        uint8_t m = mask[i];
        if ((haystack[i] & m) != (pattern[i] & m)) {
            return 0;
        }
    }
    return 1;
}

#ifdef __cplusplus
}
#endif

#endif /* OPENKRW_CORE_H */
