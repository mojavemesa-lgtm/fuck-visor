Copied from the working log on 2026-12-09.

# AnalG3N L1C2 mute-lock, live on fw 01.00.1600 (2026-12-09)
Result: ALL 5 words match fw1600 stock. The 5 writes remove the dead third completely (empty windows 51.8% -> 0.0%). Cost: decoder 23.9 -> 17.8 seq/s (still > 15).

## Undo (kept in front)
- Today's setup (settlegap, fix30, mask 0x04, MRC off): `AMASK=0x04 HOOK_VARIANT=settlegap tools/swap_daemon.sh --std fix30` (a fresh bring-up drops L1C2 writes). Note: the daemon on the goggles before this job was build 192d284b (fix30mrc, MRC off); the undo reinstalls plain fix30 (the standing build before the MRC job). ESP never touched (stayed at gain 17 on air; sig -38..-89).
- If adb is gone: `(other repo checkout) adb --yes --no-telemetry`, then the swap above. Not needed.
- Backups: OpenDJI/sdr/s2_ap_bringup.py.bak-20261209-l1c2 ; tools/swap_daemon.sh.bak-20261209-l1c2.

## Step 1: raw words
Read at bring-up (LK console, after the Band-4 patch, before the AP boot trigger): `dw 0x7302a600 0x400` (0x100 words). Raw file kept privately (64 lines of 4 words, plain text, not all-zero). First line: 0x7302a600: 00dcf245 1202e9cd 21019a26 fd74f036. Second read of same range at the writing bring-up: dw_a600_w.txt.

## Step 2: match table (AnalG3N stock words from sdr/s2_ap_hook.c:507-513, the "enable=0 restore" list)
| addr | expected stock | read on fw1600 | 
|---|---|---|
| 0x7302a710 | 1a12ea4f | 1a12ea4f MATCH |
| 0x7302a798 | ea4f1012 | ea4f1012 MATCH |
| 0x7302a79c | 98261a10 | 98261a10 MATCH |
| 0x7302a860 | faf1fbb2 | faf1fbb2 MATCH |
| 0x7302a890 | d10fb00e | d10fb00e MATCH |
(identical on two separate bring-ups). The sixth word 0x7302a87c (beq.n, their hold_slot option) is not written by the shell script; not touched.
Writes (script order): a710=0a02f04f a798=f04f1012 a79c=98260a02 a860=0a02f04f a890=d10fa00e (all five, via LK `mw`).

## Step 3: numbers (same mask 0x04, settlegap, fix30; ~215 s windows; tool tools/wintime_report.py + fps probe scratch/mrc-live/fps.sh, 18 x 10 s)
| | no writes | 5 writes |
|---|---|---|
| decoder seq/s (mean of 18 x 10 s) | 23.9 (22.3..26.6) | 17.8 (16.6..18.5) |
| radio locked frames/s | 6.4 | 17.7 |
| windows/s (wintime) | 25.6 | 17.8 |
| windows picture / data-no-pic / empty | 19.9 / 28.2 / 51.8 % | 96.8 / 3.2 / 0.0 % |
| gate period | 507.03 ms fit, 372 edges, dead run ~151 ms (30% of cycle) | no edges: no gate cycle |
| stalls | none seen | none seen |
rms of a picture window p50: 1682 x0.1 -> 17621 x0.1 (strong signal in every window; the old picture windows were mostly the strong third of the cycle).
Raw: scratch/l1c2/{base,wr}.fps, {base,wr}.wintime.txt/.csv.
Reading: the old baseline's decoder counter counts also non-locked frames (holdover snow), so 23.9 vs 17.8 is not a worse picture: locked frames triple (6.4 -> 17.7 /s). Why fewer windows/s: every window now carries a full picture (35 ms transfer), so the USB path limits to ~18/s.

## Step 4: 10 min soak with the writes
62 x 10 s (02:50..02:01 clock of the goggles host): seq/s mean 17.8, min 15.0 (one slow 10 s slice, no stall), locked 17.7/s, signal -38 throughout, daemon alive (pid 18517). No freeze. Raw: scratch/l1c2/soak10.fps.
END STATE: goggles left RUNNING WITH THE 5 WRITES (daemon fix30, mask 0x04, settlegap). Last probe 17.2 seq/s, ESP still on air (sig -38). To go back: scratch/mrc-live/undo.sh.

## Opt-in switch
`ODJI_L1C2=write tools/swap_daemon.sh --std fix30` (env var, default off; `read` = read and compare only). Implemented in OpenDJI/sdr/s2_ap_bringup.py (patch: research/combine/s2_ap_bringup-l1c2.patch (private working log)): reads, compares all 5 words, writes only if all match, else prints "L1C2 words differ: NO write". swap_daemon.sh passes the env through; header comment added.

Reused/Adapted/New: Reused the bring-up lk_cmd + band-4 check pattern, wintime_report.py, mrc-live/fps.sh, undo.sh; Adapted AnalG3N's 5 writes (their guard word plus stock words from their s2_ap_hook.c); New: ODJI_L1C2 block in s2_ap_bringup.py, scratch/l1c2/meas.sh.
Files made: research/analg3n-mutelock-live-1209.md (private working log) - this report - kept | research/combine/s2_ap_bringup-l1c2.patch (private working log) - the bring-up change - kept | scratch/l1c2/meas.sh - 3 min read-only measure - kept | scratch/l1c2/* - raw data - kept
