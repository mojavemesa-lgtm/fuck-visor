# Slow start-up tests: transmitter off at start-up (test 1) and memory window (test 2) - 2026-12-09

Context: our own Goggles 3, receive-only analog video add-on; test transmitter = own ESP32 "fpv-bars-tx" colour bars,
about 3 inches away on channel 5584 MHz. Nothing was flashed, no partition touched. Not committed.

## Versions
- Before: goggles on v2 (marker `v2`, daemon md5 a0081f31d13dfa77de2f73efa5a771c2 = fix35; raw data not published). ESP was ON AIR at 5584.
- After: `tools/swap_daemon.sh status` -> `marker: v2 daemon running: yes ... md5 a0081f31... table match: v2`. ESP back ON AIR. CONFIRMED.
- Undo: trap in tools/txoff_cap.sh runs `bars start` + `tools/swap_daemon.sh` (v2) on exit/Ctrl-C; also ran after each batch.
- Bring-up used in the runs = the diag1b path (ODJI_L1C2=write, hook m7pick variant ov; the v2 daemon fix35), NOT the plain v2 swap. Per start the same hook/daemon.

## TEST 1 - transmitter off during start-up
How to switch the ESP: software, USB serial console /dev/ttyACM1, `bars stop` / `bars start` (start takes ~1.5 s); verified by `bars status`. Reused tools/run11_espctl.py (class Esp).
Per start (tools/txoff_cap.sh): ESP off (OFF starts) or kept on (ON controls) -> kill daemon -> full bring-up (s2_ap_bringup.py --onradio) -> `bw 4`, `tune 95e`, +0.5 s 3 raw I/Q dumps (A, tx state as in the start; OFF = noise only, rms ~85 vs ~1800 with tx) -> 3 s later `bars start` -> 2 s -> 3 more dumps (B, tx on in both groups) -> daemon start -> lock share over [+3,+8] s and [+15,+25] s after daemon start (GOOD >= 85, SLOW <= 60). Fingerprint (tools/txoff_fp.py, same maths as codehunt3 circ.py): I/Q std ratio g and circularity circ over 3 dumps (good = g 1.00, circ <= 0.05).
Order (seed 1209 shuffle, run in 3 batches of 7 because of a 10-min cap per command; each batch restores v2 at its end): batch1 ON ON OFF OFF ON OFF OFF / batch2 OFF OFF OFF OFF OFF ON OFF / batch3 OFF ON ON OFF OFF OFF ON. (Whole order = the shuffled 14 OFF + 7 ON.)
Raw files: per start: bring-up log, control log, ESP log, I/Q fingerprint, label, 6 raw I/Q dumps (not published).

### Per start (lock% at +3 s / +15 s; fingerprint A = at +0.5 s, B = after tx on)
- b1/s1_ON tx-ON: +3s 98.5(GOOD), +15s 99.2(GOOD) | A: g 1.14-1.18, circ max 0.27 | B: g 1.11-1.22, circ max 0.41
- b1/s2_ON tx-ON: +3s 99.2(GOOD), +15s 99.6(GOOD) | A: g 1.00-1.00, circ max 0.00 | B: g 0.98-1.00, circ max 0.02
- b1/s3_OFF tx-OFF: +3s 17.6(SLOW), +15s 22.8(SLOW) | A: g 0.97-0.99, circ max 0.03 | B: g 1.17-1.25, circ max 0.31
- b1/s4_OFF tx-OFF: +3s 100.0(GOOD), +15s 99.6(GOOD) | A: g 0.96-1.01, circ max 0.04 | B: g 1.00-1.02, circ max 0.02
- b1/s5_ON tx-ON: +3s 98.4(GOOD), +15s 99.2(GOOD) | A: g 1.00-1.02, circ max 0.02 | B: g 1.00-1.00, circ max 0.01
- b1/s6_OFF tx-OFF: +3s 9.9(SLOW), +15s 21.5(SLOW) | A: g 0.98-1.02, circ max 0.03 | B: g 1.18-1.76, circ max 0.51
- b1/s7_OFF tx-OFF: +3s 8.3(SLOW), +15s 11.7(SLOW) | A: g 0.99-1.01, circ max 0.01 | B: g 1.09-1.23, circ max 0.21
- b2/s1_OFF tx-OFF: +3s 89.9(GOOD), +15s 94.3(GOOD) | A: g 0.99-1.02, circ max 0.02 | B: g 1.01-1.49, circ max 0.39
- b2/s2_OFF tx-OFF: +3s 99.3(GOOD), +15s 98.5(GOOD) | A: g 1.00-1.01, circ max 0.01 | B: g 1.00-1.02, circ max 0.02
- b2/s3_OFF tx-OFF: +3s 100.0(GOOD), +15s 98.5(GOOD) | A: g 0.99-1.00, circ max 0.01 | B: g 1.00-1.00, circ max 0.00
- b2/s4_OFF tx-OFF: +3s 99.2(GOOD), +15s 99.2(GOOD) | A: g 0.99-1.01, circ max 0.01 | B: g 0.98-1.00, circ max 0.02
- b2/s5_OFF tx-OFF: +3s 100.0(GOOD), +15s 98.8(GOOD) | A: g 1.00-1.02, circ max 0.02 | B: g 1.00-1.00, circ max 0.00
- b2/s6_ON tx-ON: +3s 12.3(SLOW), +15s 12.6(SLOW) | A: g 1.10-1.77, circ max 0.52 | B: g 1.20-1.23, circ max 0.21
- b2/s7_OFF tx-OFF: +3s 99.3(GOOD), +15s 99.6(GOOD) | A: g 0.98-1.01, circ max 0.03 | B: g 1.00-1.00, circ max 0.00
- b3/s1_OFF tx-OFF: +3s 98.5(GOOD), +15s 100.4(GOOD) | A: g 0.99-1.01, circ max 0.01 | B: g 1.00-1.01, circ max 0.01
- b3/s2_ON tx-ON: +3s 99.3(GOOD), +15s 100.4(GOOD) | A: g 1.09-1.12, circ max 0.38 | B: g 1.08-1.16, circ max 0.40
- b3/s3_ON tx-ON: +3s 11.0(SLOW), +15s 11.3(SLOW) | A: g 1.09-1.19, circ max 0.17 | B: g 1.15-1.69, circ max 0.48
- b3/s4_OFF tx-OFF: +3s 100.0(GOOD), +15s 99.6(GOOD) | A: g 0.99-1.01, circ max 0.02 | B: g 1.00-1.00, circ max 0.01
- b3/s5_OFF tx-OFF: +3s 10.0(SLOW), +15s 9.5(SLOW) | A: g 0.99-1.00, circ max 0.03 | B: g 1.08-1.70, circ max 0.49
- b3/s6_OFF tx-OFF: +3s 5.6(SLOW), +15s 7.5(SLOW) | A: g 0.99-1.01, circ max 0.02 | B: g 1.19-1.37, circ max 0.30
- b3/s7_ON tx-ON: +3s 99.2(GOOD), +15s 98.4(GOOD) | A: g 1.00-1.00, circ max 0.01 | B: g 1.00-1.00, circ max 0.00

