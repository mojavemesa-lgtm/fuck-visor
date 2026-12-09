Copied from the working log on 2026-12-09.

# AnalG3N leads: next steps, easiest first (2026-12-09)
Source reports: analg3n-findings-1209.md, analg3n-vs-opendji-diff-1209.md, analg3n-decoder-1209.md, analg3n-daemon-1209.md, analg3n-radiochip-1209.md.
Mirror: (other repo checkout) (independent project, credits LAP87, does not use our code).

## Relation to what we already tried (checked 12-09)
- Our gate work (notes/radio-gate.md) patched L1C at 0x7103xxxx (Cloud-121 lead, one-call NOP at 0x7103012e): did NOT remove the 507/169 ms gate (measured 12-08 01:06).
- AnalG3N mute-window lock is DIFFERENT: it patches L1C2 code at 0x7302a710/a798/a79c/a860/a890 (LK `mw` at bring-up), guarded by check word `dw 0x7302a860` == faf1fbb2, after an L1C check 0a8009eb (sdr/s2_rf_switch.sh:370-391). Comment: locks idle scan rx_state==2, removes 320/480 ms mute. None of these addresses are in our repo. Same theme as our failed L1C attempt, different core: worth one test.

## Steps (S = Sonnet helper can do it; O = Opus should do/judge it)
1. S, offline, no goggles: check our fw1600 dumps on disk for AnalG3N guard words (0a8009eb, faf1fbb2 at 0x7302a860) and the other 1400-only patch words in their hook; report match/mismatch per address.
2. S, simulator only: port decoder post-filter (A:2886-3047) + FM click despiker (A:213-240) into a branch copy of our decoder, run on recorded captures, score per-row before/after.
3. O, goggles on, read-only: at bring-up read the same guard words live (dw only). Confirms step 1 on the real unit.
4. O, live test, power cycle undoes: if guards match, apply the 5 L1C2 writes at bring-up, re-run gate-scan; pass = no 507/169 ms dead third.
5. S build + O review, simulator: whole-field TBC line-period fit (A:1473-1617, 3300-3430) + DMA-pause line math (A:3565-3600).
6. O: warm DMA / continuous RX port (s2_ap_hook.c ~484-533, 602-657, 1278-1560; daemon flag 8). Needs 512K HOOK_RAM, cmd id 16 clash with our FM_DEMOD, fw1400 patch words. Best stall lead; biggest job.
7. O: RFIC SPI gain table (14 steps, patch 0x73002e34, closed-loop AGC) vs our 0xec gain phase. Unproven.
Not in AnalG3N: moire fix. Their stall recovery is weaker than ours.
