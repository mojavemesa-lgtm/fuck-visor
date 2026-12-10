# Research notes (read these as leads, not facts)
Written by Claude before and during the hardware run. Many claims are marked "from memory", "snippet" or "NOT PROVEN" in
the text; they were not all re-verified. Dates are 2026-12. Some mention search tools of the original workspace; ignore those.
Some notes also point to files of the original workspace that are not in this repo (a few clones, scratch files, and one
web-research note that quoted product reviews and forum threads); read those mentions as history.

Index (one line each; newest topic last):
- `esp32-over-air.md`, `esp32-video-nonenglish.md`, `other-esp32-5g8.md`, `s3-harmonic-levels.md`, `wifi-card-tx.md`, `test-transmitter-leads.md`: can an ESP32 (or a Wi-Fi card) radiate analog video near 5.8 GHz; harmonic level estimates. The ESP32-S3 2nd-harmonic route used here came from these.
- `dji-radio-tx.md`: can the Goggles 3 / O4 radio itself transmit arbitrary I/Q (unanswered; leads only).
- `fast-analog-decode-dji.md`, `fast-analog-decode-sdr.md`, `analog-speed-other-projects.md`: who decodes analog video fast on DJI or SDR hardware and what to borrow.
- `opendji-forks-scan.md`, `opendji-forks-speed.md`: OpenDJI forks, branches and PRs; the on-radio FM demod command idea (SlayMedia fork, MIT) came from here.
- `spectrum-vs-video-fps.md`: why the spectrum view reads about twice the fps of the video view (code reading only).
- `radio-rx-gating.md`: first look at the receiver's active/idle cycle from OpenDJI notes. Its 51/60 ms figure is WRONG for our unit; measured 507 ms, see `../radio-gate.md`.
- `radio-turnaround.md`: why the radio takes about 70-90 ms to hand over one 16 ms window and where time could be saved (hook source reading).
- `radio-side-speed.md`: ways to get more air time per second out of the radio's own core; free-RAM survey.
- `upstream-raw-stream.md`: OpenDJI's raw I/Q stream mode: verdict do not adopt as a speed-up (not gapless, gate untouched).
- `web-closed-radio-sdr-tricks.md`: tricks other projects use on closed radios; what maps to ours.
- `rx-gain-control.md`: can the receiver gain be set by hand; what the SlayMedia fork's "gain lock" writes (no effect here, see `../radio-gate.md`).
- `gap-tolerant-decode.md`: how other decoders coast through receive gaps (reading only, untried).
- `dead-third-papers.md`, `dead-third-patents.md`: searched papers, talks and patents for the 507 ms cycle: not found.

Added 2026-12-09 (copied from the working log; leads and analyses of AnalG3N, an open-source analog receiver, MIT licence):
- `analg3n-findings-1209.md`, `analg3n-vs-opendji-diff-1209.md`, `analg3n-next-steps-1209.md` - what AnalG3N does that upstream OpenDJI and this repo lacked.
- `analg3n-radiochip-1209.md`, `analg3n-daemon-1209.md`, `analg3n-decoder-1209.md` - its radio-chip steps, daemon and decoder, read side by side with ours.
- `analg3n-postfilter-sim-1209.md`, `analg3n-tbc-sim-1209.md` - our recorded-capture simulations of its filters.
- `web-1600-clues-1209.md`, `other-repos-1600-clues-1209.md` - ideas from other repos for firmware 1600.
- `dead-third-filings.md` - public radio-certification paperwork: the goggles do not transmit in the dead third.
- `usb-channel-1210.md` - what USB links the goggles offer beside adb (serial ACM, RNDIS, bulk endpoints), measured throughput and cost.
- `fast-stream-link-1210.md` - the options for a fast goggles-to-PC picture path over USB (ACM, adb, RNDIS) and their limits.
- `fast-stream-encode-1210.md` - how to encode the picture on the goggles cheaply (SoC, hardware encoders, NEON JPEG, raw sizes).
- `raw-stream-1210.md` - raw YUV picture records over the serial link: measurements, quality, CPU cost.
- `analg3n-whole-live-1210.md` - running the whole AnalG3N stack on the goggles: A/B against our decoder, colour fix, flywheel, standard v2.6.
