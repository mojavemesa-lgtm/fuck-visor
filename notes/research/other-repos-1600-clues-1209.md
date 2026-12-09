Copied from the working log on 2026-12-09.

# Other repos on fw 01.00.1600: receiver idea A (no idle-scan gap) and B (continuous capture), 2026-12-09
Scope: text only (md/txt, git log subjects) in (private working folder) excluding yi5__AnalG3N and morrob955__OpenGoggles. Narrowed per lead: step 1 = who states 1600; step 2 = yes/no on A per project.
Step 1 search: grep -rIlE "01\.00\.1600|V01\.00\.16|fw ?1600|firmware 1600|v1600" *.md *.txt. Folders stating 1600:
AndriiShramko__shramko-analog-fpv-link (8 files), AndriiShramko__shramko-goggles-link (29), grom-labs__toolya, juliensnz__goggles3-analog, LeZed97__OpenG3, MacieGx__OpenDJI-analog-chooser (4), nomfpv__g3-technical-reference (9), suhocki__dji-goggles3-pc-display, tinkerglass-org__eyepiece-pc, tinkerglass-org__tinkerglass (6).
(Scan was cut short by the scope change; folders after "tinkerglass" alphabetically were covered by the earlier broad count, nothing extra seen. Not covered: OpenDJI-forks*, releases*, pt-finds.)

## Idea A, per project (continuous receive / no idle-scan gap on 1600)
- MacieGx__OpenDJI-analog-chooser (HEAD 3cf2303): NO fix for the gap. It MEASURES the gap but works around it. findings/sdr/rxdfe-and-iq-streaming.md:92: "In stock idle O4 search (sdr state=6), CP/L1C gates the 5.8 GHz receiver on a ~110 ms cycle (~51 ms active 5.8 GHz / ~60 ms off), observed in a 136.5 ms CMD_IQ_STREAM_I8 capture and handled cleanly by active-window ..." (fw stated in that doc: 1400 for G3 and 0900 for N3; sdr/README.md says G3 1400). Level: measured, but on 1400, and handled by capturing inside the active window, not removed. Related: "35 ms RFIC settle delay" after tune (measured, same doc). Also a CMD_RESTORE_DIGITAL command restores stock scan slots. The 1600 recon (findings/root-and-security/g3-1600-recon.md, commit 11b592f "Findings: Goggles 3 fw 01.00.1600 recon (root, DUSS shell, SDR parity, analog decode)") claims SDR parity and analog decode on 1600; I did not find a line that removes the gap on 1600. Found, verdict unknown for "gap removed on 1600".
- AndriiShramko__shramko-analog-fpv-link (HEAD 12cfdb6): NO. Targets 1600 (docs/FEASIBILITY.md:127 "fw 01.00.1600, build 32055"). Snapshot decoder works (demod/cvbs_snap/README.md:4 "works on the real goggles ... snapshot decoder ... 4-7 updates per second", measured). Streaming is only a design plan (below).
- All other 1600 folders (shramko-goggles-link, toolya, goggles3-analog, OpenG3, nomfpv g3-technical-reference, suhocki, eyepiece-pc, tinkerglass): NO. They are display/USB/root/UI projects; keyword search (mute, idle scan, gap, dead time, continuous rx) found no receiver-side text. Files read: README.md, docs/*.md of each (grep hits only).
- Phone-side visor claim: Visor Analog (closed, paid) runs analog on G3 fw 1600, ~20 ms (Oscar Liang), cited in Andrii docs/latency/PRIOR-ART.md:200 and docs/sources/2026-12-06-community-research-internal-vs-external.md. No detail on gap handling. Claimed, not inspectable.

## Idea B (capture without pauses while decoding)
- AndriiShramko__shramko-analog-fpv-link docs/latency/notes-claude.md:31 "## 2. Design proposal: continuous stream (v2)", step 1 "move the dump DMA destination out of the window the stock producer overwrites ... a consumer on the M7 reads continuously"; step 4 "double-buffered 4-8 KB bulk requests". fw 1600 project. Level: just a plan (estimates, "research item, not a promise"). Today it is snapshot, 101-137 ms loop (measured).
- MacieGx CMD_IQ_STREAM_RAW: findings log line 14: "CMD_IQ_STREAM_RAW (25.52 MB/s) ... decoded live 5805 MHz NTSC video directly on G3 (hsync=70..154 vsync=1..2)", 8 MiB in 313.5 ms (measured, live). A one-shot burst capture, not shown as never-paused; firmware 1400 per sdr docs. Related: rxdfe doc line 44 writes sf_count 0xffff = "continuous" mode (a register, plan/measured unclear). Found, verdict unknown for 1600 continuous.

## Support / radio-side changes shipped for 1600
- MacieGx: recon + host tools fixed "for live use on G3 fw 01.00.1600" (commit ead3a01); radio-side hook builds are for N3 0900 and G3 1400 (-DTARGET_G3_1400); no separate 1600 radio build found. Menu mod RE spec for 1600 (3cf2303) is UI only.
- Andrii analog-fpv-link: radio hook on the 1600 goggles (reproduction verified on the owner-side unit, commit c50c0ae: hook installs, retunes to 5.8 GHz, live RF spectrum; decoded video pending an active VTX at that commit; later README says cvbs_snap works).
- tinkerglass: 1600 is a boot/init (no rc file) concern, no radio change.

## Verdict
A: none found that removes the idle gap on 1600. Closest: MacieGx measured the ~51 on / ~60 off ms cycle (fw 1400) and works inside it.
B: only a plan (Andrii v2, 1600) and a one-shot burst measurement (MacieGx, 1400).
Reused/Adapted/New: New (read-only grep). 
Files made: (private working folder) - this report - kept; (private working folder) - scan scripts and counts - kept (slow: the repos are large, a full grep takes 10+ min).

## Addendum (scan finished): Zeyphers__Rosiv-analog-rx (HEAD d7208c5), states 1600
PLAN.md (private working log):3 "Analog entry ... on DJI Goggles 3 (fw v01.00.1600)". Idea A: NO fix, plan only. PLAN.md (private working log):74 "The PHY runs a continuous RX capture via a LOCAL_CMD interface: [LOCAL_CMD][capture][RX]local cmd: 0x8018" (console-log observation on 1600, a lead to raw samples, not a working result). PLAN.md (private working log):78 idle state "cps: link0 search ... hopping REAL_V1_FREQ 8-11" (describes the idle scan, does not remove it). Idea B: not shown. Files read: README.md, PLAN.md (private working log) (grep hits). Full 1600 folder list is now complete except OpenDJI-forks*, releases*, pt-finds (not scanned).
