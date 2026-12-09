Copied from the working log on 2026-12-09.

# Dead third (507 ms cycle, ~169 ms no samples): regulatory and vendor paperwork, 2026-12-08

## Verdict
NOT FOUND: no filing or vendor paper names a 1/3 quiet slot, says what it is, or gives a setting to shorten it.
But the filings give two hard facts that narrow it:
1. The Goggles 3 TRANSMIT (uplink) slot is tiny, so the dead third is NOT an uplink/TX slot.
   FCC SAR report for Goggles 3 (FCC ID SS3-TKGS323, report CN24F0Q2 006, TUV Rheinland Shenzhen, p.37/40, READ IN FULL as text):
   "*Normal duty cycle is 10% for 2.4GHz and 5.8GHz SDR." Table for 2.4G, 5.2G and 5.8G SDR each: "Ton (ms) 0.5021*2 | T(Total) ms 10.13 | Duty cycle 10%".
   So the goggles send two 0.502 ms bursts per 10.13 ms frame (10%).
   URL: https://fccid.io/SS3-TKGS323/RF-Exposure-Info/FCC-SAR-Test-Report-7183423 (PDF: https://fccid.io/m/5f5b429979feb413227b5a5abcac1fb80d954669424d20b78bfb8f02deb33760.pdf)
2. Hypothesis from the numbers (mine, untested): 507 ms / 10.13 ms = 50.05 frames. The 507 ms cycle is probably a 50-frame superframe of the 10.13 ms TDD frame, and 169 ms = 16.7 frames = one third of it. So the "third" is a schedule inside a superframe, not a power-save timer. A Walksnail/Artosyn link shows the same pattern (see below): frame 7.163 ms, 64-frame counter period 458 ms. Check on our samples: is the 507 ms period an exact multiple of 10.13 ms (50 x 10.13 = 506.5 ms)? Is the cycle phase-locked to a clock when no drone is present? Not tested here.

## What the quiet third could be (from this evidence only)
- TX/uplink slot: ruled out by size (0.5 ms x2 per 10.13 ms; N3 states 16% in use). A 169 ms TX slot is 17x the whole frame.
- Calibration, antenna/channel scan, power-save: no filing mentions them. FCC tests run in a fixed-frequency test mode (N3 SAR: "SAR evaluation is conducted under fixed frequency mode, the duty cycle is 100% ... when actual used, the duty cycle is only 16%"), which hides any scan/hop schedule. So filings cannot say.
- Still open: a link-search/scan phase while unpaired (patent US8908573B1 says an unlinked side may "establish the connection via a channel scan", see dead-third-patents.md). Nothing in paperwork confirms or denies it.

## Sources (read-in-full = whole text pulled and grepped; snippet = search summary only)
| Source | How read | Timing numbers |
|---|---|---|
| Goggles 3 SAR report SS3-TKGS323 (URL above), 112 KB text | read-in-full (pdftotext, 40 pp) | SDR 2.4/5.2/5.8G: Ton 0.5021 ms x2 / 10.13 ms = 10%. Test mode frames are 10% duty; Goggles 3 SAR Ant table lists SDR-5.8G 10M/20M, SDR-5.1G 40M |
| Goggles N3 SAR report SS3-TKGSM24 (4791399837-1-SAR-1, UL Guangzhou) https://fccid.io/SS3-TKGSM24/RF-Exposure-Info/4791399837-1-SAR-1-FCC-SAR-Report-R1-7755390 | read-in-full (text, grepped duty parts) | SRD 2.4G / 5G test mode 100/100 ms = 100%; GFSK 0.39/0.62 ms = 62.9%; "when actual used, the duty cycle is only 16%" |
| Goggles 3 main test report "5G WLAN & 5.8G SRD" CN24F0Q2 004 https://fccid.io/SS3-TKGS323/Test-Report/Test-Report-5G-WLAN-5-8G-SRD-7183272 | read-in-full, grepped | no duty/frame data; says SDR "cannot change radio specification via software/firmware by end-users" |
| Goggles 3 5.2G SRD report CN24F0Q2 005 (7183268) and 2.4G SRD appendix B (7183125) | read-in-full, grepped | no duty/timing |
| Goggles 3 5.8G WLAN / 5.2G WLAN appendices (7183284, 7183276) | first pages | Wi-Fi only; irrelevant. Note: the exhibit titled "Appendix 5.8G SRD" (7183279) on fccid.io serves the same PDF as the 5.2G WLAN appendix (hash 14b167...), so the 5.8G SRD appendix is not obtainable there |
| Goggles 3 Operational Description, Block Diagram, Parts List, Schematics (7183271, 7183260) | NOT read: fccid.io shows no PDF link (marked confidential/short-term confidential or not rendered) | - |
| Goggles SE SAR SS3-RCDS1322 (6299216) | read, "Duty Cycle: refer to RF report" only | none |
| FPV Goggles / Air Unit SS3-P1AS1901, FCC 15.407 https://fcc.report/FCC-ID/SS3-P1AS1901/4371883.pdf | SNIPPET only (via web search; direct fetch redirected) | 10M mode Ton 8.27 ms / 10 ms = 82.7%; 20M 8.33 ms / 10 ms = 83.3% (downlink air unit; a 10 ms frame, older DJI FPV system) |
| FPV Goggles V2 SAR (FGDB28) | SNIPPET | 2.4G SDR duty 1:7.14 (14%); 10/20 MHz modes 1:1 |
| O4 Air Unit (SS3-DF3L290424) and O4 Air Unit Pro (SS3-DF3P290424) RF exposure: https://fcc.report/FCC-ID/SS3-DF3P290424/7880300.pdf | SNIPPET | no duty numbers shown |
| Walksnail Avatar (Artosyn AR8030 family) waveshark issue #227 https://github.com/v0l/waveshark/issues/227 | read-in-full (short issue) | "The goggles send a 938 us burst every 7.163 ms frame" (13%), sent "whether or not a VTX is answering"; downlink header has a 6-bit frame counter, period 64 frames = 458 ms |
| Artosyn AR8030/AR8001 product pages / datasheets | none public (search: only marketing: 150 MHz-7 GHz, 160 Mbps; Caddx wiki: 5/10/20 MHz down, 5 MHz up). Datasheet "AR8030" hits are an Atheros Ethernet chip, wrong part | no timing |

