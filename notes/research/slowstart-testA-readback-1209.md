# Test A (12-07 recipe, tx on) and add-on readback (2026-12-09)

Context: our own Goggles 3, receive-only analog video add-on, own ESP32 colour-bar transmitter on the whole time (5584 MHz). Nothing flashed, no partition touched, not committed.

## Recipe found (not guessed)
- Stock PR11 add-on = `sdr/s2_ap_hook_g3.bin`, 4255 B, md5 34627704a19a437d4995fff91d70decb. Rebuilt from git 989c90b (12-07 18:09 port commit, parent of 5994172 which added CMD 16) in (scratch data, not published) (`arm-none-eabi-gcc -mcpu=cortex-m7 -mthumb -Os ... -DTARGET_G3_1400`): identical md5 -> the live blob IS the 12-07 build.
- Start-up script = that commit's `s2_ap_bringup.py` (extracted by git archive): no BRINGUP_TRIM (old timings), no L1C2, no --onradio, default hook, no daemon started (the stock add-on has no on-radio demod, so there is no lock%).
- Versions: goggles v2 before (marker v2, daemon md5 a0081f31...) and after (confirmed `swap_daemon.sh status`: v2). Trap in tools/testA_cap.sh restores ESP on + v2 after every batch.
- DEVIATION (test-only, flag off by default): the add-on used was the same source plus `-DODJI_TEST_READBACK` (g3_989_rb.bin, 4299 B; only the read guard in s2_addr_guard.h gets 2 more ranges: tools/testA_readback_guard.diff). Needed because the stock guard refuses reads of 0x51000 and 0x61180000. Behaviour otherwise equal; the 14 starts all used this build.

## Scoring (no daemon, so no lock%)
After bring-up: `bw 4`, `tune 95e`, 3 raw I/Q dumps at +3 s and 3 at +15 s (tools/testA_cap.sh, tools/txoff_fp.py, tools/iqscore.py; analysis tools/testA_an.py). Fingerprint class: SLOWFP = g>1.07 and |rho|<0.15; ODD = g>1.07 and rho>=0.15; OKFP otherwise. Validated on test 1 (dumps with tx on): 7/7 slow starts = SLOWFP, 11/13 good = OKFP, 2 good = ODD, 1 good = SLOWFP (false positive).
Caveat: in this path only 1 of 3 dumps per phase is a proper signal (the other two have rms ~5 or ~176: dump taken while the stream is not running), so each score rests on one dump; the line score iqscore (0.47-0.61) does not separate and is log-only.
Raw data (not published): (5 starts), b2 (9 starts), trial (1 extra start, not counted); per start .bu/.ctl/.fp/.label/.rb txt, .p3/.p15 iq, .win.bin, .scr0-3.bin.

## Per start (+3 s | +15 s | readback)
- b1/s1: +3s g=1.00 rho=+0.00 n=1 OKFP | +15s g=1.00 rho=-0.01 n=1 OKFP | img=EQ tail_md5=61da8e18 tail_nz=19068 scr_md5=0020fd8c scr_nz=12
- b1/s2: +3s g=1.64 rho=-0.01 n=1 SLOWFP | +15s g=1.10 rho=+0.15 n=1 SLOWFP | img=EQ tail_md5=61da8e18 tail_nz=19068 scr_md5=b1a63703 scr_nz=12
- b1/s3: +3s g=1.16 rho=+0.31 n=1 ODD | +15s g=1.15 rho=+0.33 n=1 ODD | img=EQ tail_md5=61da8e18 tail_nz=19068 scr_md5=0020fd8c scr_nz=12
- b1/s4: +3s g=1.00 rho=+0.00 n=1 OKFP | +15s g=1.00 rho=+0.00 n=1 OKFP | img=EQ tail_md5=61da8e18 tail_nz=19068 scr_md5=b1a63703 scr_nz=12
- b1/s5: +3s g=1.13 rho=+0.33 n=1 ODD | +15s g=1.10 rho=+0.39 n=1 ODD | img=EQ tail_md5=61da8e18 tail_nz=19068 scr_md5=0020fd8c scr_nz=12
- b2/s1: +3s g=1.00 rho=-0.00 n=1 OKFP | +15s g=1.00 rho=-0.00 n=1 OKFP | img=EQ tail_md5=61da8e18 tail_nz=19068 scr_md5=0020fd8c scr_nz=12
- b2/s2: +3s g=1.00 rho=-0.00 n=1 OKFP | +15s g=1.00 rho=-0.01 n=1 OKFP | img=EQ tail_md5=61da8e18 tail_nz=19068 scr_md5=0020fd8c scr_nz=12
- b2/s3: +3s g=1.10 rho=+0.26 n=1 ODD | +15s g=1.09 rho=+0.24 n=1 ODD | img=EQ tail_md5=61da8e18 tail_nz=19068 scr_md5=0020fd8c scr_nz=12
- b2/s4: +3s g=1.16 rho=+0.02 n=1 SLOWFP | +15s g=1.48 rho=-0.01 n=1 SLOWFP | img=EQ tail_md5=61da8e18 tail_nz=19068 scr_md5=0020fd8c scr_nz=12
- b2/s5: +3s g=1.01 rho=+0.00 n=1 OKFP | +15s g=1.00 rho=+0.01 n=1 OKFP | img=EQ tail_md5=61da8e18 tail_nz=19068 scr_md5=0020fd8c scr_nz=12
- b2/s6: +3s g=1.17 rho=+0.37 n=1 ODD | +15s g=1.10 rho=+0.30 n=1 ODD | img=EQ tail_md5=61da8e18 tail_nz=19068 scr_md5=0020fd8c scr_nz=12
- b2/s7: +3s g=1.10 rho=+0.19 n=1 ODD | +15s g=1.09 rho=+0.19 n=1 ODD | img=EQ tail_md5=61da8e18 tail_nz=19068 scr_md5=0020fd8c scr_nz=12
- b2/s8: +3s g=0.98 rho=-0.00 n=1 OKFP | +15s g=1.00 rho=+0.00 n=1 OKFP | img=EQ tail_md5=61da8e18 tail_nz=19068 scr_md5=0020fd8c scr_nz=12
- b2/s9: +3s g=1.00 rho=-0.00 n=1 OKFP | +15s g=1.00 rho=+0.00 n=1 OKFP | img=EQ tail_md5=61da8e18 tail_nz=19068 scr_md5=0020fd8c scr_nz=12

