#!/usr/bin/env python3
"""Post-codegen rewrites of the generated vector and trap code for AArch64 (run by setup.sh after direct_calls.py).

Ideas from mgr-nx-deko's "optimised" codegen flavour (docs/codegen-ab.md, second round); this is our own code.

In the *_recomp.N.cpp files:
  - simde_mm_shuffle_epi8(X, simde_mm_load_si128((simde__m128i*)VectorMaskL))
        -> REX_BSWAP128(X)
    The 16-byte reversal of every aligned guest vector load and store. simde compiles pshufb as an AND and a TBL
    against a mask loaded from a writable table; REV64 + EXT #8 is the same permutation, and one the compiler can
    see through and merge with its neighbours.
  - simde_mm_shuffle_epi8(X, simde_mm_load_si128((simde__m128i*)&VectorMask{L,R}[row]))
        -> REX_SHUFFLE_TABLE(X, &VectorMask{L,R}[row])
    The unaligned forms (lvlx, lvrx, ...): a bare TBL. TBL gives 0 for an index of 16 or more, pshufb for one with
    bit 7 set, and every byte of these tables is 0..15 or 0xFF, so both agree.
In the *_pch.h file:
  - the two macros above (the original expressions when not on AArch64 or with REX_VMX_POST_OFF);
  - simde_mm_shuffle_epi32 / simde_mm_permute_ps as constant permutations (SIMDE_SHUFFLE_VECTOR_), which simde's
    NEON forms build lane by lane;
  - ppc_trap cold and out of line: it only logs, and it sits behind every divide-by-zero check.

  python3 tools/vmx_post.py --gen <generated folder> [--check]
Idempotent: a second run changes nothing.
"""
import argparse
import os
import re
import sys

CALL = 'simde_mm_shuffle_epi8('
FULL_MASK = 'simde_mm_load_si128((simde__m128i*)VectorMaskL)'
ROW_MASK = re.compile(r'^simde_mm_load_si128\(\(simde__m128i\*\)(&VectorMask[LR]\[.+\])\)$', re.S)

PCH_MARK = '// Trishula tools/vmx_post.py'
PCH_BLOCK = PCH_MARK + r'''
#if (defined(__aarch64__) || defined(_M_ARM64)) && !defined(REX_VMX_POST_OFF)
[[gnu::always_inline]] static inline simde__m128i RexBswap128(simde__m128i v) noexcept {
  const uint8x16_t r = vrev64q_u8(simde__m128i_to_neon_u8(v));
  return simde__m128i_from_neon_u8(vextq_u8(r, r, 8));
}
[[gnu::always_inline]] static inline simde__m128i RexShuffleTable(simde__m128i v, const uint8_t* row) noexcept {
  return simde__m128i_from_neon_u8(vqtbl1q_u8(simde__m128i_to_neon_u8(v), vld1q_u8(row)));
}
#define REX_BSWAP128(v) RexBswap128(v)
#define REX_SHUFFLE_TABLE(v, row) RexShuffleTable((v), (const uint8_t*)(row))
#if defined(SIMDE_SHUFFLE_VECTOR_)
#undef simde_mm_shuffle_epi32
#define simde_mm_shuffle_epi32(a, imm8)                                                          \
  (__extension__({                                                                               \
    simde__m128i_private rex_sa_ = simde__m128i_to_private(a), rex_sr_;                          \
    rex_sr_.i32 = SIMDE_SHUFFLE_VECTOR_(32, 16, rex_sa_.i32, rex_sa_.i32, (imm8) & 3,            \
                                        ((imm8) >> 2) & 3, ((imm8) >> 4) & 3, ((imm8) >> 6) & 3); \
    simde__m128i_from_private(rex_sr_);                                                          \
  }))
#undef simde_mm_permute_ps
#define simde_mm_permute_ps(a, imm8)                                                             \
  (__extension__({                                                                               \
    simde__m128_private rex_pa_ = simde__m128_to_private(a), rex_pr_;                            \
    rex_pr_.f32 = SIMDE_SHUFFLE_VECTOR_(32, 16, rex_pa_.f32, rex_pa_.f32, (imm8) & 3,            \
                                        ((imm8) >> 2) & 3, ((imm8) >> 4) & 3, ((imm8) >> 6) & 3); \
    simde__m128_from_private(rex_pr_);                                                           \
  }))
#endif
#else
#define REX_BSWAP128(v) simde_mm_shuffle_epi8((v), simde_mm_load_si128((simde__m128i*)VectorMaskL))
#define REX_SHUFFLE_TABLE(v, row) simde_mm_shuffle_epi8((v), simde_mm_load_si128((simde__m128i*)(row)))
#endif
'''
PCH_ANCHOR = '#define REX_LOAD_U8(x)'
TRAP_OLD = 'inline void ppc_trap(PPCContext& ctx, u8* base, u16 trap_type) {'
TRAP_NEW = '[[gnu::cold, gnu::noinline]] ' + TRAP_OLD