## Does anything shorten it?
NOT FOUND. No documented setting. FCC wording is that the SDR is fixed-spec and not changeable by the end user. The Cloud-121 patch lead in radio-gate.md stays the only control lead. Useful direction from this report: if the cycle is a 50-frame superframe of 10.13 ms, look in the L1C/AP firmware for a frame-counter modulo 50 (or a 3-phase state machine over 16-17 frames) rather than for a timer in ms.

## Checked and not done
- Done: fccid.io listings and exhibits for SS3-TKGS323, SS3-TKGSM24, SS3-RCDS1322; web search for P1AS1901, O4 Air Unit, Artosyn AR8030/AR8001, Walksnail timing (3 searches, all English).
- Not done: CE/RED, Japan MIC/TELEC (giteki), Chinese SRRC (no public reports found by search; none opened); Goggles Integra, Goggles 2, O3/O4 air unit SAR PDFs (only snippets); Baidu/Bing-CN Artosyn (reuse earlier Baidu null in rx-dead-slot-poke.md (private working log)); the 5.8G SRD appendix and Operational Description of Goggles 3 are not retrievable.
- Routes that failed: curl to fccid.io, fcc.report, apps.fcc.gov (403 Cloudflare); fcc.report PDF URLs redirect to fccid.io html; device.report (cookie wall). Working route: `webread --html` on the fccid.io exhibit page, take `data-pdf-url="/m/<hash>.pdf"`, then `webread --pages N https://fccid.io/m/<hash>.pdf`.
- Queries run: "fccid.io DJI Goggles 3 FCC ID ... test report"; "SZ DJI goggles FCC 5.8GHz test report duty cycle OcuSync TDD frame fcc.report"; "fcc.report SS3-TKGS323 ... 5.8G SRD"; "DJI Goggles 3 TKGS323 5.8G SRD report Duty Cycle Ton"; "DJI Goggles 3 FCC operational description SRD TDD"; "Artosyn AR8030 AR8001 datasheet TDD frame structure"; "DJI O4 Air Unit FCC SAR report SDR duty cycle"; "Walksnail Avatar VRX goggles frame period TDD slot timing Artosyn".

## Open source worth borrowing
v0l/waveshark (dsp::artosyn, Walksnail Avatar front end: frame detect, preamble, header counter, uplink burst count; commits e2cd400, f7ae54a): a worked example of Artosyn frame/preamble handling that could help us lock to the 10.13 ms frame in our own samples. Not opened beyond the issue.

Reused/Adapted/New: reused dead-third-patents/papers/antenna-hop and rx-dead-slot-poke notes (not repeated); new: FCC SAR/test-report reading, waveshark issue, the 50 x 10.13 ms = 507 ms observation.
Files made:
- research/dead-third-filings.md (private working log) - this report - kept
- (private working folder) - downloaded text of FCC exhibits (sar.txt, sar_n3.txt, main58.txt, srd52.txt, srd24app.txt, ws227.txt) - kept
