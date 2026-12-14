# Codegen A/B variants

ReXGlue's code generator (`thirdparty/rexglue/src/codegen`) carries the generator of
mgr-nx-deko's SDK (tuancapoo, a ReXGlue 0.10.0 fork, BSD-3-Clause; options from sa2-nx,
sasrt-nx and masseffect-nx), merged onto our Switch changes (`patches/rexglue-switch.patch`).
With every new option off it writes the same functions as before, plus its fixes: locals
handed over around indirect tail calls (`bctr`), `__save*`/`__rest*` keeping their
registers in ctx, `stwcx.` as `__sync_bool_compare_and_swap` (1,650 of 51,932 functions).

| Variant | Manifest | Options on top of nonvol |
|---|---|---|
| nonvol (1.1.0) | asurawrath_manifest_nonvol.toml | — |
| dietb | asurawrath_manifest_dietb.toml | skip_msr, dform_disp_split, fctiwz_inline, fcti_inline, div_inline, fp_moves_modeless, fp_compares_modeless, fp_mode_lookahead (past_branch off), fp_copy_pairs |
| diet | asurawrath_manifest_diet.toml | dietb + non_argument_as_local with its keep list (62 functions) |

Checks made on the generated code (2026-12-14):

- `skip_msr`: all 394 `mtmsrd r13,1` sections of the game wrap a `lwarx`/`stwcx.` pair,
  which is already a compare-and-swap.
- `dform_disp_split`: on the Switch the physical-view fold (0xC0000000/0xE0000000 onto the
  one physical mapping, no mirror views under kaiHEN) is taken from the base register, not
  from reg + disp (`REX_ADDR_D` in pch_h.inja). They differ only for an access that crosses
  the end or the start of physical memory. r1-based accesses become `REX_*_STACK_D_*`
  (plain, as `stack_not_volatile`).
- `non_argument_as_local`: mgr-nx-deko's `tools/non_argument_audit.py`, run on code
  generated with `skip_lr = false` (skip_lr drops `mflr r12`, which reads as an r12
  argument everywhere). Without the option: 278 functions read r0/r2/r11/r12/f0/v32-v63 on
  entry (the `__save*`/`__rest*` helpers, 52 SEH/`__finally` funclets taking their owner's
  frame in r12, the stack probe, 7 audio vector functions reading v57-v63 first) and one
  `__finally` fragment hands r11 back. With the option and the keep list (those functions,
  the EH continuation jump `mr r12,r5; bctr`, the r11 fragment): the same 278 entry sets,
  HANDOVER 0, RET 0.

