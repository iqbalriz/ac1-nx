/*
 * aarch64 memory access decoder for the Horizon exception handler.
 *
 * Why it is needed
 *
 * Measured on the console: on a data abort the ESR arrives with ISV = 0, meaning
 * the hardware does not fill the syndrome with the destination register or the
 * access size. Only the address (FAR) and whether it was a read or a write (WnR
 * bit of the ISS) are known. Everything else has to be recovered by decoding the
 * instruction.
 *
 * What it is used for
 *
 * On Horizon, page permissions cannot be changed on the guest window, so MMIO
 * and write watching are done by leaving the range unmapped. On a fault, the
 * handler decodes the access and emulates it by writing or reading through a
 * shadow alias of the same backing. It never makes system calls, which is the
 * Horizon restriction.
 *
 * Scope
 *
 * It covers the forms a compiler emits for recompiled code: integer accesses
 * with scaled and unscaled immediate offsets, with an index register, with
 * pre/post-increment, sign-extending loads, pairs (LDP/STP) and NEON accesses
 * from 8 to 128 bits.
 *
 * Whatever is not covered is marked as not decoded and the caller decides
 * (normally a fatal error with diagnostics). Deliberately left out:
 *   - atomics and exclusives (LDXR/STXR/LDADD/CAS...): emulating them without
 *     hardware support would be wrong as soon as there are two threads
 *     (the handler takes such a load as the write it is made for)
 *
 * ac1-nx (2026-12-29): the vector forms with a register list (LD1..LD4 and ST1..ST4, whole registers, one lane, LD1R..LD4R),
 * the load-acquires (LDAR, LDLAR) and LDNP / STNP are decoded too. Where a watched page is unmapped every read of it comes
 * here, and a read this file did not know was tried again without end: Assassin's Creed stood still for good on its console.
 *
 * Left out as well:
 *   - unaligned accesses that cross the boundary of a mapped page
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <switch.h>

typedef enum {
    REX_ACC_LOAD,
    REX_ACC_STORE,
} RexAccessKind;

typedef struct {
    RexAccessKind kind;
    uint8_t  bytes;        /* 1, 2, 4, 8 o 16 */
    uint8_t  rt;           /* transferred register */
    uint8_t  rt2;          /* second register in LDP/STP, 0xFF if none */
    uint8_t  rn;           /* base register, in case of writeback */
    bool     is_simd;      /* transfers a NEON register instead of an integer one */
    bool     sign_extend;  /* sign-extending load */
    bool     extend_to_64; /* the extension goes to 64 bits, otherwise to 32 */
    int64_t  writeback;    /* added to the base after the access, 0 if none */
    bool     acquire;      /* LDAR: later accesses stay behind it */
    /* the forms with a register list: 0 registers = none of them */
    uint8_t  list_regs;    /* registers in the list, 1..4, from rt on (31 is followed by 0) */
    uint8_t  list_step;    /* elements of one structure: 1 LD1, 2 LD2, ... */
    uint8_t  list_esize;   /* an element's bytes */
    uint8_t  list_rbytes;  /* bytes of each register: 8 or 16 */
    uint8_t  list_form;    /* 0 whole registers, 1 one lane, 2 one element to every lane */
    uint8_t  list_lane;    /* the lane (form 1) */
    uint64_t address;      /* effective address already computed */
} RexAccess;

/* --- reading registers from the dump ---------------------------------- */

static inline uint64_t RexGprRead(const ThreadExceptionDump* ctx, unsigned r) {
    if (r < 29) return ctx->cpu_gprs[r].x;
    if (r == 29) return ctx->fp.x;
    if (r == 30) return ctx->lr.x;
    return 0;  /* r31 read as the zero register */
}

/* Same, but r31 means SP: that is how address bases work. */
static inline uint64_t RexGprReadSp(const ThreadExceptionDump* ctx, unsigned r) {
    return r == 31 ? ctx->sp.x : RexGprRead(ctx, r);
}

