# Stall fix: the "settle gap" radio add-on (2026-12-08/09)

**Result:** the capture stall (DMA write pointer stuck at 0 after about 2-4 minutes) stopped happening.
0 stalls in 40 minutes with the fix, against 8 stalls in 20 minutes without it on the same setup (and 23 in 60.6 minutes
from earlier logs). A later bring-up then ran 47 minutes (2800 s, 2026-12-09 00:39 to 01:26) without a stall.
One unit, one firmware.

**What it changes:** before arming the next capture, the radio add-on waits until the capture-off write has been in force
for at least one whole 1 ms tick (at most 2 ms, and only when the arm comes right after an empty window). The streaming
path already had this minimum; the single-capture path did not, so it raced. Source: `sim/patches/03-m7pick-settle-gap-stall-fix.patch`
(against `sim/hook_m7pick/hook_m7pick.c`). `tools/swap_daemon.sh` uses it by default for fix30/fix32
(`HOOK_VARIANT=settlegap`; `HOOK_VARIANT=` empty = plain m7pick).

The full measurement log follows (paths under `research/` and `bin/` refer to the private working repo).

---

# settlegap live A/B (2026-12-08 23:38 -> 12-09 00:39, helper, owner away)
Plan: research/stall-rootcause-review-1208.md. Blob `bin/s2_ap_hook_g3.m7pick-settlegap.bin` sha256 072579f0...f9b95d26cd
(waits up to 2 ms before a capture arm, only when the arm comes < 2 ticks after the last freeze). Control: m7pick 5a6e0965...983a795b.
Daemon fix30, set-amask 0x04, m7 2, logger FIXV=fix30, SWAPFAST + BRINGUP_TRIM default on, ESP ON AIR 5584 gain 17 all through.
Numbers: `python3 -I research/settlegap/analyze.py LABEL HH:MM:SS-HH:MM:SS ...` (outputs saved in research/settlegap/*.txt).
fps "running" = rate.log frame/locked counter deltas with sinceBU >= 20 and frames moving; "net" = all frames / wall time.

## How the add-on was switched (env var, nothing overwritten)
- OpenDJI `sdr/s2_ap_bringup.py` (commit 308d595): in the m7pick branch, `HOOK_VARIANT=<v>` pushes `sdr/s2_ap_hook_g3.m7pick-<v>.bin`
  (missing file -> ERROR, no silent fallback). The blob copy sits there (gitignored); source copy in this repo's bin/.
- tools/swap_daemon.sh fix30 case: `HOOK_VARIANT=${HOOK_VARIANT-settlegap}` = settlegap is the DEFAULT now; `HOOK_VARIANT=` (empty)
  = plain m7pick. Prints "hook blob: m7pick-settlegap" / "hook blob: m7pick".
- tools/stall_logger.sh passes HOOK_VARIANT (also an empty one) into its unit and names it in the "logger start" line.
- The m7pick blob at its old path was NOT touched (sha 5a6e0965 checked).

## Results
```
                         wall      d_fullswap  per min  bring-up -> onset (s)            slowstart  running fps dec / locked  net dec / locked
settlegap live 23:38-00:18 40.0 min  0          0.000    none (one bring-up ran 2400 s)  0          22.08 / 11.77              21.93 / 11.70
m7pick live   00:18-00:38  20.0 min  8          0.400    67 76 110 169 105 96 78 161     4          23.95 / 10.50              17.58 / 7.57
                                                         mean 108, median 105
m7pick logs   22:11-23:37  60.6 min  23         0.379    mean 118, median 116, 84-172    2          23.56 / 10.49              15.10 / 6.72
(windows 22:11:22-22:34:50, 22:52:10-23:09:45, 23:14:36-23:26:00, 23:29:40-23:37:50; DMARESET test and manual gaps cut out)
```
Times between stalls (wall, onset to onset): m7pick live 96 162 251 126 114 97 180 s (mean 147); logs mean 160 s (114-229).
settlegap: no stall, so no interval; the single bring-up at 23:38:07 was still healthy at 00:18 (> 2400 s, baseline max 172 s).
PICLOSS: settlegap none. m7pick live 27 27 26 27 26 27 27 27 s (214 s in 20 min = 18 % of the time). Logs: 14 lines, 46-47 s
(LADDER_AB=0, old swap), 35 s (SWAPFAST), 26-27 s (BRINGUP_TRIM); mean 38 s.
fps at equal uptime (sinceBU 50-150 s, logs vs settlegap): decoder 23.8/22.0 -> 22.3-23.0, locked 10.6/9.6 -> 11.7-12.0.
So the decoder counter is ~6 % lower but LOCKED (picture) frames are ~11-12 % HIGHER, and net picture over wall time is
+55 % (11.70 vs 7.57 locked/s live) because no stall time is lost. The predicted cost was -0.8 %; why decoder frames drop more
while locked frames rise is not known (guess, unchecked: fewer junk windows right after an empty one).
The 4 slowstart_fullswap in the m7pick control are the known bad-start fault (not counted as stalls).

## Verdict: KEEP. settlegap is the default add-on for fix30.
0 stalls in 40 min vs 8 in 20 min live and 23 in 60.6 min from logs (expected ~15 in 40 min; Poisson chance of 0 is ~3e-7).
Strong win by the review's scale (0-2 = strong). The review's "80 s dead zone" doubt stays open, but the race fix clearly works.
Next per review: repeat 40 min; watch for any late stall in the long run; the logger keeps catching anything.

## Undo
`pkill -f '[s]tall_logger'`; `cd ~/dji-g3-analog && HOOK_VARIANT= tools/swap_daemon.sh --std fix30`; logger:
`cd ~/dji-g3-analog/tools && HOOK_VARIANT= FIXV=fix30 setsid nohup ./stall_logger.sh >/dev/null 2>&1 &`. Permanent: edit the
fix30 line in tools/swap_daemon.sh back to `export ODJI_HOOK=m7pick` (git diff shows it).

## End state 00:39
fix30, set-amask 0x04, m7=2, hook m7pick-settlegap, frames rising (178 -> 250 in 3 s), logger unit stall-logger-003933 (no
HOOK_VARIANT = default settlegap). ESP `bars status` (read-only, 00:39:45): ON AIR, 5584.000 MHz, gain step 17.
