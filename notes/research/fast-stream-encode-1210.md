# Fast picture path from the Goggles 3 to the PC without eating decoder CPU (research, 2026-12-10)

Context: the owner's own Goggles 3 (fw 01.00.1600). Goal: send the decoded analog picture (640x360 BGRA canvas) to the owner's PC at full rate while leaving the decoder its CPU. Research only: read-only `adb shell` probes, repo reading, web search. Nothing was changed on the goggles, nothing built. Read-only copies of 6 goggles libs/binaries for strings/readelf: <scratch>/g3-venc/libs/ (scratch, not in git).

Note vs brief: the brief says ~58 pictures/s from the decoder. Our own measurement (research/stream-data-1210.md:12) is 34.5-35.2 pictures/s with no sender. Both rates are tabled below.

## 0. The chip (verified, read-only)
- /proc/cpuinfo: 4 cores, `CPU implementer 0x41, part 0xd05` = ARM Cortex-A55, ARMv8.2 (Features: asimd, asimdhp, asimddp, aes, crc32, atomics). Kernel 5.4.123-rt59 aarch64. All 4 cores at 1,200,000 kHz (governor `userspace`, cpuinfo_max 1.2 GHz).
- getprop: ro.product.name=e3t_zv902, ro.board.platform=e3t, board evb2. SoC = DJI "E3T" (ZV902). LAP87/OpenDJI findings/firmware/analog-cpu-re.md:15-30: stock scripts pin CPU3 = dji_glasses, CPU1+2 = dji_media_server, CPU0 = everything else + our daemon.
- Numbers below are for A55 @ 1.2 GHz. (A55 is ~15-18 % faster per clock than A53, ARM figure, en.wikipedia.org/wiki/ARM_Cortex-A55.)

