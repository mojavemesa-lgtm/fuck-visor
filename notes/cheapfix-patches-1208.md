# Cheap fixes as patches (2026-12-08)

> **Update 2026-12-09:** the logger is now only a slow-start helper; the stall it also watched is fixed by the settle-gap add-on (`notes/stall-fix-settlegap.md`).

These were done offline only: no adb, no goggles and no swaps. Each patch is made against `sim/s2_sdr_daemon_fix30.c`. Nothing in the existing sources was edited.

    sim/patches/01-startup-ping-sync.patch   (job A: quick daemon-only restart)
    sim/patches/02-deadskip-toggle.patch     (job B: skip try2 with the empty-reply fix, off by default)
    sim/cheapfix_hosttest.sh [base.c]        (applies each patch to a temp copy, builds aarch64 with build30 flags, runs host tests)
    sim/cheapfix_hosttest.c
    apply:  cp sim/s2_sdr_daemon_fix30.c X/ && cd X && patch -p2 < .../01-startup-ping-sync.patch   (02 applies on top, offset ~54 lines)

Host test result, 2026-12-08: ALL PASS. MEASURED: plain fix30, p01, p02 and p01+p02 all build for aarch64 with no warnings, and the old code fails exactly where it is expected to.

## A: does the fix28/fix30 startup drain cure "ping failed" on a daemon-only restart?

Verdict: only partly. This is ARGUED from the code and MEASURED in a host simulation.

fix30 startup (fix30.c ~2460) is `s2_resync("startup")`, which waits until the line has been quiet for 200 ms, followed by ONE ping with a 3 s timeout. Stale bytes that are already queued get drained (host case S1 passes on the old code).

The drain does not cover a request the old daemon pre-sent that is still running in the hook. The hook's capture can take up to 500 ms plus a 72 ms gate wait (hook_m7fast.c ~620-660). So the line can be quiet for more than 200 ms and THEN deliver the stale capture reply ahead of the ping reply. The cmd does not match, and the daemon exits with "ping failed".

MEASURED in the host sim on old fix30: S2 (capture still running), S3 (half payload + running capture + R32) and S4 (late header-less bytes) all fail.

Patch 01 adds `s2_startup_ping`, which:
- resyncs, then pings;
- reads away any well-framed foreign reply (magic ok, len <= 4 MB, GUARD START_SKIP_MAX_B) and counts it;
- on garbage, resyncs and resends the ping (GUARD START_PING_SENDS=3, START_PING_MS=3000 total);
- logs every case with the prefix "cheapfix A:".

analog.status gains this line:

    startup_ping_sends= startup_stale_skipped= startup_stale_bytes= startup_midreply=

MEASURED in the host sim: 4 of 4 cases pass, and a mute device fails cleanly within 4 s.

### Live test A (not run; needs the goggles)

1. Stop the logger:

        pkill -f '[s]tall_logger'

2. Build fix30+01 in a scratch dir (the same way as build30.sh, applied to a patched copy), push it and swap it in once with `tools/swap_daemon.sh`.

3. Do the daemon-only restart, about 5 s instead of a full swap:

        adb shell 'pkill -x s2_sdr_daemon; nohup /data/local/tmp/s2_sdr_daemon --daemon >/data/local/tmp/odji/sdr-daemon.log 2>&1 </dev/null & sleep 5; grep cheapfix /data/local/tmp/odji/sdr-daemon.log; pidof s2_sdr_daemon'

    Repeat it about 5 times, including once with no pause between the kill and the start, which is the worst case for a pre-sent capture still running.

Success looks like this:
- the pid is alive;
- the log says "cheapfix A: startup ping ok";
- the startup_* line appears in analog.status;
- uptime_s restarts and the frame counts rise again within about 5 s.

A run with startup_stale_skipped > 0 is the case that would have died before.

Undo:

        tools/swap_daemon.sh --std fix32      (2026-12-09: was fix28 when written; fix32 is the current standard)
        cd tools && FIXV=fix32 setsid nohup ./stall_logger.sh >/dev/null 2>&1 &

## B: skip try2 never ran

MEASURED from source: fix21.c:584 `u32 ec = len == 0u;`. An empty window is a 16-byte reply (FMD_INFO_BYTES), on both cmd 16 and cmd 18 after the trailer is stripped (hook_m7fast.c ~710, ~853). So the code never saw an empty window and never learned an edge. The host test runs the real fix21 sk_* code: 0 edges learned, bug reproduced.

MEASURED: the sk_* code is absent from fix22 to fix30. It was dropped, not fixed. Also, in fix21 the try2 "set-skip " handler came first and shadowed the fix6 skip_pairs command.

Patch 02 ports it as the DSK block with `len <= 16u`. It is OFF by default. The runtime toggle is:

    echo "set-deadskip 1" >> /data/local/tmp/odji/analog.cmd    (0 = off)

The command is named set-deadskip because `set-skip` stays the fix6 skip_pairs command.

New status fields:
- analog.status: `deadskip= dsk_n= dsk_ms= dsk_early= dsk_edges=a/b dsk_badlen= dsk_cap=`
- timing line: deadskip, dsk_n, dsk_ms, dsk_early, dsk_adj_us, dsk_edges, dsk_badlen, dsk_cap, dsk_clamp (tb grows to 2048)

GUARDs, all counted in status:
- DSK_SLEEP_MAX_US 400 ms (dsk_cap)
- trim adj -20..+60 ms (dsk_clamp)
- run length below 30 ms or above 0.6 of the period is rejected (dsk_badlen)

Deviations from fix21:
- rows that are not ok, or not radio, are ignored;
- the adj range is -20..+60 ms as the fix21 code had it (its comments disagreed).

Design note (MEASURED in the host sim, 40 ms windows): the stored edge is the previous row's end, which is about the capture start of the changed row. So the estimates come out 0-1 window LATE: start +29 ms, end +35 ms. With deadskip on, a request is held to about 35 ms after the real end of the dead run. That wastes up to one window per period but never cuts into live air.

If the live test shows the time is wasted, subtract about one window length from the end estimate. That is an ARGUED improvement and was NOT done.

### Live plan B (not run)

Do it all in ONE daemon start and keep it under 100 s uptime. presend must be 1, because the deferral sits in the presend block. Toggle every 15 s:

    for v in 0 1 0 1 0 1; do adb shell "echo set-deadskip $v >> /data/local/tmp/odji/analog.cmd"; sleep 15; adb shell 'cat /data/local/tmp/odji/analog.status; tail -1 /data/local/tmp/odji/timing.txt'; done

For each segment, compare windows/s, the dead time (the dsk_ms delta) and pic/s (shown frames delta / 15).

Pass:
- dsk_edges a/b > 0 and dsk_n rising in the "1" segments;
- pic/s in "1" >= pic/s in "0";
- dsk_cap and dsk_badlen stay small.

Undo: `set-deadskip 0`. It is off by default anyway.

## Item 4 check (hook honours a2 skip_pairs?)

Yes. MEASURED from source: hook_m7fast.c ~793 `skip_pairs = a2 & 0x00ffffff`, used at ~700 and ~842. The daemon sends it through req_a2 (fix30.c:725).
