#!/usr/bin/env python3
"""Direct calls between recompiled functions (run after every codegen; setup.sh does).

Every recompiled function sub_X is a weak alias of __imp__sub_X (DEFINE_REX_FUNC), so that a hook
(a strong sub_X in the app, e.g. src/game/spin_wait.cpp) replaces it at link time. The generated code
always calls sub_X, and a compiler never inlines a weak function: not in the same file, not with LTO.
This turns `sub_X(ctx, base);` into `__imp__sub_X(ctx, base);` for every sub_X that no source outside
the generated code names: the same function, which the compiler may now inline. The function tables
(<project>_register.cpp, _init.cpp) keep sub_X, so indirect calls still see the hooks.

Idea from mgr-nx-deko / masseffect-nx (tools/direct_calls.py); this is our own version.

  python3 tools/direct_calls.py <generated dir> <source dir or file>... [--hooked-out FILE]

Every sub_XXXXXXXX (8 hex digits) written in the given sources counts as hooked (slightly more than
needed, and safe). --hooked-out writes that list; build.sh checks the linked ELF against it: any strong
sub_X symbol (a hook) must be in it. Idempotent: calls already direct are left as they are.
"""
import os
import re
import sys

SUB = re.compile(r'(?<![0-9A-Za-z_])sub_([0-9A-F]{8})(?![0-9A-Fa-f])')
CALL = re.compile(r'(?<![0-9A-Za-z_])sub_([0-9A-F]{8})\(ctx, base\);')
SKIP_DIRS = {'generated', 'out', 'build', '.git', 'thirdparty_unused'}
EXTS = ('.c', '.cc', '.cpp', '.h', '.hpp', '.inc', '.inl', '.toml', '.txt', '.cmake', '.inja')


def hooked(roots):
    names = set()
    for root in roots:
        if os.path.isfile(root):
            paths = [root]
        else:
            paths = []
            for d, dirs, files in os.walk(root):
                dirs[:] = [x for x in dirs if x not in SKIP_DIRS and not x.startswith('build')]
                paths += [os.path.join(d, f) for f in files if f.endswith(EXTS) or f == 'CMakeLists.txt']
        for p in paths:
            try:
                text = open(p, encoding='utf-8', errors='ignore').read()
            except OSError:
                continue
            names |= {'sub_' + m.upper() for m in SUB.findall(text)}
    return names


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    out = None
    if '--hooked-out' in sys.argv:
        out = sys.argv[sys.argv.index('--hooked-out') + 1]
        args.remove(out)
    if len(args) < 2:
        sys.exit(__doc__)
    gen, roots = args[0], args[1:]
    hook = hooked(roots)
    files = sorted(f for f in os.listdir(gen) if '_recomp.' in f and f.endswith('.cpp'))
    if not files:
        sys.exit(f'direct_calls: no *_recomp.*.cpp in {gen}')
    direct = kept = 0
    for f in files:
        p = os.path.join(gen, f)
        text = open(p, encoding='utf-8').read()

        def rep(m):
            nonlocal direct, kept
            name = 'sub_' + m.group(1)
            if name in hook:
                kept += 1
                return m.group(0)
            direct += 1
            return '__imp__' + m.group(0)

        new = CALL.sub(rep, text)
        if new != text:
            open(p, 'w', encoding='utf-8').write(new)
    if out:
        with open(out, 'w') as o:
            o.write('\n'.join(sorted(hook)) + '\n')
    print(f'direct_calls: {direct} calls made direct, {kept} calls to {len(hook)} hooked names kept, '
          f'{len(files)} files')


if __name__ == '__main__':
    main()
