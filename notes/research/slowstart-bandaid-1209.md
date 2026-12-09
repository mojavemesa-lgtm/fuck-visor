# Slow-start bandaid: detect, record, redo (2026-12-09)

Context: our own Goggles 3, receive-only analog video add-on, own ESP32 colour-bar transmitter on at 5584 MHz. Nothing flashed; the daemon/hook (v2) is unchanged.
This is a BANDAID (cause of the slow start still unknown, see notes/BANDAID-slowstart.md). Main value = the record.

## What was built
- tools/slowstart_guard.sh: wraps every normal start-up. swap_daemon.sh hands over at its top (hook after `set -e`; skipped for `status`, DRYRUN, fake-ODJI tests, SLOWSTART=off / MODE=off).
  Detection = the daemon's own numbers (analog.status): lock share = d(demod_radio_locked)/d(demod_radio_frames) over 5 s windows after a 3 s settle, plus signal_db.
  Rules: signal_db <= -55 -> "no signal, unjudged"; first window >= 85 % -> GOOD; two windows in a row <= 60 % -> SLOW; else after 4 windows UNSURE (logged, no redo).
  SLOW + MODE=redo -> log, redo the same swap_daemon.sh start-up (`BANDAID` comment at the site), max 3 redos in a row (`GUARD:`), then "GAVE UP" line + console banner.
- Log on goggles: /data/local/tmp/slowstart.log (append-only, /data persists). One line per start attempt, good ones too, with lock % per window, locked/s, frames/s, signal_db, burst amp/noise, boot id, run id.
- tools/slowstart_pull.sh [--all]: copies the log to logs/slowstart-goggles.log and prints the summary (tools/slowstart_summary.py): starts, good, slow, redos, give-ups, unsure, no-signal, rate, trigger values per slow.
- tools/slowstart.conf (MODE=redo|log|off) and env SLOWSTART=log|off. Detect-only = `SLOWSTART=log tools/swap_daemon.sh` or MODE=log.
- tools/slowstart_fptest.sh: harness for the offline fingerprint cross-check. notes/BANDAID-slowstart.md: the note.
Why the daemon's lock share and not the fingerprint: it is available on every start with no extra radio access (the I/Q dumps need the radio to be idle and change the start), and it is exactly the label the 12-09 tests used. The fingerprint is the independent check.

## Tests (goggles, transmitter on)
1. Cross-check, 15 start-ups (txoff_cap-style bring-up with 6 raw I/Q dumps each, then the detector; scratch: (scratch data, not published)):
   - Detector: 11 GOOD, 4 SLOW, 0 unsure, 0 no-signal.
   - All 4 SLOW starts have the fingerprint (fpB g 1.20-1.53, circ 0.18-0.40, rho -0.03..0.00), locks 19-34 %.
   - 9 of 11 GOOD starts have a clean fingerprint (g 1.00, circ <= 0.01).
   - 2 odd GOOD starts: start 3 (lock 100.8 %, g 1.06, circ 0.12, rho +0.11: the known "odd, positive correlation" kind, correctly good) and start 12 (lock 90.8 %, g 1.15, circ 0.13, rho 0.00: a mild mismatch with the slow-type zero correlation; detector said GOOD at 90.8 %, one window). This is the one to watch: a possible borderline/missed mild slow start, or noise in the fingerprint. Not a false flag; at most 1 possible miss in 15.
   - False flags: 0 in 15 (good start never called slow).
2. End to end through swap_daemon.sh (v2), 30 start attempts counted in the log (scratch: .../e2e/, e2e.out):
   - Forced-slow redo path (SLOWSTART_FORCE_SLOW=1): redo happened, second attempt GOOD. Cap test (=9): redo, redo, redo, then GAVEUP with the banner (4 attempts); log lines carry inj=1(real=...).
   - Log-only mode with a forced slow verdict: action=logonly, no redo.
   - Transmitter off: verdict NOSIGNAL (sig_db -64), console "no signal, unjudged", no redo, even though lock was 44 %.
   - 12 natural start-ups: 12 real SLOW attempts out of 30 real attempts, redo chains cleared 10 of them; 2 runs hit the cap and GAVE UP (4 slow attempts in a row, twice). No false flag seen (every SLOW had locks 1.5-6 %, locked/s 0.4-2).
   - Final: pull script gave `starts=31 (+16 judge-only) ... give-ups=2 ... no-signal=1`, odd/slow lines listed with `--all` (logs/slowstart-goggles.log is committed).
3. Surprise to report: in the end-to-end (v2 cs hook) path the slow starts were much worse than in the fingerprint harness (lock 2-6 %, ~1 locked/s vs 20-34 %, ~7/s in the older reports), the rate was 40 % (12/30) instead of ~1 in 5, and slow starts clustered (SLOW followed SLOW 5 of 12 times; two 4-in-a-row). Small numbers; could be two slow depths, a worse rate on the v2 path, or slow starts that depend on the previous start (back-to-back restarts, goggles temperature). I did not test which; the log will show it (the `lock` and `locked_s` columns, `run`/`attempt`). The fingerprint was NOT measured on those 2-6 % starts.
   The cap of 3 therefore matters: with a 40 % chance each time, 4 slow in a row happens about 2.5 % of runs if independent, we saw 2 of 16.

## State of the goggles now
Live: v2 (marker v2, fix35 md5 a0081f31..., checked with tools/swap_daemon.sh status after the tests), ESP transmitter on. The bandaid is live in the PC-side start script only (nothing extra installed on the goggles except the log file /data/local/tmp/slowstart.log).
Undo: `SLOWSTART=off tools/swap_daemon.sh` (one start without it), or put `MODE=off` in tools/slowstart.conf; full removal: `cp tools/swap_daemon.sh.bak-20261209-slowstart tools/swap_daemon.sh` (or git revert the commit). Detect-only: MODE=log.
Cost: each start now takes about 8 s longer (3 s settle + one 5 s window), more with a redo.

## Next steps
- Run with MODE=log for 50+ starts to get the true slow rate without redo, and check the 2-6 % depth vs 20-34 % depth.
- Measure the fingerprint on a deep-slow start from the v2 path (needs the radio idle).
- Look at start 12 type (lock 91 %, mild fingerprint): consider GOOD_MIN 95.
