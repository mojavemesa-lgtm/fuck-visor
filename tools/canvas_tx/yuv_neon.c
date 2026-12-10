/* yuv_neon.c - ARGB (bytes B,G,R,A) -> planar Y + subsampled U,V with NEON; part of odji_canvas_tx (raw YUV record CTY1, see its header comment).
 * Freestanding, no libc. SPDX-License-Identifier: BSD-2-Clause */
#include <arm_neon.h>
typedef unsigned char u8;
/* src = w*h u32 0xAARRGGBB LE (bytes B,G,R,A); fills Y (w*h), U and V (w/4 x h/cy each). w must be a multiple of 16, h of cy (caller checks).
 * One pass: vld4 16 pixels, Y with 8-bit multiplies (77,150,29 /256), chroma from pairwise-added R,G,B sums of 4 pixels x cy rows. */
void yuv_convert(const u8 *src, long w, long h, int cy, u8 *Y, u8 *U, u8 *V) {
    long cw = w / 4, ch = h / cy; int sh = cy == 1 ? 2 : cy == 2 ? 3 : 4; /* log2(4*cy) = log2 of pixels per chroma sample */
    const uint8x8_t k77 = vdup_n_u8(77), k150 = vdup_n_u8(150), k29 = vdup_n_u8(29);
    const int32x4_t rnd = vdupq_n_s32((1 << (7 + sh)) + (128 << (8 + sh))), nsh = vdupq_n_s32(-(8 + sh)); /* rounding + the +128 offset folded in before the shift */
    uint32_t sums[3][160] __attribute__((aligned(16)));  /* per chroma column: B, G, R sums over 4 pixels x cy rows (w <= 640, checked by the caller) */
    for (long cr = 0; cr < ch; cr++) {
        for (int r = 0; r < cy; r++) {  /* one source row at a time: a single sequential read stream (4 or 2 streams 2.5 KB apart ran 2-3x slower on the A55) */
            long row = cr * cy + r;
            const u8 *sp = src + row * w * 4; u8 *yp = Y + row * w;
            for (long x = 0; x < w; x += 16) {
                uint8x16x4_t v = vld4q_u8(sp + x * 4);
                uint16x8_t lo = vmull_u8(vget_low_u8(v.val[2]), k77), hi = vmull_u8(vget_high_u8(v.val[2]), k77);
                lo = vmlal_u8(lo, vget_low_u8(v.val[1]), k150); hi = vmlal_u8(hi, vget_high_u8(v.val[1]), k150);
                lo = vmlal_u8(lo, vget_low_u8(v.val[0]), k29);  hi = vmlal_u8(hi, vget_high_u8(v.val[0]), k29);
                vst1q_u8(yp + x, vcombine_u8(vrshrn_n_u16(lo, 8), vrshrn_n_u16(hi, 8)));
                uint32x4_t b4 = vpaddlq_u16(vpaddlq_u8(v.val[0])), g4 = vpaddlq_u16(vpaddlq_u8(v.val[1])), r4 = vpaddlq_u16(vpaddlq_u8(v.val[2]));
                long c = x / 4;
                if (r) { b4 = vaddq_u32(b4, vld1q_u32(&sums[0][c])); g4 = vaddq_u32(g4, vld1q_u32(&sums[1][c])); r4 = vaddq_u32(r4, vld1q_u32(&sums[2][c])); }
                vst1q_u32(&sums[0][c], b4); vst1q_u32(&sums[1][c], g4); vst1q_u32(&sums[2][c], r4);
            }
        }
        for (long c = 0; c < cw; c += 4) {  /* 4 chroma samples per step */
            int32x4_t B = vreinterpretq_s32_u32(vld1q_u32(&sums[0][c])), G = vreinterpretq_s32_u32(vld1q_u32(&sums[1][c])), R = vreinterpretq_s32_u32(vld1q_u32(&sums[2][c]));
            int32x4_t u = vmulq_n_s32(R, -43); u = vmlaq_n_s32(u, G, -85); u = vmlaq_n_s32(u, B, 128);
            int32x4_t vv = vmulq_n_s32(R, 128); vv = vmlaq_n_s32(vv, G, -107); vv = vmlaq_n_s32(vv, B, -21);
            u = vshlq_s32(vaddq_s32(u, rnd), nsh); vv = vshlq_s32(vaddq_s32(vv, rnd), nsh);  /* arithmetic shift right */
            uint16x4_t u16u = vqmovun_s32(u), u16v = vqmovun_s32(vv);                          /* saturate to 0..65535 */
            uint8x8_t u8u = vqmovn_u16(vcombine_u16(u16u, u16u)), u8v = vqmovn_u16(vcombine_u16(u16v, u16v)); /* saturate to 0..255 */
            vst1_lane_u32((uint32_t *)(U + cr * cw + c), vreinterpret_u32_u8(u8u), 0);
            vst1_lane_u32((uint32_t *)(V + cr * cw + c), vreinterpret_u32_u8(u8v), 0);
        }
    }
}