## 1. Hardware encoders on the chip (present: verified; use from our code: NOT yet proven)
Found read-only (adb shell, root; `ls /dev` is denied by SELinux, so /proc/devices, /sys/class/misc, /sys/bus/platform and per-name `ls -l` were used):
- Platform devices: f3c04000.h264_enc (driver codec-h264e, compat codec,h264e-e3t), f3c00000.hevc_enc (codec-h265e), f3c0c000.vc_enc (driver hx280, compat dji,eagle-vcenc), soc:vc_enc_pm_jpeg@f3c0c000 (driver vc8000ej_pm, compat dji,eagle-vcenc-pm-jpeg), f3c0e000.r2t_enc (codec-r2t), codec_noc. Kernel modules in /system/lib/modules: codec_h264e_e3t.ko, codec_h265e_e3t.ko, codec_r2t_e3t.ko, codec_cdma_e3t.ko, codec_pm.ko, vc_encoder_pm_jpeg.ko.
- Device nodes (all crw------- root, u:object_r:device:s0; root can open them): /dev/hx280 (10,68), /dev/hantrodec (10,67), /dev/codec-h264e (10,69), /dev/codec-h265e (10,72), /dev/codec-r2t (10,70), /dev/codec-cdma (10,71), /dev/vc8000ej_pm (10,73), /dev/ion (0666), /dev/dji_vtx. No /dev/venc* file exists (libduml_vcodec.so and e3t_venc_test strings mention /dev/venc0..15; likely logical instance names, unproven). Also in /sys/class/misc: dji_c2d, dji_gdc_v2, dji_mctf_v2, dji_ycc, dji_rgb_stat (picture processing blocks).
- Hantro VC8000E: verisilicon.com/en/IPPortfolio/HantroVC8000E says the IP is configurable HEVC / H.264 / JPEG; one VeriSilicon page lists JPEG "up to 4K@200fps on one core at 520 MHz" (~1.6 Gpixel/s, my arithmetic). Our picture is 0.23 Mpixel, so the block would be near-idle. Whether JPEG is enabled in the DJI E3T build: the module name vc_encoder_pm_jpeg.ko and the OMX component below suggest yes; no run proves it (UNVERIFIED). (NXP said its i.MX8M Plus VC8000E has no JPEG, so presence depends on the SoC vendor: community.nxp.com "i.MX8M Mini support for JPEG encoding".)
- Userspace libs in /system/lib64: libOmxVsiJpegEncoder.so (component string `OMX.dji.image_encoder.jpeg.vsi`, class dji::VsiJpegEncoder, input duss_frame_buffer, output duss_stream_buffer; imports libOmxCore, libOmxDuss, libduml_vcodec, libduml_hal), libOmxVC8000Enc.so (`OMX.dji.video_encoder.avc.vc8000e`, `...hevc.vc8000e`), libduml_vcodec.so, libvenc_util.so, libwl_codec.so, libOmxEagleC2d.so (2D / colour convert), libOmxLcdcWBSource.so (display write-back as OMX source), libOmxThumbNailGen.so, libOmxMdcSenderSink.so, libOmxGdcProcessor.so. /system/etc/omx_config.json lists libOmxVsiJpegEncoder.so and libOmxVC8000Enc.so as loadable components. Test tools: /system/bin/e3t_venc_test (JSON config, NV12 input, H.264/HEVC), vsi_jpeg_testdec (decoder), codec_yuv_generator.
- Has anyone driven the JPEG component: not found. grep of the 104 repos in a local folder of cloned open-source projects for OMX.dji.image_encoder / VsiJpeg / hx280 / vc8000: only decode side (OpenDJI mods/pc-display/pc_omx.c, tinkerglass pcdisplay hwdec.c) and the H.264 encode side below. (A web search for the JPEG component name was not done.)
- Who HAS driven DJI's H.264 encoder from own code: E420Z/DJI-GOGGLE-N3-ADB-ROOT-SHELL-APP (Goggles N3, fw 0900, same E3T family): docs/RELEASE-v1.5.0.md and mods/h264/{encstream.c,enctunnel.c,lcdcfeed.c,encprobe.c}: LCDC write-back reader `zv900_liveview_lcdc_chn` tunnelled with `OMX_SetupTunnel` into a second vc8000e, 60 Mbit/s H.264 on TCP 5573, measured 57.9 Mbit/s, 1920x1080, 0 drops; their note: "manual YUV copies crash the vendor encoder". OpenDJI mods/pc-display/pc_omx.c (621 lines) shows the dlopen("libOmxCore.so") + OMX_Init/GetHandle/SetupTunnel boilerplate (decoder, same API).
- Stock liveview (no code from us): tinkerglass mods/screencast README + bridge/liveview.c, mdc.c: H.264 1920x1080, 20 Mbit/s cap, IDR every 30, channel `zv900_app_liveview_chn`, made by VC8000E in dji_media_server (CPU1+2), "video composited with OSD". Open question (already Route C in research/non-adb-stream-1210.md:50): is our analog canvas inside that picture? Cost to our decoder = no encode CPU; test = view it with a stock liveview viewer.
- Software JPEG already done on a goggles: grom-labs/toolya CHANGELOG:13 "Device-side fb_stream JPEG encoder (aarch64, libjpeg-turbo NEON)", README:51 "up to 60 fps" (their claim, no CPU figure; source dir tools/fb_stream is not in the mirror).
- The system /system/lib64/libjpeg.so (201 KB) is plain IJG 6b with 0 jsimd symbols (checked by symbol count, not by timing), so it has no NEON; a static libjpeg-turbo of our own is the better fit.

