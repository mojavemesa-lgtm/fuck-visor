Copied from the working log on 2026-12-09.

# AnalG3N findings/ vs upstream OpenDJI (2026-12-09, read-only)

## Verdict
AnalG3N findings/ has NOTHING new. Method: diff -rq LAP87__OpenDJI/findings yi5__AnalG3N/findings printed no differences (rc=0), all 7 subfolders and every file identical (read: file list + diff, full).
git log -- findings in AnalG3N (mirror (other repo checkout) 7 commits, all by author LAP87 (74b7293, a78191c, cc34d74, 30672d0, a178887, 54165e1, ab2f5b8; 12-07..12-08), the same commits in upstream history. The fork own commits (12-09, author 0x796935: b606433, b231328, c739df3 v9.0 pipeline, 21049ed, d624f1d) touch none of findings/ (git diff --stat ab2f5b8..HEAD -- findings empty). Upstream mirror HEAD f528130 is dated 12-07 but its log includes ab2f5b8, so the mirror already contains the same findings.
So: every item below is COPIED-FROM-UPSTREAM; zero NEW-vs-upstream items. (Whether it is new TO US: column "to us".)

## Items (all copied-from-upstream)
| item | claims / evidence | open problem | to us |
|---|---|---|---|
| sdr/rxdfe-and-iq-streaming.md (skimmed middle, read lines 1-14, 46-95) | USB3 25.5-27.5 MB/s live-measured on G3 (:5,:95); IQ_STREAM_RAW zero-copy 25.52 MB/s sync BULK, async SUBMITURB stalled at 256 KiB/18 MB/s (:14); bw=4 2-antenna ZOH duplicate samples (:91); stock O4 idle scan gates RX ~110 ms cycle, ~51 ms on / ~60 off, measured in one 136.5 ms capture (:92); 35 ms RFIC settle (:92); gain bytes +0x11..+0x18,+0x2f..+0x30 written by 0x2c57e/0x2c5fc = guess, manual gain "Untested" (:14,:61) | dead ~24%, frame rate, gain | ALREADY-KNOWN: 51/110 ms in notes/goggles-as-analyser.md:48, research/web-o4-continuous-rx.md (private working log):42; ZOH in notes/goggles-as-analyser.md:7; gain bytes research/rx-gain-control.md:14 (we already judged it an unmeasured guess); USB speed notes/frame-rate.md:24, notes/TRIED.md (private working log):199 |
| sdr/analog-matrix-g3-ap8.csv (46 lines, head+route list read) | route x antenna matrix: host16/host16raw/host8/raw/ap8 x 9 antenna modes, columns route,antenna,route_status,ant_mode,ant_mask,signal_db,frames,ant_scan,match. signal_db mostly -88..-98 (no VTX on air); only a few rows high (raw auto -31, host16 mimo -39). Frames column rises cumulatively. This is a route-works smoke test, no picture-quality or timing numbers; ap8/host8 rows show only that the route answered. | AP8/HOST8 never run live by us | NOT-RELEVANT to timing/picture; weak hint the routes respond on G3 1400. No unit-level proof of frame rate. Our notes only mention ap8 in research/opendji-forks, (private working log) slaymedia notes |
| sdr/analog-matrix-g3.csv, -n3.csv (header read) | same kind, hsync/cvbs columns | antenna choice | not-relevant (our ant tests are richer: notes/ant23-clean-1208.md (private working log)) |
| sdr/radio-control-and-telemetry.md (read :1-14, :46-67; middle skimmed) | DUML 0x0e04 sdrs_agent addressing, WLM has no manual-frequency setter (negative), ttyS1 telemetry, S2Whole no IQ, GFSK 1403 | stalls? no | already-known/not-relevant; no gain/AGC command found. |
| sdr/analog-fm-cvbs-and-ui.md (read ~top 40 lines) | daemon design, IPC files, LHCP vs RHCP polarisation hypothesis (untested, -20..-30 dB cross-pol) | picture quality | polarisation point: no hit in our notes grep (LHCP|RHCP empty). Untested hypothesis, but our transmitter is an ESP32 test source, so only matters with a real VTX (see TODO.md (private working log) real VTX item) |
| sdr/rejected-external-routes.md | list of dropped routes | none | not-relevant |
| protocol/, firmware/, root-and-security/, mods-and-ui/, FINDINGS_LOG, LEXICON (not read, identical to upstream) | | | not read |

## Contradictions with our notes
None found. The 51/110 ms and TRIED.md:145 (our measured 525 ms vs upstream fw1400 110 ms) already show our cycle is setup-dependent; findings give no new timing.
No newer radio-control command, AGC register, or streaming mode exists in findings/ beyond what research/rx-gain-control.md already reviewed. Moire/2.92 MHz beat: grep of findings for "2.92"/"moire" = no hits (our own notes/goggles-as-analyser-results.md (private working log):31,37 cover it).

## Not covered / next
- AnalG3N own code commit c739df3 "rework low-latency video pipeline" (v9.0) is outside findings/; brief said findings only. Memory says 12-09 check found it does not use our code and gain control not working (research/rx-gain-control.md:16).
- Not read in full: the middle of rxdfe (lines 15-45), radio-control 15-45, surface-scan middle.

Reused/Adapted/New: reused diff/git log; nothing new built.
Files made: (private working folder) - this report - kept