static inline void RexGprWrite(ThreadExceptionDump* ctx, unsigned r, uint64_t v) {
    if (r < 29) ctx->cpu_gprs[r].x = v;
    else if (r == 29) ctx->fp.x = v;
    else if (r == 30) ctx->lr.x = v;
    /* r31 as destination is the zero register: discarded */
}

static inline void RexGprWriteSp(ThreadExceptionDump* ctx, unsigned r, uint64_t v) {
    if (r == 31) ctx->sp.x = v;
    else RexGprWrite(ctx, r, v);
}

/* --- auxiliares -------------------------------------------------------- */

static inline int64_t RexSignExtend(uint64_t v, unsigned bits) {
    const uint64_t m = 1ull << (bits - 1);
    return (int64_t)((v ^ m) - m);
}

/*
 * Applies the index extend option in the register forms:
 * option = 010 UXTW, 011 LSL, 110 SXTW, 111 SXTX.
 */
static inline uint64_t RexExtendIndex(uint64_t rm, unsigned option, unsigned shift) {
    uint64_t v;
    switch (option) {
        case 2: v = (uint32_t)rm; break;                       /* UXTW */
        case 6: v = (uint64_t)(int64_t)(int32_t)(uint32_t)rm; break; /* SXTW */
        case 3:                                                 /* LSL  */
        case 7:                                                 /* SXTX */
        default: v = rm; break;
    }
    return v << shift;
}

/* How many bytes the access reads or writes from its address on. */
static inline size_t RexAccessBytes(const RexAccess* acc) {
    if (acc->list_regs)
        return acc->list_form == 0 ? (size_t)acc->list_regs * acc->list_rbytes : (size_t)acc->list_regs * acc->list_esize;
    return (size_t)acc->bytes * (acc->rt2 != 0xFF ? 2 : 1);
}

/* LD1..LD4 / ST1..ST4: 0 Q 001100 (whole registers) or 0 Q 001101 (a lane, or an element to every lane). */
static inline bool RexDecodeList(const ThreadExceptionDump* ctx, uint32_t insn, RexAccess* out) {
    const unsigned q = (insn >> 30) & 1, post = (insn >> 23) & 1, L = (insn >> 22) & 1, R = (insn >> 21) & 1;
    const unsigned rm = (insn >> 16) & 0x1F, size = (insn >> 10) & 3;
    if (!post && rm != 0) return false;
    out->is_simd = true;
    out->bytes = 0;
    out->kind = L ? REX_ACC_LOAD : REX_ACC_STORE;
    out->list_rbytes = q ? 16 : 8;
    if ((insn & 0x01000000u) == 0) {
        if (R) return false;
        unsigned regs, step;
        switch ((insn >> 12) & 0xF) {
            case 0x0: regs = 4; step = 4; break;
            case 0x2: regs = 4; step = 1; break;
            case 0x4: regs = 3; step = 3; break;
            case 0x6: regs = 3; step = 1; break;
            case 0x7: regs = 1; step = 1; break;
            case 0x8: regs = 2; step = 2; break;
            case 0xA: regs = 2; step = 1; break;
            default: return false;
        }
        if (size == 3 && !q && step != 1) return false;
        out->list_regs = (uint8_t)regs;
        out->list_step = (uint8_t)step;
        out->list_esize = (uint8_t)(1u << size);
        out->list_form = 0;
    } else {
        const unsigned opcode = (insn >> 13) & 7, S = (insn >> 12) & 1;
        const unsigned regs = (((opcode & 1) << 1) | R) + 1;
        unsigned esize, lane = 0, form = 1;
        switch (opcode >> 1) {
            case 0: esize = 1; lane = (q << 3) | (S << 2) | size; break;
            case 1:
                if (size & 1) return false;
                esize = 2; lane = (q << 2) | (S << 1) | (size >> 1); break;
            case 2:
                if (size == 0) { esize = 4; lane = (q << 1) | S; }
                else if (size == 1 && !S) { esize = 8; lane = q; }
                else return false;
                break;
            default:
                if (!L || S) return false;
                esize = 1u << size; form = 2; break;
        }
        out->list_regs = out->list_step = (uint8_t)regs;
        out->list_esize = (uint8_t)esize;
        out->list_lane = (uint8_t)lane;
        out->list_form = (uint8_t)form;
    }
    out->address = RexGprReadSp(ctx, out->rn);
    if (post) out->writeback = rm == 31 ? (int64_t)RexAccessBytes(out) : (int64_t)RexGprRead(ctx, rm);
    return true;
}