Static effect vs 1.1.0: `.text` 52.3 MB -> 47.3 (dietb) -> 45.3 (diet); `msr fpcr` 52,622 -> 43,034.
NROs: `Z:\aw360-switch2\ab-codegen\` (Trishula-ref-1.1.0, Trishula-dietB, Trishula-diet).
Console measurements: see the table below (frame counter L3+R3, diag.txt / hitch.txt).

| Build | Place | Dock / handheld | fps | Main thread % | Notes |
|---|---|---|---|---|---|
| diet | boot, title, chapter 1 (S000) to ~3 min | handheld, 720p, diag.txt | 29.2-30.0 in play | 41-57 % (80 % for 10 s while BC-S000_L01 streams in) | 2026-12-14 (console clock 12-17): no crash or hang (the boot hang of 2026-12-11 is gone). Hitches: loads (733 ms chapter load), the diag dumps every 10 s, and 6 in play (61-415 ms). No reference run yet in the same place |
| dietb | same path as the diet run (file opens within 1-2 s) | handheld, 720p, diag.txt | 29.4-30.2 in play | play 50.7 % mean (diet 49.3 %), from L01 to the end 54.3 % (diet 52.3 %), L01 streaming peak 84 % | 2026-12-14: no crash. 10 hitches in play (60-258 ms), diet 7 (61-415 ms). Logs in Z:\aw360-logs\dietB |
| nonvol (1.1.0) | same path (L01 streaming peak in the same 5 s windows as both diets) | handheld, 720p, diag.txt | 29.2-30.2 in play | play 55.0 % mean, from L01 to the end 56.8 %, peak 83 % | 2026-12-14: 12 hitches in play (62-149 ms). Logs in Z:\aw360-logs\ref |

Result (one run each, chapter 1, ~3 min): main thread in play 55.0 % (1.1.0) -> 50.7 %
(dietb, -8 %) -> 49.3 % (diet, -10 %); over L01 to the end 56.8 -> 54.3 -> 52.3 %. Frame rate
unchanged (already 30 there); hitches in play of the same kind (zone streaming): 12 / 9 / 7.
No crash in any of them.

## On top of diet (default build since 2026-12-14)

- **Direct calls** (`tools/direct_calls.py`, run by setup.sh after codegen): `sub_X(ctx, base)`
  becomes `__imp__sub_X(ctx, base)` when no source outside the generated code names sub_X (8
  names; the 3 real hooks are spin_wait.cpp's). sub_X is a weak alias, which no compiler inlines;
  `__imp__sub_X` is the same function and can be inlined. 154,063 calls. build.sh stops if the ELF
  has a strong sub_X (a hook) the tool did not know.
- **Hot function order** (`tools/hot_order.py` -> `hot_functions.ld`, linked with
  `--section-ordering-file`): the 1,498 functions sampled on the console (the 1.1.0 and dietb runs
  of chapter 1, main thread, core 1 worker, GPU thread) first in `.text`, hottest first, after
  `.crt0`. build.sh checks `_start` is still at 0. Remake it from a new `prof.txt` (diag.txt on)
  and the ELF of the build that wrote it.
- **ThinLTO** on the game code (`AW360_LTO`, on): Clang bitcode, linked through LLVM's gold plugin
  (LLVMgold.so of the same clang) in devkitA64's GNU ld. The back end does not see the compile
  line's code generation flags, so CMakeLists.txt passes them: mcpu, function/data sections and
  `-emulated-tls` (without it thread_local turns into native TLS, `mrs tpidr_el0`; build.sh stops
  on any). The registry and init tables are left out (-O1, no LTO).
- Not taken: mgr-nx-deko's PGO uses GCC's gcov; the game code is built by Clang, which has no
  profile runtime for this target.

Final build (diet + direct calls + ThinLTO + hot order), 2026-12-14, docked (900p shown at 1080p,
CPU 998 MHz), diag.txt, 8.5 min from boot to the end of episode 1 (boss cutscene, EyeCatch): no crash,
sound clean, 29.1-30.2 fps in play (lowest 5 s window 28.7). Main thread over the chapter-1 stretch the
handheld runs measured (same windows): 51.6 % docked, against 55.0 % for 1.1.0 handheld (1,100 MHz);
scaled by the clocks that is about 47 % handheld (an estimate, not a measurement). Highest window
in the whole run 65.6 % (88 % while L01 streams in, as in every build). Hitches in play: zone
streaming as before (8 between 60 and 180 s; hitch.txt keeps the first 60). Logs in Z:\aw360-logs\final.

## Second round (after 1.2.0): mgr-nx-deko's vector and float steps

- `rex/ppc/intrinsics.h` from mgr-nx-deko's sdk (BSD-3): on AArch64 the VMX helpers are the one
  NEON instruction (vperm as one TBL over 32 bytes, vctsxs/vctuxs as FCVTZS/FCVTZU, saturating add,
  signed averages, unsigned compares, per-lane shifts) instead of simde's x86 emulation. Its tests
  (mgr/sdk/tests, run on the PC against our header) pass: 0 differences over 19 M + 3 M + 4 M cases.
- `rex/ppc/context.h`: `compare()` with the quiet comparison builtins (one fcmp for the four CR
  flags); same truth table, checked on every pair of 0, -0, denormals, infinities and NaNs.
  `-DREX_NO_FAST_FCMP` restores the old form.
- `tools/vmx_post.py` (ours, run by setup.sh after direct_calls.py): 16,818 aligned vector
  byte reversals as REV64 + EXT, 1,540 unaligned mask-row shuffles as a bare TBL, the constant
  word shuffles as permutations, ppc_trap cold and out of line. One file (recomp.159), Clang:
  -1.0 % instructions, vector loads 740 -> 546 (the mask loads), TBL 366 -> 22. The word shuffles
  barely change with Clang (it already saw through simde's lane chains).
- Not taken: guest_cas (our Clang build already emits one `casal` with no trailing `dmb`: LSE on
  the A78C; GCC on the Switch 1's A57 is what needed it).

Second round on the console, 2026-12-14: docked, diag.txt, the same path as the final 1.2.0 run
(episode 1 to its boss cutscene and on, 9 min), no crash. Main thread averaged between the same
zone loads: 34.5 % against 35.1 % (-1.8 %); per segment between -3.2 and +2.2 points, which is
the noise of a hand-played run. Slow windows and hitches as before; the longest hitch (320 ms at
266 s) is the L02 zone stream, with the main thread at 30 %. Logs in Z:\aw360-logs\round2.
Kept in the default build (no regression, smaller vector code), not worth a release on its own.
