Copied from the working log on 2026-12-09.

# Where the locked frames/s go after the L1C2 lock (2026-12-09, offline helper)
Context: the owner's own goggles and own ESP32 colour-bar transmitter; receive-only decode. Desk work: no goggles, adb or ESP32 touched. Read existing logs and code only.

## One line
One capture cycle = 54.4 ms (core) + 1.8 ms of rare hiccups = 56.2 ms mean -> 17.8 windows/s -> 17.5 locked/s. The radio captures 16 ms of it (28 %); 35.5 ms is the radio-side M7 demod + USB payload phase, during which the next capture cannot start. That serial phase caps the rate. PC-side decode (2 workers) and lock failures do not.

## What a "frame" is here (premise check)
One window = 245,760 pairs = 16.0 ms at 15.36 MS/s (settlegap-fps-1209.md, hook_m7pick.c:797) = ONE NTSC FIELD (240 drawn rows = field lines 23..262, fm_cvbs_demod_fix32.c:124-126; payload 162,832 B). So "18 locked/s" are fields, not 30 Hz frames. A 30/s target means a 33.4 ms cycle. Counter meaning: frames = every window, locked = window with >= 20 H-syncs (settlegap-fps-1209.md).

## Time budget of one cycle (wr.wintime.csv = L1C2 writes on, 3759 windows, 211.3 s; 3630 of them class 2 = picture)
| part | ms | status / source |
|---|---|---|
| send request + start of read (rx0 - req0) | 0.29 | measured, wr.wintime.csv median |
| radio capture of the window | 16.0 | fixed by 245,760 pairs / 15.36 MS/s (code); the header read waits for it |
| arm / settle / freeze before the header arrives (read call 0 median 17.9 ms, minus 16.0) | 1.9 | measured total (d0, wr.wintime.csv), split from capture is derived |
| header -> payload end (hdr_end_us, median 35.47; mean 35.84) | 35.5 | measured (wr.wintime.csv; w2.wintime.txt gives 35.46 median). Inside it: M7 FM demod ~32 ms = m7_demod_cyc_avg 18.53M / ~579 MHz (soak/head_healthy_023719.txt line 81; clock ARGUED in notes/m7-speed-1208.md:181) = ESTIMATED; USB of 163 KB in ~80 reads is paced by the M7, not by USB speed. |
| end -> next request (req0(i+1) - end(i)) | 0.12 | measured median (mean 0.6) |
| **core cycle, median** | **53.8 -> 54.0** | sum of the above vs measured request-to-request median 54.01 ms (0.4 % apart) |
| core cycle, mean of the 99.3 % windows <= 70 ms | 54.45 | measured |
| hiccups: 25 cycles > 70 ms cost 6.6 s of 211 s extra (req->hdr max 841 ms) | +1.76 per window | measured; cause unknown (stall/ladder events, none in the 15 min soak) |
| **mean cycle** | **56.2** | measured: 211.2 s / 3759 = 17.8 windows/s; soak/rate.log: 16071 frames / 916 s = 17.5/s, 15950 locked |
Sum check: 0.29 + 17.9 + 35.5 + 0.12 + 1.76 + 0.4 (median vs mean core) = 55.97 vs 56.2 measured (0.4 %). Within 10 %.

Seriality (why the radio idles 72 %): rx0(i+1) - hdr(i) = 36.1 ms median, i.e. the next capture starts only after the previous payload is read; req0(i+1) comes 0.12 ms after end(i). Capture, M7 demod and payload read use one DMA ring and one stream, one after another.