/*
 * --- the decoder -------------------------------------------------------
 *
 * Returns true if it recognized the access and filled in out.
 */
static inline bool RexDecodeAccess(const ThreadExceptionDump* ctx, uint32_t insn,
                                   RexAccess* out) {
    out->rt2 = 0xFF;
    out->writeback = 0;
    out->sign_extend = false;
    out->extend_to_64 = false;
    out->is_simd = false;
    out->acquire = false;
    out->list_regs = out->list_step = out->list_esize = out->list_rbytes = out->list_form = out->list_lane = 0;

    const unsigned rt = insn & 0x1F;
    const unsigned rn = (insn >> 5) & 0x1F;
    out->rt = (uint8_t)rt;
    out->rn = (uint8_t)rn;

    const uint64_t base = RexGprReadSp(ctx, rn);

    if ((insn & 0xBE000000u) == 0x0C000000u) return RexDecodeList(ctx, insn, out);

    /* ---- LDAR / LDLAR (B, H, W, X): size:2 001000 1 L 0 11111 o0 11111 Rn Rt; their stores fault as writes */
    if ((insn & 0x3FFF7C00u) == 0x08DF7C00u) {
        out->kind    = REX_ACC_LOAD;
        out->bytes   = (uint8_t)(1u << ((insn >> 30) & 3));
        out->address = base;
        out->acquire = true;
        return true;
    }

    /* ---- LDP / STP -----------------------------------------------------
     * opc:2 101 V:1 0 idx:2 L:1 imm7 Rt2 Rn Rt
     * idx: 01 post-increment, 10 signed offset, 11 pre-increment
     */
    if ((insn & 0x3A000000u) == 0x28000000u) {
        const unsigned opc = (insn >> 30) & 0x3;
        const unsigned v   = (insn >> 26) & 0x1;
        const unsigned idx = (insn >> 23) & 0x3;
        const unsigned L   = (insn >> 22) & 0x1;
        const unsigned rt2 = (insn >> 10) & 0x1F;
        const int64_t imm7 = RexSignExtend((insn >> 15) & 0x7F, 7);

        if (idx == 0 && !v && opc == 1) return false;  /* unallocated form; the others: LDNP / STNP, a signed offset */

        unsigned bytes;
        if (v) {
            /* NEON: opc 00 = 4 bytes, 01 = 8, 10 = 16 */
            if (opc > 2) return false;
            bytes = 4u << opc;
        } else {
            /* integers: opc 00 = 4 bytes, 10 = 8. opc 01 is LDPSW */
            if (opc == 0) bytes = 4;
            else if (opc == 2) bytes = 8;
            else if (opc == 1 && L) { bytes = 4; out->sign_extend = true; out->extend_to_64 = true; }
            else return false;
        }

        const int64_t offset = imm7 * (int64_t)bytes;
        out->kind    = L ? REX_ACC_LOAD : REX_ACC_STORE;
        out->bytes   = (uint8_t)bytes;
        out->rt2     = (uint8_t)rt2;
        out->is_simd = v != 0;
        out->address = base + (idx == 1 ? 0 : offset);  /* post-inc: no offset */
        out->writeback = (idx == 1 || idx == 3) ? offset : 0;
        return true;
    }

    /*
     * ---- LDR / STR family ---------------------------------------------
     * size:2 111 V:1 xx opc:2 ...
     *
     * Bits [25:24] separate two groups:
     *   00  index register, unscaled (LDUR/STUR), pre- and post-increment
     *   01  12-bit immediate offset, scaled by the size
     *
     * The mask leaves bit 24 free on purpose to catch both. Fixing it to 0 (the
     * first attempt) rejects exactly the most common form the compiler emits, and
     * the symptom is puzzling: the rare forms work and the normal ones fail.
     *
     * Bit 28 tells this family apart from the pairs (1 here, 0 in LDP/STP), so
     * there is no collision with the block above.
     */
    if ((insn & 0x3A000000u) == 0x38000000u) {
        const unsigned size = (insn >> 30) & 0x3;
        const unsigned v    = (insn >> 26) & 0x1;
        const unsigned opc  = (insn >> 22) & 0x3;

        /* size: for NEON the high bit of opc extends it to 128 bits */
        unsigned bytes;
        if (v) {
            const unsigned sz = size | ((opc & 2) << 1);  /* 0..4 */
            if (sz > 4) return false;
            bytes = 1u << sz;
        } else {
            bytes = 1u << size;
        }

        bool is_load;
        if (v) {
            is_load = (opc & 1) != 0;
        } else {
            switch (opc) {
                case 0: is_load = false; break;               /* STR  */
                case 1: is_load = true;  break;               /* LDR  */
                case 2:                                        /* LDRS -> 64 */
                case 3:                                        /* LDRS -> 32 */
                    if (size == 3) return false;              /* PRFM or others */
                    if (size == 2 && opc == 3) return false;  /* unallocated */
                    is_load = true;
                    out->sign_extend = true;
                    out->extend_to_64 = (opc == 2);
                    break;
                default: return false;
            }
        }

        out->kind    = is_load ? REX_ACC_LOAD : REX_ACC_STORE;
        out->bytes   = (uint8_t)bytes;
        out->is_simd = v != 0;

        if ((insn & 0x01000000u) != 0) {
            /* unsigned immediate offset, scaled by the size */
            const uint64_t imm12 = (insn >> 10) & 0xFFF;
            unsigned shift = size;
            if (v && (opc & 2)) shift = 4;   /* 128-bit NEON */
            out->address = base + (imm12 << shift);
            return true;
        }

        const unsigned mode = (insn >> 10) & 0x3;
        if (mode == 2) {
            /* with index register */
            const unsigned rm     = (insn >> 16) & 0x1F;
            const unsigned option = (insn >> 13) & 0x7;
            const unsigned S      = (insn >> 12) & 0x1;
            unsigned shift = 0;
            if (S) {
                shift = size;
                if (v && (opc & 2)) shift = 4;
            }
            out->address = base + RexExtendIndex(RexGprRead(ctx, rm), option, shift);
            return true;
        }

        /* signed 9-bit immediate, unscaled */
        const int64_t imm9 = RexSignExtend((insn >> 12) & 0x1FF, 9);
        if (mode == 0) {           /* LDUR / STUR */
            out->address = base + imm9;
            return true;
        }
        if (mode == 1) {           /* post-increment */
            out->address = base;
            out->writeback = imm9;
            return true;
        }
        if (mode == 3) {           /* pre-increment */
            out->address = base + imm9;
            out->writeback = imm9;
            return true;
        }
        return false;
    }

    return false;  /* not recognized: atomics, etc. */
}

