#!/usr/bin/env python3
"""Heap accesses outside loops as plain loads/stores (step 1 of trimming volatile).

  python3 -I tools/plain-heap.py <generated/nonvol> <generated/plain>

Copies ReXGlue's generated code and, in each guest function, rewrites REX_LOAD_Ux /
REX_STORE_Ux that lie outside every loop to REX_LOAD_PLAIN_Ux / REX_STORE_PLAIN_Ux (defined
at the end of the copied pch). The compiler may then pair, forward and drop them.

Why outside loops only: a guest spin-wait ("reload this word until another thread changes
it") is a loop; with a plain load the compiler could read the word once and spin forever.
A loop is the text between a label and a backward goto to it (every cycle in the function
crosses such a range). Code outside all of them runs once per call, and guest functions are
noinline and weak with no LTO, so no load can be cached across calls. Fences (sync/lwsync)
are std::atomic_thread_fence, which the compiler does not move plain accesses across. The
build has -fno-strict-aliasing, and the plain types are aligned(1): PPC allows unaligned lwz.
"""
import os
import re
import sys

LABEL = re.compile(r'^(loc_[0-9A-F]+):')
GOTO = re.compile(r'goto (loc_[0-9A-F]+);')
ACCESS = re.compile(r'REX_(LOAD|STORE)_U(8|16|32|64)\(')

MACROS = r'''
// ---- plain heap accesses (aw360-switch/tools/plain-heap.py) ---------------------------------
// Accesses outside every loop of a guest function: no volatile, so the compiler may pair,
// forward and drop them. Accesses inside loops keep the volatile REX_LOAD/STORE (spin-waits).
typedef u16 __attribute__((aligned(1))) rex_u16_ua;
typedef u32 __attribute__((aligned(1))) rex_u32_ua;
typedef u64 __attribute__((aligned(1))) rex_u64_ua;
#define REX_LOAD_PLAIN_U8(x) (*(const u8*)(base + (u32)(x) + REX_PHYS_HOST_OFFSET(x)))
#define REX_LOAD_PLAIN_U16(x) __builtin_bswap16(*(const rex_u16_ua*)(base + (u32)(x) + REX_PHYS_HOST_OFFSET(x)))
#define REX_LOAD_PLAIN_U32(x) __builtin_bswap32(*(const rex_u32_ua*)(base + (u32)(x) + REX_PHYS_HOST_OFFSET(x)))
#define REX_LOAD_PLAIN_U64(x) __builtin_bswap64(*(const rex_u64_ua*)(base + (u32)(x) + REX_PHYS_HOST_OFFSET(x)))
#define REX_STORE_PLAIN_U8(x, y) (*(u8*)(base + (u32)(x) + REX_PHYS_HOST_OFFSET(x)) = (y))
#define REX_STORE_PLAIN_U16(x, y) (*(rex_u16_ua*)(base + (u32)(x) + REX_PHYS_HOST_OFFSET(x)) = __builtin_bswap16(y))
#define REX_STORE_PLAIN_U32(x, y) (*(rex_u32_ua*)(base + (u32)(x) + REX_PHYS_HOST_OFFSET(x)) = __builtin_bswap32(y))
#define REX_STORE_PLAIN_U64(x, y) (*(rex_u64_ua*)(base + (u32)(x) + REX_PHYS_HOST_OFFSET(x)) = __builtin_bswap64(y))
'''


def transform(lines, stats):
    starts = [i for i, l in enumerate(lines) if l.startswith('DEFINE_REX_FUNC(')]
    starts.append(len(lines))
    for a, b in zip(starts, starts[1:]):
        labels = {}
        for i in range(a, b):
            m = LABEL.match(lines[i])
            if m:
                labels[m.group(1)] = i
        in_loop = [False] * (b - a)
        for i in range(a, b):
            for target in GOTO.findall(lines[i]):
                t = labels.get(target)
                if t is not None and t <= i:
                    for k in range(t, i + 1):
                        in_loop[k - a] = True
        for i in range(a, b):
            n = len(ACCESS.findall(lines[i]))
            if not n:
                continue
            if in_loop[i - a]:
                stats['kept'] += n
            else:
                lines[i] = ACCESS.sub(r'REX_\1_PLAIN_U\2(', lines[i])
                stats['plain'] += n


def write_if_changed(path, text):  # unchanged files keep their date: ninja skips them
    try:
        with open(path) as f:
            if f.read() == text:
                return
    except OSError:
        pass
    with open(path, 'w') as f:
        f.write(text)


def main(src, dst):
    os.makedirs(dst, exist_ok=True)
    stats = {'plain': 0, 'kept': 0}
    for name in sorted(os.listdir(src)):
        s, d = os.path.join(src, name), os.path.join(dst, name)
        if not os.path.isfile(s):
            continue
        if name.startswith('asurawrath_recomp.') and name.endswith('.cpp'):
            with open(s) as f:
                lines = f.read().split('\n')
            transform(lines, stats)
            write_if_changed(d, '\n'.join(lines))
        elif name == 'asurawrath_pch.h':
            with open(s) as f:
                text = f.read()
            text += MACROS  # the pch is #pragma once: at its end, after REX_PHYS_HOST_OFFSET
            write_if_changed(d, text)
        else:
            with open(s) as f:
                write_if_changed(d, f.read())
    print(f"plain-heap: {stats['plain']} accesses plain, {stats['kept']} kept volatile (in loops)")


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