## 2. Software options (CPU per 640x360 picture on A55 @1.2 GHz)
VERIFIED (ours: research/stream-data-1210.md, usb-channel-1210.md tail, odji_canvas_tx.c header):
- stb_image_write JPEG q90, serial: 24.08 pic/s = 44.1-44.5 % of one core -> 18.4 ms/picture (build is freestanding: -ffreestanding -fno-builtin, own BYTE-LOOP memcpy/memset, -mcpu=cortex-a53 -O3; tools/canvas_tx/build.sh).
- Old LZ4 RGB565 (CTX1, canvas-file path, 25 pic/s): 22 % of a core -> ~8.9 ms/picture (includes reading the 1.8 MB canvas file; not the same input path as shm).
SOURCED / ESTIMATED:
- libjpeg-turbo NEON, colour 4:2:0: github.com/BondarenkoArtur/s905-hwenc (bondarenkoartur.github.io/s905-hwenc): Cortex-A53 (S905L), 1080p, q85, one core: 49 ms per frame (2.07 Mpx -> 42 Mpx/s) vs its hardware JPEG 4.9 ms. Scaled to 0.2304 Mpx: ~5.5 ms (A53; A55 maybe 4.5-6; board clock not stated). libjpeg-turbo 1.5.1 notes: ARM64 NEON gives 2-2.5x compress on A53/A57 vs scalar, NEON Huffman encoder adds avg 6 % on A53 (github.com/libjpeg-turbo/libjpeg-turbo pull/49, pull/50). Cross-check: stb 18.4 ms / 5.5 ms = 3.3x. A53 decode reference: tjbench decompress 24.39 Mpx/s on SoPine A64 (openbenchmarking.org tjbench; decode only).
  -> ESTIMATE 5-6 ms/picture = 29-35 % of a core at 58/s, 18-21 % at 35/s.
- libjpeg-turbo on the active area only (if the picture is 4:3 pillarboxed 480x360 inside 640x360, research/analg3n-decoder-1209.md:39; dirty rows y0..y1 are also in the shm header): x0.75 -> ~4 ms (ESTIMATE).
- libjpeg-turbo grey-only (JCS_GRAYSCALE, Y plane; no colour convert/downsample/chroma DCT): roughly 50-60 % of the colour cost -> ~3 ms/picture (ESTIMATE, not measured by anyone found).
- fpng / QOI / LZ4: fpng README (github.com/richgel999/fpng): 1-pass 110 Mpx/s, QOI 84 Mpx/s (x86 desktop, 303 images); HN benchmark (news.ycombinator.com/item?id=29330380): QOI 170 Mpx/s, LZ4 206 Mpx/s encode, LZ4 output 1.4-1.8x larger than QOI. All x86 figures; fpng has SSE4.1/PCLMUL paths and no NEON path that I found, so it would need porting. An A55 at 1.2 GHz is very roughly 5-8x slower than a desktop core, so ~25-40 Mpx/s -> LZ4/QOI on 0.23 Mpx BGRA ~6-9 ms, about what our LZ4 RGB565 already costs (8.9 ms verified). LZ4 on the 8-bit Y plane (0.23 MB) or YUV420 (0.35 MB): ESTIMATE 1.5-3 ms plus conversion.
- Lower quality / 4:2:0 in stb: stb_image_write.h v1.16 appears to use 4:4:4 at q>=90 and 4:2:0 below (UNCHECKED in this research); dropping to q80 may save ~30 %, still ~12 ms, not enough.

## 3. Send near-raw, PC does the work
Link: ~21 MB/s raw on the USB serial port (brief). Size x rate (MB = 1e6 B):
| format at 640x360 (230,400 px) | B/picture | MB/s at 35/s | MB/s at 58/s | vs 21 MB/s at 58/s |
| BGRA as now | 921,600 | 32.3 | 53.4 | no (2.5x) |
| RGB888 | 691,200 | 24.2 | 40.1 | no |
| RGB565 | 460,800 | 16.1 | 26.7 | no at 58/s, ok at 35/s |
| YUV420 (Y + 1/4 Cb + 1/4 Cr) | 345,600 | 12.1 | 20.0 | 95 % of link, no headroom |
| Y 8-bit grey | 230,400 | 8.1 | 13.4 | 64 % |
| Y + Cb,Cr 160x90 (1/4 per axis) | 259,200 | 9.1 | 15.0 | 71 % |
| active area 480x360 grey | 172,800 | 6.0 | 10.0 | 48 % |
| active area 480x360 YUV420 | 259,200 | 9.1 | 15.0 | 71 % |
Analog colour is narrow-band (chroma bandwidth far below luma), so chroma at 1/4 per axis should lose little (engineering expectation, not measured here). LZ4 on the Y plane could cut it further for ~2 ms.
CPU of a copy-only sender (ESTIMATE): BGRA->Y/YUV with NEON, 0.23 Mpx at ~1-2 cycles/px = ~0.3-0.6 ms; shm read 0.92 MB ~0.3 ms; the USB write of 15-20 MB/s costs a kernel copy (~1-2 % of a core by memcpy speed) plus controller interrupts; total ~1 ms/picture = ~6 % of a core at 58/s. Evidence the transport is cheap: serial path adbd-equivalent 0.2 % at 0.9 MB/s (usb-channel-1210.md tail). STILL TO MEASURE: kernel cost at 15-20 MB/s on the ACM gadget. PC side (YUV->RGB in numpy/OpenCV) is free for the goggles. Our freestanding build has a byte-loop memcpy (-fno-builtin); a NEON copy/convert needs intrinsics or a real memcpy.
Decoder interaction: it is also affected by DRAM bandwidth/cache, not only CPU; a 0.5-1 ms NEON pass is far cheaper than 18 ms JPEG. Read only dirty rows / the active area and keep the shm seq check.