def close_paren(s, i):
    """Index of the parenthesis closing the one at s[i], and the top-level comma positions in between."""
    depth, commas = 0, []
    for j in range(i, len(s)):
        c = s[j]
        if c == '(':
            depth += 1
        elif c == ')':
            depth -= 1
            if depth == 0:
                return j, commas
        elif c == ',' and depth == 1:
            commas.append(j)
    return -1, commas


def rewrite(text):
    """Rewrites every simde_mm_shuffle_epi8 call whose mask is one of VectorMaskL/R's rows, innermost included."""
    out, pos, nfull, nrow = [], 0, 0, 0
    while True:
        i = text.find(CALL, pos)
        if i < 0:
            out.append(text[pos:])
            break
        open_at = i + len(CALL) - 1
        end, commas = close_paren(text, open_at)
        if end < 0 or len(commas) != 1:
            out.append(text[pos:i + len(CALL)])
            pos = i + len(CALL)
            continue
        arg, mask = text[open_at + 1:commas[0]], text[commas[0] + 1:end].strip()
        m = ROW_MASK.match(mask)
        if mask == FULL_MASK or m:
            inner, a, b = rewrite(arg)  # the vector argument may hold another reversal
            nfull += a
            nrow += b
            if mask == FULL_MASK:
                out.append(text[pos:i] + 'REX_BSWAP128(' + inner + ')')
                nfull += 1
            else:
                out.append(text[pos:i] + 'REX_SHUFFLE_TABLE(' + inner + ', ' + m.group(1) + ')')
                nrow += 1
            pos = end + 1
        else:
            out.append(text[pos:i + len(CALL)])
            pos = i + len(CALL)
    return ''.join(out), nfull, nrow


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--gen', required=True)
    ap.add_argument('--check', action='store_true', help='count only, write nothing')
    a = ap.parse_args()
    files = sorted(f for f in os.listdir(a.gen) if re.match(r'\w+_recomp\.\d+\.cpp$', f))
    pchs = [f for f in os.listdir(a.gen) if f.endswith('_pch.h')]
    if not files or len(pchs) != 1:
        sys.exit('vmx_post: no *_recomp.N.cpp or not exactly one *_pch.h in %s' % a.gen)
    tfull = trow = 0
    for f in files:
        p = os.path.join(a.gen, f)
        s = open(p, encoding='utf-8').read()
        if CALL not in s:
            continue
        new, nfull, nrow = rewrite(s)
        tfull += nfull
        trow += nrow
        if new != s and not a.check:
            open(p, 'w', encoding='utf-8', newline='\n').write(new)
    p = os.path.join(a.gen, pchs[0])
    s = open(p, encoding='utf-8').read()
    pch = 'already patched'
    if PCH_MARK not in s:
        if s.count(PCH_ANCHOR) != 1 or s.count(TRAP_OLD) != 1:
            sys.exit('vmx_post: %s changed: no single REX_LOAD_U8 or ppc_trap definition' % p)
        s = s.replace(PCH_ANCHOR, PCH_BLOCK + PCH_ANCHOR, 1).replace(TRAP_OLD, TRAP_NEW, 1)
        if not a.check:
            open(p, 'w', encoding='utf-8', newline='\n').write(s)
        pch = 'patched'
    print('vmx_post%s: %d byte reversals, %d mask-row shuffles rewritten; pch %s' %
          (' (check)' if a.check else '', tfull, trow, pch))


if __name__ == '__main__':
    main()