## Counts and verdict
- 14 starts: SLOWFP 2 (b1 s2, b2 s4; same class at +3 s and +15 s), ODD 5, OKFP 7.
- Rule from the coordinator: 0 slow = newer add-on to blame; any slow = cleared. 2 of 14 start-ups show the slow-start fingerprint with the original 4.3 KB add-on, 12-07 timings, no L1C2 -> OUR NEWER ADD-ON AND START-UP CHANGES ARE CLEARED as the cause. The slow state sits in the stock start-up or the hardware. (Strength: the label is the fingerprint, not lock%, 1 dump per phase; test-1 validation says the fingerprint matches the lock label 7/7 and misses 1 of 14 good, so false positives are possible but two of two slow-looking starts both stayed slow-looking at +15 s, with g 1.64/1.10 and 1.16/1.48.)
- The "good starts with fingerprint and +0.2..+0.4 correlation" (ODD) appear here too: 5 of 14 (b1 s3, s5; b2 s3, s6, s7), g 1.09-1.17, rho +0.19..+0.39, stable between +3 s and +15 s. In test 1 they locked fine (GOOD) in 2 of 21 starts. So ODD is a third, third-state of the receive path that is not tied to our add-on either; whether it is harmless is only known from test 1 (locked 99-100 %); not tested with lock here.

## READBACK answer: nothing overwrote our add-on or its scratch RAM in any start
- Add-on code window 0x51000..0x57000 (24 KB), read at ~+20 s: the first 4299 B equal the built image byte for byte in all 14 starts, slow-looking ones included.
- Bytes above the image (0x520cb..0x56fff): 19068 non-zero bytes of 20277, identical (md5 61da8e18) in all 14 starts, good, ODD and slow. So that part of the window is NOT empty at boot (the "assumed free" claim is false for the tail), but it is constant and not changed by anything during a start-up. It matters only for bigger add-ons: our 20 KB variants overwrite 0x520cb..0x56xxx, i.e. that stock/residual content; it is not touched by the 4.3 KB build. Who owns those bytes (leftover from the boot loader, or stock AP code in ITCM) is not known; at the boot-loader stage a `dw` read before the copy would tell (needs script lines, not done).
- Scratch RAM 0x61180000.. (256 KB read): only 12 non-zero bytes in all starts (add-on's own magic "ODJI" at 0x61180000, a few flags near +0x0a..0x0e, one pointer-like word at 0x61181000 which is 0x2002d180 or 0x2002d140 in different starts); the rest all zeros. No foreign writes. The 0x61181000 word takes either value in both good and slow-looking starts (0x...40 in s2 slow and s4 good, 0x...80 in s1 good), so it is not a separator. Caveat: the 4.3 KB build uses only the first ~4 KB of scratch (.bss end 0x61191004 = 68 KB); a 172 KB-scratch add-on (cs) was not readback-tested: the readback flag is only built for the stock add-on.
- Conclusion for suspect 2: memory overwrite of the add-on or scratch is NOT seen; combined with the clean slow starts under the 12-07 build, suspect 2 is cleared as origin. What remains: stock start-up (sdrs_agent RFIC/RXDFE init) or hardware.

##
