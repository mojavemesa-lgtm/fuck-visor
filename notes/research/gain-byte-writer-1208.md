# Gain byte 0x712161a4: who writes it? (offline, 2026-12-08)

Offline reading only (no adb, no goggles, no source edits). Input: `(scratch folder, not in the repo)`
(313,984 B = 0x4ca80, loaded at 0x71000000 as the AP sees it). Tools: capstone 4.0.2 Thumb-2 with resync (121,096
instructions decoded), python3 -I. Scratch scripts kept in `a scratch folder (not in the repo)` (full.py -> full.asm,
consts.py/recs.pkl literal+movw/movt index, q.py/q2.py/dis.py/stride.py/w27.py). No Ghidra project and no symbol list for
this image exists in the repo or under a disk with free space (searched); earlier notes used only ad-hoc disassembly
(notes/radio-gate.md:32-34). radare2 present, not needed. Nothing installed.

## Verdict first
**The code that writes the cycling byte is NOT in l1c_bllk.bin** (MEASURED by four independent scans, below).
This image only READS the table that byte sits in, and it never reads the byte itself. So there is no table patch, no
skippable call and no flag to propose from this file: a "hold one gain value" patch cannot be built from the evidence we
have. This is consistent with (and explains) the live failure recorded as an earlier correction (earlier failed-attempts log): holding the RAM
byte changes nothing because nothing in the L1C BLLK code consumes it.

This is a negative result on ONE image, not a dead end for the question: the search is cheap to repeat and section 4 names
exactly what new input would make it succeed (a plaintext dump of the second L1C chunk, or one live r32 burst). Nothing
was damaged or changed - the whole job was reading a file on the PC.

Brief vs. notes: the brief calls the byte "maybe the real gain setting"; notes/gainhold-live-1208.md and
research/adversarial-deadthird-1208.md section 3 already measured that holding it does not move the RF level. This report
does not overturn either side - it removes one candidate mechanism (a BLLK-code writer) and leaves the gain-step register
itself unfound.

## 1. Address mapping - SOLVED (MEASURED, two-sided)
The L1C core's own view differs from the AP's view, which is why every earlier literal search for `0x712161a4` failed.
- Literal histogram of 2,535 resolved pool/`movw+movt` constants: 736 constants in 0x2000xxxx-0x2008xxxx (DTCM),
  ~370 in 0x000xxxxx (ITCM/own code+data), plus 0x50-0x52 MMIO and 0x73xxxxxx SHARERAM. No constant anywhere in
  0x71xxxxxx. => ITCM is at 0x00000000 and DTCM at 0x20000000 for the L1C core; the AP sees them at 0x71000000 and
  0x71200000. So `AP 0x712161a4 == L1C 0x200161a4` (ARGUED from the histogram, confirmed next line).
- Confirmation: the only two literals that land in the table's range are `0x20016180` (loaded at 0x710161a2 and
  0x71036ca4) and `0x200174c0` (loaded at 0x71016188). Against the live reads in notes/gainlink-1208.md:19 and
  notes/live-1208b.md:26-27 (record 0 state word at 0x712161a4, record 87 at 0x712174ac, stride 0x38, 88 records):
  table = [0x71216180, 0x712174c0) = 0x1340 B = 88 x 0x38, i.e. base 0x20016180 and end 0x200174c0 exactly. MEASURED.
- Therefore the cycling byte is **field +0x27 of record N**, record N at base + N*0x38, and `0x712161a4` is record 0's
  word at +0x24 (bytes +0x24=0x00, +0x25=0x01, +0x26=0x2b, +0x27 = 0x0a/0x2b/0xec). MEASURED (layout from the live
  word 0x??2b0100).
- Grouping: at 0x71036c9e-0x71036cb0 the pointer is `0x20016180 + r5*0x4d0 + idx*0x38` (`movs r0,#0x4d; mul r2,r5,r0;
  add r6,r0,r2 lsl #4`), 0x4d0 = 22*0x38. So the 88 records are **4 groups of 22** (r5 = 0..3, antenna/slot index).
  MEASURED. This matters for any future patch: a per-group hold is possible, 22 records at a time.

## 2. Writer search - four scans, all negative (MEASURED)
1. **Address/literal scan.** Every resolved literal and movw/movt pair in the image: no `0x200161a4`, no `0x712161a4`,
   no other constant inside [0x20016180, 0x200174c0) except the base and the end. The only code that can reach the table
   statically is the two functions in section 3.
2. **Store scan.** All 539 stores at struct offsets 0x24-0x27 and all 24 `strb` at +0x27 in the image, each with 40
   lines of backward context. Every one whose base pointer is traceable belongs to a different structure: the 0x28-stride
   descriptor built at 0x7100702c-0x71007160 (base `0x200350a8 + sb*0x580 + (cnt&0x1f)*0x2c`) and the same layout again
   at 0x7101e9c0-0x7101ec32 (`r6 + sl*0x28`), the 0x20034e38 / 0x20034e00 rings (stride 0x138), MMIO shadows. The
   0x22/0x23/0x24h/0x26/0x27/0x2a/0x2b field pattern is a **shared record layout** used by those rings too - that is the
   trap here: it looks like our table (halfword 0x0100 at +0x24, byte 0x2b at +0x26, a byte at +0x27) but the stride is
   0x28/0x138, not 0x38. MEASURED.
3. **Stride-idiom scan.** All 0x38-stride pointer computations in the image (`rsb rX,rY,rY,lsl #3` then `add ...,rX,lsl #3`,
   14 sites: 0x7101051c, 0x71016288, 0x71016342, 0x71019b56, 0x71019ba2, 0x71023526, 0x71036caa, 0x71039c4c, 0x71039cb6,
   0x7103c53c, 0x7103e36c, 0x7103e6fe, 0x7103eb9c, 0x7103f042). **None** is followed within 25 instructions by any store
   at +0x24..+0x27. MEASURED.