## Parts that do NOT cap the rate
- PC-side (goggles AP) decode: dem_us mean 33.7 ms (median 32.7), 2 workers alternate (w0 1883 / w1 1876). Each has ~112 ms between its windows, so it is busy 30 %. Despiker adds +4.1 ms, hidden (despike-live-1209.md). Capacity 2 / 33.7 ms = ~59 windows/s.
- Lock failures: soak 15950 locked of 16071 = 99.25 %; 121 coasted (0.75 %) = ~0.13 fields/s. wr.wintime.csv classes: picture 3630, no-picture 121 (3.2 %), other 8. Costs 0.13-0.6/s. The phase jumps every 3-4 lines (analg3n-tbc-sim-1209.md) damage row geometry inside windows that still lock, so they cost quality, not fps. Short runs: not separately measurable in the data.
- Discrepancy, not chased: w2.wintime.txt says picture 74.9 % / no-picture 25.1 % while despike slices show 2.3 % and wr.csv 3.2 %; w2 probably includes the slow-start seconds (mutelock-defaults says the same). The rate (17.6/s) is the same, so the budget is unaffected.
- Slow start: 1 of 5 bring-ups ran at ~7 locked/s for 5 min (w1_slowstart.fps). Not steady state; not in this budget.
- Before the L1C2 lock (base.wintime.csv): 50 % empty windows, mean cycle 39.1 ms, 11.8 locked/s: the dead third. Gone.

## Ranked levers (gain in locked/s from 17.5; the cycle formula 1000 / (cycle + 1.8 hiccup))
| # | lever | est. gain | tried before? (notes/TRIED.md (private working log)) |
|---|---|---|---|
| 1 | Capture the next window while the M7 demods / streams the previous one (warm DMA / continuous RX = next-steps step 6; or split the ring into two 8 ms halves, radio-side-speed.md). Cycle -> ~max(35.5, 18.2) + 0.4: ~26 /s | +8 (to ~26; 28-30 only together with #2) | NOT tried. TRIED: "overlap USB read with radio-side demod" listed untested (line 311); "8 ms window + no post-frame sleep" (SlayMedia) judged wrong on paper, never live (line 309); fix17 re-arm FAILED but never re-armed the DMA (REV 12-08); fix18 WAIT_ACTIVE re-arm storm FAILED (no effect); fix7 async USB prefetch FAILED but test was weak (dirty USB state). Cloud-121 L1C gate patch did nothing (different problem, gate now gone via L1C2). Risks: 5.4 ms start transient eats a short window; ring is shared; needs hook RAM and cmd-id work (next-steps step 6). |
| 2 | Shorten the M7 payload phase (35.5 ms): read the ring cacheable / batched, DWT micro-benchmark first (radio-side-speed.md O1+O2, claimed 45 -> 20-30 ms, unmeasured guess); atan2 table (O4, -1..-3 ms) | +4 to +7 (hdr->end 25 ms -> 22 /s; 20 ms -> 24.5 /s); atan table alone +0.6..1.8 | PARTLY. LDM8 batched reads (set-m7 2) KEPT, already active (m7=2 in head_healthy_023719.txt), took 47 -> 37 ms. Cache/MPU change and DWT benchmark: untested. Atan LUT: untested. |
| 3 | Remove hiccups: 25 cycles > 70 ms per 211 s (3.1 % of the time) | +0.5 | Partly: settlegap kept (stalls 0 in 15 min); cause of the rare long cycles unknown. |
| 4 | Trim the 1.9 ms arm/settle/header latency | +0.6 | settlegap wait costs ~1 % and cures stalls (kept); not worth touching. |
| 5 | More decode workers / faster PC-side decode, despiker off, better lock | 0 to +0.1 | Not a cap (30 % busy). |
Best single route: #1 alone cannot reach 30 because the M7 phase (35.5 ms) is longer than a 33.4 ms frame slot; #1 + a 5-10 ms cut from #2 does. #2 is the lower-risk first step (benchmark in the hook, no protocol change), #1 is the bigger one.

## Method, files, caveats
- Pipeline columns (wintime.csv) from sim/s2_sdr_daemon_fix32.c:482-510 (req0 = send start, rx0 = read start, hdr = header read done, end = payload read done) and tools/wintime_report.py (whose w2 output shows the same numbers: req->hdr 19.05 ms p50, hdr->done 35.46 p50). Own re-computation of the CSV columns with an inline Python script (not saved).
- Estimated: the M7 share inside the 35.5 ms, and every lever gain.
- Contradiction with the brief: none found; the brief's "frames" are fields (see premise check).

Reused/Adapted/New: Reused wintime.csv + wintime_report.py output and settlegap/m7-speed/radio-side-speed notes; Adapted nothing; New: the cycle split and lever table.
Files made: research/fps-budget-1209.md (private working log) - this report - kept
