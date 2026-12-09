Copied from the working log on 2026-12-09.

# despike-live-1209: fix32 click despiker, live on the goggles (2026-12-09)
Context: the owner's own goggles, own ESP32 test transmitter (on air at gain 17 the whole time; no stop/gain commands sent). Receive-only decoder test.

## Commands
Confirmed undo (not needed): `ODJI_L1C2=write AMASK=0x04 HOOK_VARIANT=settlegap tools/swap_daemon.sh --std fix30`
Used: `ODJI_L1C2=write AMASK=0x04 HOOK_VARIANT=settlegap FIXV=fix32 tools/swap_daemon.sh --std fix32`
Check: the installed daemon on the goggles: sha 66134007c3b6cdb6b25a3174fe3354dc32d9b940679d0a64a2867944c3904950 = fix32. L1C2: 5 words MATCH then "5 writes applied"; empty windows 0.0% in every slice. Despike started ON (default).
Tools: scratch/despike/slice.sh (17 x 10 s fps.sh + wintime_report.py + set-despike status before/after), raw files kept privately

## Per slice (one bring-up, ~3 min each, mask 0x04, settlegap)
| slice | seq/s mean (min) | locked/s | empty / no-pic / picture % | despike demod ms/window | samples replaced per window | stalls |
|---|---|---|---|---|---|---|
| on1  | 17.8 (16.7) | 17.6 | 0.0 / 2.3 / 97.7 | 38.9 | 11.5 | none |
| off1 | 17.9 (17.0) | 17.7 | 0.0 / 2.9 / 97.1 | 34.8 | n/a (not counted when off) | none |
| on2  | 17.7 (16.6) | 17.6 | 0.0 / 2.2 / 97.8 | 38.9 | 11.4 | none |
| off2 | 17.8 (15.4) | 17.6 | 0.0 / 2.7 / 97.3 | 34.7 | n/a | none |
(demod ms/window = diff of dem_us_sum / diff of win count from `set-despike status`. Signal -38 throughout.)
bench_us_per_245760 (despiker alone, fixed test signal): 7.5..10.0 ms, above the 5 ms "leave OFF" guide of the build doc, but the cost shows as +4.1 ms per window in the decoder, hidden by the 2 parallel workers: seq/s and locked/s equal within noise.

## Verdict: INCONCLUSIVE on clicks, no harm seen
- The click counter only counts when ON: ~11 samples replaced per 245,760-sample window (0.005%), vs about 5,000 per window on the noisy host captures. This link is clean, so there is almost nothing to remove, and an OFF count does not exist, so "clicks drop clearly" cannot be shown here. Visual click counting was not possible (no capture).
- seq/s, locked/s, picture %, empty windows: equal within noise (17.7-17.9 / 17.6-17.7). No stalls, no freeze. Cost +4.1 ms demod per window.
- Rule: inconclusive and not worse -> keep fix32 with despike ON. A noisy-link test (lower ESP gain) would be needed to show the benefit; not done (the ESP gain must stay 17).

## End state
fix32 running, despike ON, 5 L1C2 writes, mask 0x04, settlegap. Final probe: 17.0 seq/s, locked 16.7/s, sig -38, daemon pid 22006, ESP on air. Undo not used; to go back: the fix30 line above (or `set-despike off` for the despiker only).

Reused/Adapted/New: Reused fps.sh, wintime_report.py, set-despike status counters, swap_daemon.sh FIXV. New: scratch/despike/slice.sh.
Files made: research/despike-live-1209.md (private working log) - this report - kept | (private working folder) and raw *.fps/*.st*/*.wintime.txt - measure script and data - kept