/*
 * --- emulation ---------------------------------------------------------
 *
 * shadow is the address in the shadow alias that corresponds to acc->address.
 * The caller computes it: shadow_base + (acc->address - window_base).
 */
static inline void RexEmulateAccess(ThreadExceptionDump* ctx, const RexAccess* acc,
                                    void* shadow) {
    uint8_t* p = (uint8_t*)shadow;

    if (acc->list_regs) {
        const unsigned lanes = acc->list_form == 0 ? acc->list_rbytes / acc->list_esize : 1;
        uint8_t v[4][16];
        for (unsigned r = 0; r < acc->list_regs; ++r) {
            /* a whole register's upper half is cleared by an 8-byte load; one lane leaves the others as they are */
            if (acc->kind == REX_ACC_LOAD && acc->list_form != 1) memset(v[r], 0, 16);
            else memcpy(v[r], &ctx->fpu_gprs[(acc->rt + r) & 31], 16);
        }
        for (unsigned g = 0; g < acc->list_regs; g += acc->list_step) {  /* LD1 of several: one register after the other */
            for (unsigned e = 0; e < lanes; ++e) {
                for (unsigned k = 0; k < acc->list_step; ++k, p += acc->list_esize) {
                    uint8_t* const at = v[g + k] + (acc->list_form == 1 ? acc->list_lane : e) * acc->list_esize;
                    if (acc->kind == REX_ACC_STORE) memcpy(p, at, acc->list_esize);
                    else if (acc->list_form == 2)
                        for (unsigned i = 0; i < acc->list_rbytes; i += acc->list_esize) memcpy(v[g + k] + i, p, acc->list_esize);
                    else memcpy(at, p, acc->list_esize);
                }
            }
        }
        if (acc->kind == REX_ACC_LOAD)
            for (unsigned r = 0; r < acc->list_regs; ++r) memcpy(&ctx->fpu_gprs[(acc->rt + r) & 31], v[r], 16);
    } else if (acc->kind == REX_ACC_LOAD) {
        if (acc->is_simd) {
            uint8_t* dst = (uint8_t*)&ctx->fpu_gprs[acc->rt];
            memset(dst, 0, 16);
            memcpy(dst, p, acc->bytes);
            if (acc->rt2 != 0xFF) {
                uint8_t* d2 = (uint8_t*)&ctx->fpu_gprs[acc->rt2];
                memset(d2, 0, 16);
                memcpy(d2, p + acc->bytes, acc->bytes);
            }
        } else {
            uint64_t v = 0;
            memcpy(&v, p, acc->bytes);
            if (acc->sign_extend) {
                v = (uint64_t)RexSignExtend(v, acc->bytes * 8);
                if (!acc->extend_to_64) v = (uint32_t)v;
            } else if (acc->bytes < 8) {
                /* a 32-bit load zeroes the upper half */
                v &= (acc->bytes == 4) ? 0xFFFFFFFFull : ((1ull << (acc->bytes * 8)) - 1);
            }
            RexGprWrite(ctx, acc->rt, v);

            if (acc->rt2 != 0xFF) {
                uint64_t v2 = 0;
                memcpy(&v2, p + acc->bytes, acc->bytes);
                if (acc->sign_extend) v2 = (uint64_t)RexSignExtend(v2, acc->bytes * 8);
                else if (acc->bytes == 4) v2 &= 0xFFFFFFFFull;
                RexGprWrite(ctx, acc->rt2, v2);
            }
        }
    } else {
        if (acc->is_simd) {
            memcpy(p, &ctx->fpu_gprs[acc->rt], acc->bytes);
            if (acc->rt2 != 0xFF)
                memcpy(p + acc->bytes, &ctx->fpu_gprs[acc->rt2], acc->bytes);
        } else {
            const uint64_t v = RexGprRead(ctx, acc->rt);
            memcpy(p, &v, acc->bytes);
            if (acc->rt2 != 0xFF) {
                const uint64_t v2 = RexGprRead(ctx, acc->rt2);
                memcpy(p + acc->bytes, &v2, acc->bytes);
            }
        }
    }

    if (acc->acquire) __atomic_thread_fence(__ATOMIC_ACQUIRE);
    if (acc->writeback)
        RexGprWriteSp(ctx, acc->rn, RexGprReadSp(ctx, acc->rn) + acc->writeback);
}