### Counts
- OFF (14): slow 5 (b1 s3, s6, s7; b3 s5, s6), good 9. Same label at +3 s and +15 s in all 21 starts (no start changed class).
- ON controls (7): slow 2 (b2 s6, b3 s3), good 5.
- Total slow 7/21 = 33 % (earlier pooled rate ~29 %).
- Check that the transmitter really was off at bring-up: OFF starts have A rms ~85 (noise floor) vs ~1700-1830 with tx on; esp1 files say off.

### Verdict: SUSPECT 1 CLEARED
Verdict rule: any slow start with the transmitter off = cleared. 5 of 14 slow with tx off (rate not lower than controls, 2/7). The radio's start-up calibration being upset by the nearby transmitter is not the cause; the slow state also appears with a quiet band at start-up.
Side findings (MEASURED, small numbers):
- Every slow start, in both groups, shows the mismatch fingerprint in the B dumps (g 1.08-1.77, circ 0.21-0.52 in all 7 slow starts), and every OFF slow start looked normal in A (noise only: A cannot show it, no signal to mirror) - so the I/Q mismatch exists with tx off and is not caused by the transmitter's signal.
- Fingerprint alone does not separate: 3 locked-GOOD starts also show g 1.1-1.5 / circ 0.27-0.41 (b1 s1, b3 s2 both ON, b2 s1 OFF B only), but with correlation rho +0.2..+0.4 whereas slow starts have rho ~0 (b2 s6, b3 s3 A: rho +0.000/+0.014). Worth a look for the next analysis (rho sign/size); not investigated further here.
- Bring-up time ~57-61 s per start including 25 s of lock timing.

## TEST 2 (Test C: memory window before/after the add-on copy) - NOT RUN
Reason (brief: only if the existing path reads memory at boot-loader stage, else report what it takes). The existing path DOES have a boot-loader memory read: LK console `dw ADDR COUNT` (s2_ap_bringup.py via lk_cmd; e.g. line ~699 `dw 0x51000 16` after the copy `mc 0x61128000 0x51000 <size>` at ~698; ODJI_L1C2=read already dumps `dw 0x7302a600 0x400` before patching). But it is hard-wired and does only 16 words at 0x51000 AFTER the copy; reading 0x51000..0x57000 (0x1800 words) and 0x61180000 (256 KB = 0x10000 words) BEFORE `mc`, and the blob back after, needs new lines in the bring-up script's boot-loader path (an env switch like ODJI_L1C2, calls to lk_cmd("dw 0x51000 0x1800", wait~3), md5 of the readback, a longer wait for 256 KB over the console, and a check how many words per command the console accepts). The brief says not to write that, so it was not done. Rough cost: ~15 lines in s2_ap_bringup.py, 1 start to answer for the window "at the moment before the copy".
Caveat to decide first: at LK stage the stock AP software has not run yet, so "empty at LK" would not prove the stock software never uses the window later; the stronger evidence is a read after boot of a start that is slow vs one that is good (CMD_READ_MEM, as codehunt-4 says: 2 starts, one of each label) - but the window then contains our own hook, so only the 0x61180000 scratch (our .bss, zeroed by the hook) and the bytes above the hook image can be compared.
New data point relevant to this suspect: slow starts occur equally with the ESP on or off, so any cause must be inside the goggles' own start-up, which keeps suspect 2 (and the earlier "radio-side state" ideas) open.

##