## 4. Ranking (CPU per picture, effort)
| # | option | CPU/picture on goggles | at 58/s | effort | numbers |
| 1 | stock liveview: VC8000E already encodes it, if our canvas is in the picture | none for us (dji_media_server, CPU1+2) | 0 | hours to test with a stock viewer; then tinkerglass liveview.c/mdc.c tap | needs proof the canvas is in it; 1080p H.264 20 Mbit/s, latency unmeasured |
| 2 | Y or Y+small-chroma raw, NEON convert, serial link | ~0.5-1 ms | 3-6 % | 0.5-1 day (sender + PC viewer) | CPU ESTIMATE; sizes exact |
| 3 | libjpeg-turbo NEON static, grey or 4:2:0, active area | grey ~3 ms, 4:2:0 ~4-5.5 ms | 17-33 % | 0.5-1 day (cross-build, tj API) | A53 1080p 49 ms sourced; rest ESTIMATE |
| 4 | LZ4 on Y / YUV420 | ~1.5-3 ms | 9-17 % | hours (encoder exists in tool) | ESTIMATE; LZ4 RGB565 8.9 ms verified |
| 5 | HW JPEG: OMX.dji.image_encoder.jpeg.vsi via libOmxCore (our buffer -> libOmxEagleC2d for BGRA->NV12 -> VsiJpegEncoder) | plumbing only, ~0.3-1 ms (ESTIMATE); block itself fast | 2-6 % | days; risks: duss/ion buffer handling, E420Z saw vendor encoder crash on hand-copied frames, JPEG block may be unconfigured | nobody found who did it |
| 6 | HW H.264 of OUR picture (second vc8000e, like E420Z encstream.c) | ~0.5 ms plumbing | ~3 % | days | N3 proof is only for the LCDC source |
| - | current stb JPEG q90 | 18.4 ms (measured) | 107 % (cannot keep up) | done | verified |
At 58/s stb cannot keep up at all; at the measured 35/s it costs ~64 % of a core.

## 5. Next steps (not done)
1. Decisive no-code test: enable stock OTG liveview sharing, view with a stock viewer (knpuma/goggle-3-liveview, MIT) while the analog picture is up; is the canvas in it? (option 1)
2. Sender mode for Y or Y+160x90 chroma: NEON, real memcpy, new record magic, PC converts; measure CPU at 35 and 58 pic/s over serial.
3. If compression is still wanted: static libjpeg-turbo cross-built with clang --target=aarch64, tjCompress2 with TJFLAG_NOREALLOC and a reused buffer, JCS_GRAYSCALE first; use the existing 24 pic/s stress test to measure.
4. HW JPEG only as a later probe: start from libOmxVsiJpegEncoder strings (setoutPortsDef, inputBufferSetting, outputBufferSetting) and OpenDJI pc_omx.c.

## Privacy
Nothing left the owner's machines; web searches used only generic part/project names.

Reused/Adapted/New: Reused research/usb-channel-1210.md, stream-data-1210.md, non-adb-stream-1210.md (Route C), OpenDJI analog-cpu-re.md, E420Z N3 docs, tinkerglass screencast README (read only). New: read-only probes of /proc, /sys, libs; sizing table.
Files made: notes/research/fast-stream-encode-1210.md - this report - kept; <scratch>/g3-venc/libs/* - read-only copies of goggles libs for strings/readelf - kept (scratch).