4. **Value scan.** No byte sequence `0a 2b ec` / `ec 2b 0a` anywhere in the file; no literal 0x0a2b0100 / 0x2b2b0100 /
   0xec2b0100 / 0x002b0100; no 3-entry table of 10/43/-20 in any order (searched as bytes and as words). So the three
   values are not a constant table in this image - they come from outside it (calibration, the other L1C chunk, or a
   hardware/DSP status copy). MEASURED (absence), ARGUED (interpretation).

Residual hole in the method (so later readers know what was NOT excluded): a writer that receives the record pointer as a
function argument, or loads the table base from a DTCM pointer variable rather than a literal, would be invisible to all
four scans. Closing that needs a call-graph walk over ~120k instructions (about half a day, offline) - worth it
only if unblock A below comes back empty.

## 3. What this image does with the table (MEASURED, read-only)
- `0x71016170` (function start, `push.w {r4-fp,ip,lr}`, ends 0x71016366): loads `0x20016180` into sl and
  `0x200174c0` into r0, then works on a **sibling table at 0x200174c0 + idx*0x210** (33*16), storing record fields
  0x00, 0x04, 0x08-0x0c, 0x0d, 0x0f, 0x13-0x17. Index comes from `ldrb [r0,#0x80] & 3` (same 0..3 group index) and the
  count from `ldrb [r4,#4]`. It is an initialiser/reset for that sibling table. It never touches +0x24..+0x27.
- `0x71036c82`-onward (inside a large frame-handling function; calls 0x7102c7b4, 0x710156fc, 0x7102ae74, 0x7102e944,
  0x7102d280, ...): computes the record pointer as in section 1 and reads only `byte +0x00` (`&3`) and `byte +0x13`.
  It never reads or writes +0x24..+0x27.
- So **nothing in l1c_bllk.bin consumes the cycling byte**. A RAM patch of +0x27 can upset nothing in this image
  (MEASURED). That is a useful safety result even though the hold is useless: the earlier live writes were harmless, as
  observed.

## 4. Where the writer can still be (ARGUED) and what would unblock it
- The dumped BLLK chunk is only part of the L1C firmware. research/rx-gate-firmware.md:24 records a second chunk,
  **L1C2 / "l1c_seg1", 330,104 B (0x50978)**, for which we have no plaintext (captures/sparrow2_1600/l1c.img and
  (scratch folder, not in the repo) are still encrypted, entropy 7.96). The byte is most likely written there,
  or by the RX DSP / a DMA status write-back into DTCM.
- **Unblock A (read-only, needs one bring-up):** dump L1C2 in plaintext with the same route that produced this file -
  OpenDJI `sdr/sparrow2_lk_dump.py` with `--region` for the L1C2 load address (the BLLK recipe is in
  notes/fix14-and-dump-plan.md:7,22). Then rerun the four scans above (scripts in a scratch folder (not in the repo), ~2 min).
  Writes nothing persistent on the goggles.
- **Unblock B (live, cheap, no writes):** read 0x71216180..0x712174c0 (the whole table) plus the words just past it twice
  inside one cycle phase and diff: if only +0x27 of the 88 records changes, it is a status copy; if a neighbouring
  pointer/counter changes with it, that word identifies the producer. One r32 burst.
- **Unblock C (not available today):** a DWT data watchpoint on 0x200161a7 would name the writing PC directly, but our
  add-on runs on the AP (M7), not on the L1C core, so it cannot set the L1C's DWT.

## 5. Patch / runtime-hold proposals: withdrawn, with reasons
- **Table patch (three equal entries): nothing to patch.** There is no table of the three values in the file (scan 4) and
  no writer to redirect (scans 1-3).
- **Skipped call: nothing to skip.** The two functions that reach the table do not write the byte, so skipping either
  would only break the sibling-table init or frame handling.
- **Flag / RAM hold from sim/hook_m7pick/: possible but pointless, and already measured.** The mechanics are proven and
  already in the repo: 0x71200000-0x712FFFFF is inside the hook's existing guard (sim/hook_m7pick/s2_addr_guard.h:66-67
  `S2_L1C_LO/HI`), and SlayMedia's `odji_agc_task` pattern (2 ms task, read-modify-write byte 3 of word 0 of all 88
  records, one dsb; (scratch folder, not in the repo):923-960, task created at :1389) was ported and measured by
  us as fix20+gainhold: the value sticks 90-94 % and the RF level does not move (earlier failed-attempts log,
  private run notes). Undo for any such RAM write is a reboot / fresh bring-up; nothing is persisted. If a
  future hold is wanted anyway, the correct target is now known to be byte +0x27 of each 0x38 record over
  [0x71216180, 0x712174c0), optionally one 22-record group at a time (0x4d0 apart).
- Recommendation: do not spend another live slot on holding this byte until unblock A or B names a real producer.
- Nothing flashed, nothing proposed for flashing.

Reused/Adapted/New: Reused - the dumped l1c_bllk.bin, the address-mapping note (radio-gate.md:32), the live table
geometry from notes/gainlink-1208.md and notes/live-1208b.md, SlayMedia's task pattern as reference only.
New - the capstone resync disassembly + literal index and the four scans (a scratch folder (not in the repo), re-runnable).
Files made: this report (kept); a scratch folder (not in the repo)*.py + full.asm + recs.pkl (scratch, cheap to rebuild).
