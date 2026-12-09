/*
 * hook_pairpick.c = hook_ant4.c + pair-mode (0x03) hold decimation + per-slice chain pick (2026-12-08).
 * Only run_fm_demod_cmd changed (logic in s2_pairpick.h, host-tested by hosttest.c); every other command is
 * byte-for-byte as hook_ant4. WHAT/WHY/design: notes/pairpick-1208.md. Needs daemon fix29 (reply info words).
 * Build: arm-none-eabi-gcc -mcpu=cortex-m7 -mthumb -Os -ffreestanding -fno-builtin -nostdlib -Wall -Wextra
 *        -DTARGET_G3_1400 -T s2_ap_hook.ld hook_pairpick.c -o hook_pairpick.elf; arm-none-eabi-objcopy -O binary ...
 *
 * s2_ap_hook_v2.c — Volatile Sparrow2 AP Cortex-M7 SDR hook (v2 draft)
 *
 * Clean-room MIT improvements over OpenDJI sdr/s2_ap_hook.c (100% wire-compatible):
 *   1. Exact post-freeze DMA write pointer in run_iq_capture() (eliminates mid-frame seam).
 *   2. Optional O4 idle-scan active-window sync gate (a3 bit31 = 0x80000000): probes 1 ms
 *      in SHARERAM (<1.5 ms) and waits out the ~60 ms RFIC mute window before arming the
 *      coherent 16 ms capture so the 77 ms USB transfer overlaps the next 60 ms OFF gap.
 *   3. Safety guard in run_iq_stream_raw(): restricts bw_code to {0, 4, 5} (prevents G3
 *      L1C assert/reset from bw=3).
 */

#include <stdint.h>
#include <stddef.h>
#include "s2_addr_guard.h"
#include "s2_fm_disc.h"
#include "s2_fm_disc_fast2.h"
#include "bench_data.h"
#include "s2_pairpick.h"
#ifdef M7_OV
#include "s2_ovlap.h"
#endif

typedef int      (*omc_init_fn)(void);
typedef void     (*ap_log_fn)(int level, const char *fmt, ...);
typedef int      (*kal_task_create_fn)(void **handle, const void *attr);
typedef void     (*vtask_delay_fn)(uint32_t ticks);
typedef uint32_t (*xtask_tick_fn)(void);
typedef void    *(*dev_find_name_fn)(const char *name);
typedef void    *(*dev_open_id_fn)(uint32_t dev_id, uint16_t flags);
typedef int      (*dev_read_fn)(void *dev, uint32_t off, void *buf, uint32_t len);
typedef int      (*dev_write_fn)(void *dev, uint32_t off, const void *buf, uint32_t len);

#ifdef TARGET_G3_1400
/* ---- Verified G3 (e3t_zv902, fw 01.00.1400) AP Thumb-2 symbols (bit0 = 1) ---- */
#define STOCK_OMC_INIT   ((omc_init_fn)0x0000a625u)
#define AP_LOG           ((ap_log_fn)0x00006409u)
#define KAL_TASK_CREATE  ((kal_task_create_fn)0x0001e3d1u)
#define VTASK_DELAY      ((vtask_delay_fn)0x00031809u)
#define XTASK_GET_TICK   ((xtask_tick_fn)0x000350edu)
#define DEV_FIND_NAME    ((dev_find_name_fn)0x0000e311u)
#define DEV_OPEN_ID      ((dev_open_id_fn)0x0000e36du)
#define DEV_READ         ((dev_read_fn)0x0000e399u)
#define DEV_WRITE        ((dev_write_fn)0x0000e425u)
#else
/* ---- Verified N3 01.00.0900 AP Thumb-2 symbols (bit0 = 1) ---- */
#define STOCK_OMC_INIT   ((omc_init_fn)0x00028781u)
#define AP_LOG           ((ap_log_fn)0x0000587du)
#define KAL_TASK_CREATE  ((kal_task_create_fn)0x00023391u)
#define VTASK_DELAY      ((vtask_delay_fn)0x0003a7d9u)
#define XTASK_GET_TICK   ((xtask_tick_fn)0x0003f6e9u)
#define DEV_FIND_NAME    ((dev_find_name_fn)0x0000e4cdu)
#define DEV_OPEN_ID      ((dev_open_id_fn)0x0000e529u)
#define DEV_READ         ((dev_read_fn)0x0000e555u)
#define DEV_WRITE        ((dev_write_fn)0x0000e5e1u)
#endif

#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))

#define MPU_RNR   0xe000ed98u
#define MPU_RBAR  0xe000ed9cu
#define MPU_RASR  0xe000eda0u

#ifdef TARGET_G3_1400
#define L1C_DUMP_BASE_PTR  0x71202780u
#define L1C_RXDFE_DUMP_CTL 0x71203634u
#else
#define L1C_DUMP_BASE_PTR  0x71201ddcu
#define L1C_RXDFE_DUMP_CTL 0x71202e64u
#endif
#define IQ_DUMP_FALLBACK   0x50020000u
#define IQ_DUMP_DST        0x731d8000u
#define IQ_DUMP_MAX        0x001e8000u

#define ODJI_MAGIC            0x494a444fu
#define CMD_PING              1u
#define CMD_R32               2u
#define CMD_W32               3u
#define CMD_READ_MEM          4u
#define CMD_IQ_CAPTURE        5u
#define CMD_BENCH_TX          6u
#define CMD_IQ_ARM_ONLY       7u
#define CMD_W32_BATCH         8u
#define CMD_TUNE_5G           9u
#define CMD_SET_BW            10u
#define CMD_SCAN_CH           11u
#define CMD_IQ_STREAM_I8      12u
#define CMD_IQ_STREAM_RAW     13u
#define CMD_RESTORE_DIGITAL   14u
/* 16: capture + FM demod on the M7, int8 baseband out (idea: SlayMedia/OpenDJI 6e7d941, MIT) */
#define CMD_FM_DEMOD          16u

/* Optional flag in CMD_IQ_CAPTURE a3 (sf_count): wait for active 5.8G window before full capture */
#define IQ_FLAG_WAIT_ACTIVE   0x80000000u

#ifdef TARGET_G3_1400
#define G3_SCAN_SLOT0_A      0x71286ab0u
#define G3_SCAN_SLOT1_A      0x71286ab8u
#define G3_SCAN_SLOT1_BW     0x71286abcu
#define G3_SCAN_SLOT0_B      0x71286ac4u
#define G3_SCAN_SLOT1_B      0x71286ac8u
#define L1C_SCAN_BW          G3_SCAN_SLOT0_A
#define L1C_RF_CUR_NF        0x71248f7cu
#else
#define L1C_SCAN_BW          0x7125331cu
#define L1C_SCAN_SLOT0       0x71253324u
#define L1C_SCAN_SLOT1       0x71253328u
#define L1C_RF_CUR_NF        0x71238dacu
#endif

struct __attribute__((packed)) odji_req {
    uint32_t magic;
    uint32_t cmd;
    uint32_t a0;
    uint32_t a1;
    uint32_t a2;
    uint32_t a3;
};

struct __attribute__((packed)) odji_rsp {
    uint32_t magic;
    uint32_t cmd;
    uint32_t status;
    uint32_t len;
};

struct kal_task_attr {
    const char *name;
    void       *stack_buf;
    uint32_t    stack_size;
    uint32_t    priority;
    uint32_t    flags;
    void      (*entry)(void *);
    void       *arg;
    uint32_t    rsv[3];
};

static void    *g_task_handle;
static uint32_t g_mmio_buf[512];
static uint8_t  g_rx_buf[2048];
static uint8_t  g_stream_buf[65536];

static int usb_send_all(void *dev, const uint8_t *src, uint32_t len);

static void map_shareram_mpu_r12(void)
{
    REG32(MPU_RNR)  = 12u;
    REG32(MPU_RBAR) = 0x73000000u | 0x10u | 12u;
    REG32(MPU_RASR) = 0x1308002bu;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
}

/* Receive-only address write guard (adv25 F6): forbid TXDFE and CP/TX
 * reset/release regs. Shared with s2_sdr_agent.c via s2_addr_guard.h. */
static int is_write_forbidden(uint32_t addr)
{
    return s2_is_write_forbidden(addr);
}

static uint32_t get_live_dump_base(void)
{
    uint32_t base = REG32(L1C_DUMP_BASE_PTR);
    if (base < 0x50000000u || base > 0x53000000u || (base & 0xfffu) != 0u ||
        s2_is_write_range_forbidden(base, 0x60u)) {   /* writes +0x20..+0x5c */
        base = IQ_DUMP_FALLBACK;
    }
    return base;
}

static int is_valid_n3_5g_nf(uint32_t nf)
{
    if (nf >= 0x0810u && nf <= 0x0887u) return 1;
    if (nf >= 0x08ecu && nf <= 0x0adfu) return 1;
    return 0;
}

static uint32_t set_bw_code(uint32_t bw)
{
#ifdef TARGET_G3_1400
    uint32_t w_ab0 = (REG32(G3_SCAN_SLOT0_A) & 0x0000ffffu) | (bw << 16);
    uint32_t w_ac4 = (REG32(G3_SCAN_SLOT0_B) & 0x0000ffffu) | (bw << 16);
    uint32_t w_ac8 = (REG32(G3_SCAN_SLOT1_B) & 0x0000ffffu) | (bw << 16);
    REG32(G3_SCAN_SLOT0_A)  = w_ab0;
    REG32(G3_SCAN_SLOT1_BW) = bw;
    REG32(G3_SCAN_SLOT0_B)  = w_ac4;
    REG32(G3_SCAN_SLOT1_B)  = w_ac8;
#else
    uint32_t cur = REG32(L1C_SCAN_BW);
    REG32(L1C_SCAN_BW) = (cur & 0x0000ffffu) | (bw << 16);
#endif
    __asm__ volatile("dsb sy\n\t" ::: "memory");
    return REG32(L1C_SCAN_BW);
}

static void restore_digital_stock(void)
{
#ifdef TARGET_G3_1400
    REG32(G3_SCAN_SLOT0_A)  = 0x00040a00u;
    REG32(G3_SCAN_SLOT1_A)  = 0x08560001u;
    REG32(G3_SCAN_SLOT1_BW) = 0x00000005u;
    REG32(G3_SCAN_SLOT0_B)  = 0x00040a00u;
    REG32(G3_SCAN_SLOT1_B)  = 0x00050856u;
#else
    set_bw_code(5u);
    REG32(L1C_SCAN_SLOT0) = 0x0a000200u;
    REG32(L1C_SCAN_SLOT1) = 0x00010856u;
#endif
    __asm__ volatile("dsb sy\n\t" ::: "memory");
}

static uint32_t tune_5g_sync(uint32_t nf, uint32_t *out_ms)
{
#ifdef TARGET_G3_1400
    uint32_t bw0 = REG32(G3_SCAN_SLOT0_A) & 0xffff0000u;
    uint32_t bw1 = REG32(G3_SCAN_SLOT1_B) & 0xffff0000u;
    uint32_t flg = REG32(G3_SCAN_SLOT1_A) & 0x0000ffffu;
    REG32(G3_SCAN_SLOT0_A) = bw0 | nf;
    REG32(G3_SCAN_SLOT1_A) = flg | (nf << 16);
    REG32(G3_SCAN_SLOT0_B) = bw0 | nf;
    REG32(G3_SCAN_SLOT1_B) = bw1 | nf;
#else
    uint32_t w0 = (REG32(L1C_SCAN_SLOT0) & 0x0000ffffu) | (nf << 16);
    uint32_t w1 = (REG32(L1C_SCAN_SLOT1) & 0xffff0000u) | nf;
    REG32(L1C_SCAN_SLOT0) = w0;
    REG32(L1C_SCAN_SLOT1) = w1;
#endif
    __asm__ volatile("dsb sy\n\t" ::: "memory");
    uint32_t cur = 0u;
    uint32_t ms = 0u;
    for (; ms < 800u; ms++) {
#ifdef TARGET_G3_1400
        cur = REG32(L1C_RF_CUR_NF) & 0xffffu;
#else
        cur = (REG32(L1C_RF_CUR_NF) >> 16) & 0xffffu;
#endif
        if (cur == nf) break;
        VTASK_DELAY(1);
    }
    if (cur == nf && ms > 0u) {
        VTASK_DELAY(35);
    }
    if (out_ms) *out_ms = ms;
    return cur;
}

static uint32_t isqrt32(uint32_t x)
{
    uint32_t r = 0u;
    uint32_t bit = 1u << 30;
    while (bit > x) bit >>= 2;
    while (bit != 0u) {
        if (x >= r + bit) {
            x -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
        bit >>= 2;
    }
    return r;
}

/* Quick strided AC-amplitude probe across 64 samples in SHARERAM (<0.05 ms on Cortex-M7).
 * Checks both word0 and word1 so it works regardless of ANT2 (0x04) vs ANT3 (0x08) slot. */
static uint32_t quick_iq_ac_mag(uint32_t nbytes)
{
    uint32_t npairs = nbytes / 8u;
    if (npairs < 64u) return 0u;
    uint32_t step = npairs / 64u;
    if (step == 0u) step = 1u;
    const volatile uint32_t *p = (const volatile uint32_t *)(uintptr_t)IQ_DUMP_DST;
    int32_t si0 = 0, sq0 = 0, si1 = 0, sq1 = 0;
    for (uint32_t k = 0; k < 64u; k++) {
        uint32_t idx = k * step * 2u;
        uint32_t w0 = p[idx];
        uint32_t w1 = p[idx + 1u];
        si0 += (int16_t)(w0 & 0xffffu); sq0 += (int16_t)(w0 >> 16);
        si1 += (int16_t)(w1 & 0xffffu); sq1 += (int16_t)(w1 >> 16);
    }
    int32_t mi0 = si0 >> 6, mq0 = sq0 >> 6, mi1 = si1 >> 6, mq1 = sq1 >> 6;
    uint32_t acc0 = 0u, acc1 = 0u;
    for (uint32_t k = 0; k < 64u; k++) {
        uint32_t idx = k * step * 2u;
        uint32_t w0 = p[idx];
        uint32_t w1 = p[idx + 1u];
        int32_t di0 = (int16_t)(w0 & 0xffffu) - mi0;
        int32_t dq0 = (int16_t)(w0 >> 16)     - mq0;
        int32_t di1 = (int16_t)(w1 & 0xffffu) - mi1;
        int32_t dq1 = (int16_t)(w1 >> 16)     - mq1;
        if (di0 < 0) di0 = -di0; if (dq0 < 0) dq0 = -dq0;
        if (di1 < 0) di1 = -di1; if (dq1 < 0) dq1 = -dq1;
        acc0 += (uint32_t)(di0 + dq0);
        acc1 += (uint32_t)(di1 + dq1);
    }
    uint32_t m0 = acc0 >> 6;
    uint32_t m1 = acc1 >> 6;
    return m0 > m1 ? m0 : m1;
}

static void run_iq_stream_i8(void *dev, uint32_t ant_sel, uint32_t decim,
                             uint32_t total_out_bytes, uint32_t shift)
{
    uint32_t base = get_live_dump_base();
    const uint32_t ring_base = IQ_DUMP_DST;
    const uint32_t ring_len  = 0x001e0000u;
    if (decim < 1u) decim = 1u;
    if (decim > 4u) decim = 4u;
    if (total_out_bytes == 0u) total_out_bytes = 0x00400000u;
    uint32_t ant_mask = (ant_sel == 1u) ? 0x08u : 0x04u;
    uint32_t word_off = (ant_sel == 1u) ? 1u : 0u;

    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
    REG32(base + 0x38u) = 1u;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    REG32(base + 0x38u) = 0u;
    REG32(base + 0x20u) = 0x55aau;
    REG32(base + 0x24u) = 0x00103100u;
    REG32(base + 0x28u) = ring_len;
    REG32(base + 0x2cu) = ring_base;
    (void)REG32(base + 0x5cu);
    REG32(base + 0x5cu) = 0u;
    REG32(base + 0x30u) = 1u;
    __asm__ volatile("isb sy\n\tdsb sy\n\t" ::: "memory");
    REG32(base + 0x30u) = 0u;

    REG32(L1C_RXDFE_DUMP_CTL + 0x04u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x08u) = 0xffffu;
    REG32(L1C_RXDFE_DUMP_CTL + 0x0cu) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x10u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x14u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x20u) = 0u;
    __asm__ volatile("dsb sy\n\t" ::: "memory");
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 1u | (1u << 8) | (ant_mask << 16);

    uint32_t t0 = XTASK_GET_TICK();
    struct odji_rsp hdr = { ODJI_MAGIC, CMD_IQ_STREAM_I8, t0, total_out_bytes };
    if (usb_send_all(dev, (const uint8_t *)&hdr, sizeof(hdr)) < 0) goto stop;

    for (uint32_t w = 0; w < 100u; w++) {
        uint32_t cur = REG32(base + 0x5cu);
        if (cur >= ring_base && cur < ring_base + ring_len) break;
        VTASK_DELAY(1);
    }

    uint32_t rd_off = 0u;
    uint32_t out_sent = 0u;
    uint32_t in_stride_bytes = 8u * decim;
    uint32_t stalls = 0u;

    while (out_sent < total_out_bytes) {
        uint32_t wr = REG32(base + 0x5cu);
        if (wr < ring_base || wr >= ring_base + ring_len) {
            VTASK_DELAY(1);
            if (++stalls > 500u) break;
            continue;
        }
        uint32_t wr_off = (wr - ring_base) & ~7u;
        uint32_t avail = (wr_off >= rd_off) ? (wr_off - rd_off) : (ring_len - rd_off + wr_off);
        if (avail > (ring_len * 3u) / 4u) {
            rd_off = (wr_off + ring_len - (ring_len / 4u)) % ring_len;
            rd_off &= ~7u;
            avail = ring_len / 4u;
        }
        if (avail < in_stride_bytes * 256u) {
            if (avail < in_stride_bytes * 64u) VTASK_DELAY(1);
            if (++stalls > 2000u) break;
            continue;
        }
        stalls = 0u;

        uint32_t max_pairs = (total_out_bytes - out_sent) / 2u;
        if (max_pairs > 32768u) max_pairs = 32768u;
        uint32_t avail_pairs = avail / in_stride_bytes;
        if (max_pairs > avail_pairs) max_pairs = avail_pairs;
        if (max_pairs == 0u) continue;

        int8_t *dst = (int8_t *)g_stream_buf;
        for (uint32_t k = 0; k < max_pairs; k++) {
            int32_t acc_i = 0, acc_q = 0;
            for (uint32_t d = 0; d < decim; d++) {
                uint32_t w = *(const volatile uint32_t *)(uintptr_t)(ring_base + rd_off + word_off * 4u);
                acc_i += (int16_t)(w & 0xffffu);
                acc_q += (int16_t)(w >> 16);
                rd_off += 8u;
                if (rd_off >= ring_len) rd_off = 0u;
            }
            if (decim == 2u) { acc_i >>= 1; acc_q >>= 1; }
            else if (decim == 4u) { acc_i >>= 2; acc_q >>= 2; }
            if (shift > 0u) { acc_i >>= shift; acc_q >>= shift; }
            if (acc_i > 127) acc_i = 127; else if (acc_i < -128) acc_i = -128;
            if (acc_q > 127) acc_q = 127; else if (acc_q < -128) acc_q = -128;
            dst[2u * k]      = (int8_t)acc_i;
            dst[2u * k + 1u] = (int8_t)acc_q;
        }
        uint32_t nbytes = max_pairs * 2u;
        if (usb_send_all(dev, g_stream_buf, nbytes) < 0) break;
        out_sent += nbytes;
    }

stop:
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
    REG32(base + 0x38u) = 1u;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
}

static void run_iq_stream_raw(void *dev, uint32_t total_out_bytes, uint32_t ant_mask,
                              uint32_t bw_code, uint32_t tap_sel)
{
    uint32_t base = get_live_dump_base();
    if (total_out_bytes == 0u) total_out_bytes = 0x00400000u;
    if (ant_mask == 0u)        ant_mask        = 0x04u;
    uint32_t tap = (tap_sel == 2u) ? 0u : 1u;

    /* Safety guard: restrict BW changes to live-verified {4=10MHz, 5=20MHz} (bw=3 resets G3 L1C) */
    if (bw_code == 4u || bw_code == 5u) {
        (void)set_bw_code(bw_code);
    }

    const uint32_t ring_base = IQ_DUMP_DST;
    const uint32_t ring_len  = 0x00180000u;

    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
    REG32(base + 0x38u) = 1u;
    __asm__ volatile("dsb sy\n\t" ::: "memory");
    VTASK_DELAY(2);

    REG32(base + 0x38u) = 0u;
    REG32(base + 0x20u) = 0x55aau;
    REG32(base + 0x24u) = (tap ? 0x00103100u : 0x00123100u);
    REG32(base + 0x28u) = ring_len;
    REG32(base + 0x2cu) = ring_base;
    (void)REG32(base + 0x5cu);
    REG32(base + 0x5cu) = 0u;
    REG32(base + 0x30u) = 1u;
    __asm__ volatile("isb sy\n\tdsb sy\n\t" ::: "memory");
    REG32(base + 0x30u) = 0u;

    REG32(L1C_RXDFE_DUMP_CTL + 0x04u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x08u) = 0xffffu;
    REG32(L1C_RXDFE_DUMP_CTL + 0x0cu) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x10u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x14u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x20u) = 0u;
    __asm__ volatile("dsb sy\n\t" ::: "memory");
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 1u | (tap << 8) | (ant_mask << 16);

    uint32_t t0 = XTASK_GET_TICK();
    struct odji_rsp hdr = { ODJI_MAGIC, CMD_IQ_STREAM_RAW, t0, total_out_bytes };
    if (usb_send_all(dev, (const uint8_t *)&hdr, sizeof(hdr)) < 0) goto stop_raw;

    for (uint32_t w = 0; w < 100u; w++) {
        uint32_t cur = REG32(base + 0x5cu);
        if (cur >= ring_base && cur < ring_base + ring_len) break;
        VTASK_DELAY(1);
    }

    uint32_t rd_off = 0u;
    uint32_t out_sent = 0u;
    uint32_t stalls = 0u;

    while (out_sent < total_out_bytes) {
        uint32_t wr = REG32(base + 0x5cu);
        if (wr < ring_base || wr >= ring_base + ring_len) {
            VTASK_DELAY(1);
            if (++stalls > 500u) break;
            continue;
        }
        uint32_t wr_off = (wr - ring_base) & ~63u;
        uint32_t avail = (wr_off >= rd_off) ? (wr_off - rd_off) : (ring_len - rd_off + wr_off);
        if (avail > (ring_len * 3u) / 4u) {
            rd_off = ((wr_off + ring_len - (ring_len / 4u)) % ring_len) & ~63u;
            avail  = ring_len / 4u;
        }
        uint32_t rem = total_out_bytes - out_sent;
        uint32_t need = rem < 65536u ? rem : 65536u;
        if (avail < need) {
            if (avail < 16384u) VTASK_DELAY(1);
            if (++stalls > 2000u) break;
            continue;
        }
        stalls = 0u;

        uint32_t contig = ring_len - rd_off;
        uint32_t chunk  = need;
        if (chunk > contig) chunk = contig;

        if (usb_send_all(dev, (const uint8_t *)(uintptr_t)(ring_base + rd_off), chunk) < 0) {
            break;
        }
        rd_off += chunk;
        if (rd_off >= ring_len) rd_off = 0u;
        out_sent += chunk;
    }

stop_raw:
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
    REG32(base + 0x38u) = 1u;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
}

static int usb_send_all(void *dev, const uint8_t *src, uint32_t len)
{
    uint32_t sent = 0;
    uint32_t retries = 0;
    while (sent < len) {
        uint32_t chunk = len - sent;
        if (chunk > 65536u) chunk = 65536u;
        int n = DEV_WRITE(dev, 0, src + sent, chunk);
        if (n > 0) {
            sent += (uint32_t)n;
            retries = 0;
        } else {
            if (++retries > 500u) return -1;
            VTASK_DELAY(1);
        }
    }
    return (int)sent;
}

static void send_rsp(void *dev, uint32_t cmd, uint32_t status,
                     const void *payload, uint32_t len)
{
    struct odji_rsp hdr;
    hdr.magic  = ODJI_MAGIC;
    hdr.cmd    = cmd;
    hdr.status = status;
    hdr.len    = len;
    if (usb_send_all(dev, (const uint8_t *)&hdr, sizeof(hdr)) < 0) return;
    if (len > 0 && payload != NULL) {
        usb_send_all(dev, (const uint8_t *)payload, len);
    }
}

/* ant4 (2026-12-08): DUMP_CTL as read back at the END of the last capture, still enabled (before the freeze write) */
static volatile uint32_t g_rb_ctl;
/* stallrc-1208 gap variant: tick count at the last capture freeze (DUMP_CTL = 0, +0x38 = 1) */
static volatile uint32_t g_freeze_tick;

static uint32_t run_iq_capture_once(uint32_t cfg, uint32_t len, uint32_t ant_mask, uint32_t sf_count,
                                    uint32_t timeout_ms, uint32_t *out_st)
{
    uint32_t base = get_live_dump_base();
    if (cfg == 0u)      cfg      = 0x00103100u;
    if (len == 0u)      len      = 0x00078000u;
    if (len > IQ_DUMP_MAX) len   = IQ_DUMP_MAX;
    if (ant_mask == 0u) ant_mask = 0x0cu;
    if (sf_count == 0u) sf_count = 0xffffu;
    if (timeout_ms == 0u) timeout_ms = 250u;

    uint32_t tap = ((cfg & 0x00020000u) == 0u) ? 1u : 0u;

    /* stallrc-1208 TEST (gap variant): the stop latch may only be released after DUMP_CTL = 0 has been in force
     * across at least one whole 1 ms tick (tick count >= freeze tick + 2), the same minimum the streaming path's
     * VTASK_DELAY(2) gives. Waits only when the last freeze is < 2 ticks old (arm right after an EMPTY window or a
     * gate probe) or when DUMP_CTL was found enabled; picture windows (freeze ~37 ms earlier) do not wait.
     * See research/stall-rootcause-review-1208.md. */
    uint32_t ctl_was_on = REG32(L1C_RXDFE_DUMP_CTL + 0x00u);
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
    REG32(base + 0x38u) = 1u;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    {
        uint32_t d = ctl_was_on ? 0u : (XTASK_GET_TICK() - g_freeze_tick);
        if (d < 2u) VTASK_DELAY(2u - d);
    }
    REG32(base + 0x38u) = 0u;

    REG32(base + 0x20u) = 0x55aau;
    REG32(base + 0x24u) = cfg;
    REG32(base + 0x28u) = len;
    REG32(base + 0x2cu) = IQ_DUMP_DST;
    (void)REG32(base + 0x5cu);
    REG32(base + 0x5cu) = 0u;
    REG32(base + 0x30u) = 1u;
    __asm__ volatile("isb sy\n\tdsb sy\n\t" ::: "memory");
    REG32(base + 0x30u) = 0u;

    REG32(L1C_RXDFE_DUMP_CTL + 0x04u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x08u) = (sf_count & 0xffffu);
    REG32(L1C_RXDFE_DUMP_CTL + 0x0cu) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x10u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x14u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x20u) = 0u;
    __asm__ volatile("dsb sy\n\t" ::: "memory");
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 1u | (tap << 8) | ((ant_mask & 0xffu) << 16);

    uint32_t st = 0u;
    uint32_t prev_st = 0u;
    uint32_t wrapped = 0u;
    uint32_t settle = 0u;
    for (uint32_t t = 0; t < timeout_ms; t++) {
        st = REG32(base + 0x5cu);
        if (st >= IQ_DUMP_DST) {
            if (prev_st > st) {
                wrapped = 1u;
                break;
            }
            if (st >= IQ_DUMP_DST + len) break;
            if (sf_count != 0xffffu) {
                uint32_t done_sf = (REG32(L1C_RXDFE_DUMP_CTL + 0x10u) >> 16) & 0xffu;
                if (done_sf >= sf_count && st > IQ_DUMP_DST) {
                    if (st == prev_st) {
                        if (++settle >= 3u) break;
                    } else {
                        settle = 0u;
                    }
                }
            }
            prev_st = st;
        }
        VTASK_DELAY(1);
    }

    g_rb_ctl = REG32(L1C_RXDFE_DUMP_CTL + 0x00u);   /* ant4: proof of the chain mask in force during the capture */
    /* Clean freeze, then re-read exact post-freeze DMA write pointer (no mid-frame seam!) */
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
    REG32(base + 0x38u) = 1u;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    g_freeze_tick = XTASK_GET_TICK();   /* stallrc-1208 gap variant: when DUMP_CTL went 0 */

    uint32_t st_frozen = REG32(base + 0x5cu);
    if (st_frozen >= IQ_DUMP_DST && st_frozen < IQ_DUMP_DST + len) {
        if (st_frozen < prev_st) wrapped = 1u;
        st = st_frozen;
    }

    if (out_st) *out_st = wrapped ? (st | 1u) : (st & ~1u);
    return len;
}

static uint32_t run_iq_capture(uint32_t cfg, uint32_t len, uint32_t ant_mask, uint32_t sf_arg,
                               uint32_t timeout_ms, uint32_t *out_st)
{
    uint32_t want_gate = (sf_arg & IQ_FLAG_WAIT_ACTIVE) != 0u;
    uint32_t sf_count  = sf_arg & 0xffffu;

    /* Optional O4 idle-scan active-window sync gate:
     * Stock O4 idle search gates 5.8G RX on ~51 ms ON / ~60 ms OFF.
     * Probing 1 ms (122,880 B) takes ~1-2 ms; if RF is muted (AC mag < 12), wait in
     * 8 ms steps (up to 72 ms) until the 51 ms ON window opens, then capture a full clean
     * 16 ms field so the subsequent 77 ms USB readout overlaps the next 60 ms OFF gap. */
    if (want_gate && len >= 0x00060000u) {
        uint32_t probe_st = 0u;
        for (uint32_t tries = 0; tries < 9u; tries++) {
            run_iq_capture_once(cfg, 0x0001e000u, ant_mask, 0xffffu, 15u, &probe_st);
            if (quick_iq_ac_mag(0x0001e000u) >= 12u) break;
            VTASK_DELAY(8);
        }
    }

    return run_iq_capture_once(cfg, len, ant_mask, sf_count, timeout_ms, out_st);
}

/* CMD_FM_DEMOD (16): capture exactly like CMD_IQ_CAPTURE, then FM-demodulate on the
 * Cortex-M7 and send int8 baseband (64 counts/rad, see s2_fm_disc.h) instead of the
 * raw 8 B/sample I/Q. Idea and command number: SlayMedia/OpenDJI 6e7d941 (MIT);
 * this is a rewrite that matches the daemon's fix6 processing (slot auto-pick, DC
 * removal, buffer-index skip, wrap seam, RF rms) so the output equals the float path.
 *   a0 cap_bytes (0 = 0x1e0000)   a1 ant_mask (4/8, as CMD_IQ_CAPTURE a2)
 *   a2 bits 0-23 skip_pairs: buffer pairs [0..skip) are not demodulated (fix6 start-up blanking)
 *      a2 bits 24-25 pick mode: 0 rms pick (as ant4), 1 click pre-check pick, 2 reserved (= 1, reports 1)
 *   a3 sf_arg as CMD_IQ_CAPTURE a3 (IQ_FLAG_WAIT_ACTIVE | 0xffff); bit 30 = plain reads
 * Reply: odji_rsp{magic, cmd, st (as CMD_IQ_CAPTURE), len = 16 + nA + nB}
 *   16-byte info: info0 = rms0_x10 | clk0 << 16, info1 = rms1_x10 | clk1 << 16,
 *     info2 = slot | hold<<1 | bad0<<2 | bad1<<3 | mode_used<<4 | rb mask<<8 | rb en<<16 | mask used<<24,
 *     info3 = nA (bytes = samples; in hold mode the segments are stride-2 decimated, counts are output samples)
 *   then segment A (time order: [max(wrap,skip)..n)) and segment B ([skip..wrap), only if
 *   the ring wrapped). The daemon must call fm_cvbs_discontinuity() between A and B.
 *   If the chosen slot's rms_x10 < 80 no baseband is sent (nA = 0): the daemon would not
 *   demodulate it either (and the M7 saves ~25 ms). Only RAM-writes: g_stream_buf. */
#define FMD_INFO_BYTES 16u
#define FMD_CHUNK      32768u
static void run_fm_demod_cmd(void *dev, uint32_t cap_bytes, uint32_t ant_mask,
                             uint32_t skip_pairs, uint32_t sf_arg)
{
    if (cap_bytes == 0u || cap_bytes > IQ_DUMP_MAX) cap_bytes = 0x001e0000u;
    cap_bytes &= ~7u;
    uint32_t pick_mode = (skip_pairs >> 24) & 3u;
    skip_pairs &= 0x00ffffffu;           /* old daemons never set bits 24+ -> mode 0 */
    if (ant_mask == 0u || ant_mask > 0x0fu) ant_mask = 0x04u;   /* ant4: any 1..15 chain mask passes through (was: 8 else 4) */
    sf_arg &= ~0x40000000u;
    g_rb_ctl = 0u;
    uint32_t st = 0u;
    run_iq_capture(0x00103100u, cap_bytes, ant_mask, sf_arg, 500u, &st);

    uint32_t npairs = cap_bytes / 8u;
    uint32_t wrap = 0u;
    if ((st & 1u) != 0u && st > IQ_DUMP_DST) {
        uint32_t off = (st - IQ_DUMP_DST) & ~7u;
        if (off != 0u && off < cap_bytes) wrap = off / 8u;
    } else if (st >= IQ_DUMP_DST && st < IQ_DUMP_DST + cap_bytes) {
        npairs = ((st - IQ_DUMP_DST) & ~7u) / 8u;      /* timed out: only the valid part */
    }
    const volatile uint32_t *p = (const volatile uint32_t *)(uintptr_t)IQ_DUMP_DST;

    /* rms + DC of both slots + per-lane energies from 1024 strided pairs (s2_pairpick.h, host-tested) */
    int32_t dc[4]; uint32_t rms[2]; uint64_t le[4];
    pp_measure(p, npairs, dc, rms, le);
    if (npairs < 1024u) npairs = 0u;     /* too short to measure: treated as no signal below */

    uint32_t sk = skip_pairs < npairs ? skip_pairs : 0u;
    uint32_t a_start, a_cnt, b_start = sk, b_cnt = 0u;
    if (wrap > 0u && wrap < npairs) {
        a_start = wrap > sk ? wrap : sk;
        a_cnt   = npairs - a_start;
        b_cnt   = wrap > sk ? wrap - sk : 0u;
    } else {
        a_start = sk;
        a_cnt   = npairs - sk;
    }
    struct pp_pick pk;
    pp_decide(p, npairs, a_start, a_cnt, b_start, b_cnt, pick_mode, ant_mask, rms, le, dc, (int8_t *)g_stream_buf, &pk);
    uint32_t slot = pk.slot, dstride = pk.hold ? 2u : 1u;
    if (rms[slot] < 80u) { a_cnt = 0u; b_cnt = 0u; }
    a_cnt /= dstride; b_cnt /= dstride;    /* output samples (hold: x2 decimated; stride 1 = unchanged) */

    struct odji_rsp hdr = { ODJI_MAGIC, CMD_FM_DEMOD, st, FMD_INFO_BYTES + a_cnt + b_cnt };
    if (usb_send_all(dev, (const uint8_t *)&hdr, sizeof(hdr)) < 0) return;

    /* ant4 slot word: bit0 slot, bits 8-15 read-back mask byte, bit16 read-back enable, bits 24-31 mask used */
    uint32_t rb = g_rb_ctl;
    uint32_t info[4] = { rms[0] | (pk.clk[0] << 16), rms[1] | (pk.clk[1] << 16),
                         slot | (pk.hold << 1) | (pk.bad[0] << 2) | (pk.bad[1] << 3) | (pk.mode_used << 4) | (((rb >> 16) & 0xffu) << 8) | ((rb & 1u) << 16) | ((ant_mask & 0xffu) << 24), a_cnt };
    uint8_t *out = g_stream_buf;
    uint32_t pre = FMD_INFO_BYTES;
    for (uint32_t i = 0; i < 4u; i++) {
        out[4u*i]   = (uint8_t)info[i];         out[4u*i+1] = (uint8_t)(info[i] >> 8);
        out[4u*i+2] = (uint8_t)(info[i] >> 16); out[4u*i+3] = (uint8_t)(info[i] >> 24);
    }
    uint32_t seg_start[2] = { a_start, b_start };
    uint32_t seg_cnt[2]   = { a_cnt, b_cnt };
    for (uint32_t sg = 0; sg < 2u; sg++) {
        int32_t pi = 0, pq = 0;
        int have_prev = 0;               /* each segment starts fresh: no phase step across the seam */
        for (uint32_t done = 0u; done < seg_cnt[sg]; ) {
            uint32_t n = seg_cnt[sg] - done;
            if (n > FMD_CHUNK - FMD_INFO_BYTES) n = FMD_CHUNK - FMD_INFO_BYTES;
            pp_fmd_run(p, npairs, (seg_start[sg] + done * dstride) % npairs, n, dstride, slot,
                       dc[2u * slot], dc[2u * slot + 1u], &pi, &pq, &have_prev,
                       (int8_t *)(out + pre));
            if (usb_send_all(dev, out, pre + n) < 0) return;
            pre = 0u;                    /* info went out with the first chunk */
            done += n;
        }
    }
    if (pre != 0u) usb_send_all(dev, out, pre);   /* no baseband at all: info only */
}

/* ======================= m7fast additions (2026-12-08) =======================
 * CMD_FM_DEMOD_FAST (18) and CMD_M7_PROBE (19). Everything above this line is
 * hook_ant4.c unchanged. See notes/m7-speed-1208.md.
 * Cache/SCB register addresses and the invalidate-by-address idea are taken from
 * CMSIS core_cm7.h (SCB_InvalidateDCache_by_Addr), Copyright (c) 2009-2018 ARM
 * Limited, SPDX-License-Identifier: Apache-2.0; here written as plain register accesses. */
#ifdef M7_OV
#define OV_SUB 4096u   /* demod sub-chunk in samples (~0.55 ms) = the polling interval of the armed capture */
#endif
#define CMD_FM_DEMOD_FAST   18u
#define CMD_M7_PROBE        19u
#define FMF_MAGIC           0x4d374658u      /* 'XF7M' little endian trailer magic */
#define M7P_MAGIC           0x4d375042u      /* 'M7PB' probe reply magic */

#define SCB_CCR       0xe000ed14u
#define SCB_CLIDR     0xe000ed78u
#define SCB_CCSIDR    0xe000ed80u
#define SCB_CSSELR    0xe000ed84u
#define SCB_DCIMVAC   0xe000ef5cu
#define MPU_TYPE_R    0xe000ed90u
#define MPU_CTRL_R    0xe000ed94u
#define MPU_RNR_R     0xe000ed98u
#define MPU_RBAR_R    0xe000ed9cu
#define MPU_RASR_R    0xe000eda0u
#define DEMCR_R       0xe000edfcu
#define DWT_CTRL_R    0xe0001000u
#define DWT_CYCCNT_R  0xe0001004u
#define DWT_LAR_R     0xe0001fb0u

static int g_dwt_state;                      /* 0 = not tried, 1 = counting, -1 = CYCCNT does not move */

/* Enable DEMCR.TRCENA + DWT_CTRL.CYCCNTENA once; returns 1 when CYCCNT really moves. */
static int m7_dwt_init(void)
{
    if (g_dwt_state != 0) return g_dwt_state > 0;
    REG32(DEMCR_R) |= (1u << 24);
    REG32(DWT_LAR_R) = 0xc5acce55u;          /* M7 DWT lock access register; harmless if absent */
    REG32(DWT_CTRL_R) |= 1u;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    uint32_t c0 = REG32(DWT_CYCCNT_R);
    for (volatile int i = 0; i < 32; i++) { }
    g_dwt_state = (REG32(DWT_CYCCNT_R) != c0) ? 1 : -1;
    return g_dwt_state > 0;
}
static inline uint32_t m7_cyc(void) { return g_dwt_state > 0 ? REG32(DWT_CYCCNT_R) : 0u; }


#ifdef M7_OV
/* ======== m7pick-ov (2026-12-09): arm field N+1 while field N is still demodulated =========================
 * Design: research/m7-overlap-design-1209.md. Logic (host-tested): s2_ovlap.h. Only cmd 18 uses it, and only when the
 * request carries a hint in a1 bits 8-11 (the NEXT request's chain mask); without the hint nothing changes. */
static struct ov_ctl g_ov;
static uint32_t g_ov_base;      /* DMA control block base used for the armed capture */
static uint32_t g_ov_prev_st;   /* last write pointer seen while polling (wrap detection) */
static uint32_t g_ov_wrapped;
static uint32_t g_ov_rb;        /* chain-mask proof read at the freeze (kept for the request that consumes the field) */

static void ov_freeze(void)     /* same freeze as the end of run_iq_capture_once */
{
    g_ov_rb = g_rb_ctl = REG32(L1C_RXDFE_DUMP_CTL + 0x00u);   /* chain-mask proof, read before the freeze as in run_iq_capture_once */
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;      /* capture engine off */
    REG32(g_ov_base + 0x38u) = 1u;               /* stop latch on */
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    g_freeze_tick = XTASK_GET_TICK();
}
static void ov_cancel(void)     /* any other command, or a request that does not match: drop the armed capture */
{
    if (g_ov.state == OV_ARMED || g_ov.state == OV_DONE) { if (g_ov.state == OV_ARMED) ov_freeze(); }
    g_ov.state = OV_IDLE;
}
/* arm exactly like run_iq_capture_once (copy of its arm half, unchanged register sequence), no waiting for the end */
static void ov_arm_hw(uint32_t len, uint32_t ant_mask, uint32_t sf_arg)
{
    uint32_t base = get_live_dump_base();
    uint32_t cfg = 0x00103100u, tap = ((cfg & 0x00020000u) == 0u) ? 1u : 0u;
    uint32_t sf_count = sf_arg & 0xffffu;
    uint32_t ctl_was_on = REG32(L1C_RXDFE_DUMP_CTL + 0x00u);
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
    REG32(base + 0x38u) = 1u;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    { uint32_t d = ctl_was_on ? 0u : (XTASK_GET_TICK() - g_freeze_tick); if (d < 2u) VTASK_DELAY(2u - d); }
    REG32(base + 0x38u) = 0u;
    REG32(base + 0x20u) = 0x55aau;
    REG32(base + 0x24u) = cfg;
    REG32(base + 0x28u) = len;
    REG32(base + 0x2cu) = IQ_DUMP_DST;
    (void)REG32(base + 0x5cu);
    REG32(base + 0x5cu) = 0u;
    REG32(base + 0x30u) = 1u;
    __asm__ volatile("isb sy\n\tdsb sy\n\t" ::: "memory");
    REG32(base + 0x30u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x04u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x08u) = sf_count;
    REG32(L1C_RXDFE_DUMP_CTL + 0x0cu) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x10u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x14u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x20u) = 0u;
    __asm__ volatile("dsb sy\n\t" ::: "memory");
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 1u | (tap << 8) | ((ant_mask & 0xffu) << 16);
    g_ov_base = base; g_ov_prev_st = 0u; g_ov_wrapped = 0u;
    g_ov.state = OV_ARMED; g_ov.len = len; g_ov.ant = ant_mask; g_ov.sf_arg = sf_arg;
}
/* one poll of the armed capture: ring end (or wrap) reached -> freeze, state DONE. Returns writer high-water W (bytes). */
static uint32_t ov_poll(void)
{
    if (g_ov.state != OV_ARMED) return 0u;
    __asm__ volatile("dmb sy\n\t" ::: "memory");   /* issue 8: all ring loads done before the pointer read */
    uint32_t st = REG32(g_ov_base + 0x5cu), w = 0u;
    if (st >= IQ_DUMP_DST) {
        if (g_ov_prev_st > st) g_ov_wrapped = 1u;
        w = g_ov_wrapped ? g_ov.len : (st - IQ_DUMP_DST);
        if (g_ov_wrapped || st >= IQ_DUMP_DST + g_ov.len) {
            ov_freeze();
            uint32_t sf = REG32(g_ov_base + 0x5cu);   /* exact post-freeze pointer, as run_iq_capture_once */
            if (sf >= IQ_DUMP_DST && sf < IQ_DUMP_DST + g_ov.len) { if (sf < g_ov_prev_st) g_ov_wrapped = 1u; st = sf; }
            g_ov.st = g_ov_wrapped ? (st | 1u) : (st & ~1u);
            g_ov.state = OV_DONE;
            if (g_ov_wrapped) w = (st - IQ_DUMP_DST) > 0u ? g_ov.len : w;
        }
        g_ov_prev_st = st;
    }
    return w;
}
/* the next request arrived for the armed capture: wait for the end (like run_iq_capture_once's loop), return its st */
static uint32_t ov_finish(uint32_t timeout_ms)
{
    for (uint32_t t = 0; t < timeout_ms && g_ov.state == OV_ARMED; t++) { (void)ov_poll(); if (g_ov.state == OV_ARMED) VTASK_DELAY(1); }
    if (g_ov.state == OV_ARMED) { ov_freeze(); g_ov.st = g_ov_prev_st >= IQ_DUMP_DST ? ((g_ov_prev_st & ~1u)) : 0u; g_ov.state = OV_DONE; }
    g_ov.state = OV_IDLE;
    return g_ov.st;
}
#endif
#ifdef M7_CS
#include "s2_csring.h"
/* cs_lut.h moved to the daemon (cs_expand.h, fix35) */
#include "s2_cs_demod.h"
/* ======== m7pick-cs (2026-12-09): arm the RX ring ONCE and follow it (research/continuous-ring-port-1209.md) ====
 * Ring-follow rules: s2_csring.h (host-tested by cs_hosttest.c). Discriminator: s2_cs_demod.h (SlayMedia fms_block_pa, MIT,
 * (c) 2026 LAP87) + cs_lut.h (our int8 phase counts, now applied by the daemon). Any problem -> the ov per-field re-arm path below runs as before. */
#define CS_RING_B    0x001e0000u   /* ring length written to base+0x28 = 245760 pairs x 8 B = 16 ms (their ring_len) */
#define CS_OUT_MAX   172032u       /* GUARD: output bytes buffered per window (1 byte per 8-B pair); daemon asks 162816; larger asks are clamped (a_cnt tells); .bss budget 256K; 2026-12-09 */
#define CS_SETTLE_TICKS 20u        /* ticks (~1 ms each) to let a fresh ring fill (16 ms) before the first window */
#define CS_TR_DEAD   0x10000000u   /* trailer mode bit28 = ring dead */
#define CS_TR_RAW    0x04000000u   /* trailer mode bit26 = cs payload is RAW fms_block_pa q (half length); the daemon applies LUT + duplicate (fix35) */
#define CS_TR_REUSED 0x08000000u   /* trailer mode bit27 = ring reused (no re-arm for this window) */
static uint8_t g_cs_out[CS_OUT_MAX] __attribute__((aligned(4)));
static struct cs_arm g_cs_arm;
static struct cs_stats g_cs_stats;
static uint32_t g_cs_tr_flags;     /* bits OR-ed into the next ov-path trailer (bit28 while the ring is dead / in backoff) */
static struct {
    uint32_t base, lane, locked, prime, o_pos, lapped_run, c_demod;
    uint32_t state[2], rms[2];
    uint32_t c_last, us, rem;      /* cycle -> microsecond clock without 32-bit wrap trouble */
} g_cs;

/* now_us clock: DWT_CYCCNT via m7_cyc() (hook line ~798, REG32(0xe0001004)) at ~625 MHz, the same conversion the ov code uses for el_us.
 * Accumulates cycle deltas so the 6.9 s wrap of the 32-bit counter never shows as a jump. Needs a call at least every ~6 s (one per block). */
static uint32_t cs_now_us(void *ctx)
{
    (void)ctx;
    uint32_t c = m7_cyc(), d = c - g_cs.c_last;
    g_cs.c_last = c;
    g_cs.rem += d;
    g_cs.us += g_cs.rem / 625u;    /* 625 cycles per us */
    g_cs.rem %= 625u;
    return g_cs.us;
}
static struct {
    uint32_t pending;                       /* 1 = the next reply must carry a diag block */
    uint32_t path;                          /* 1 ring reply, 2 real dead, 3 backoff wait */
    uint32_t real_dead_n, backoff_n, settled_n;
    uint32_t first_pending, first_rc, first_retries, wr_moved;   /* first window after the last arm */
    uint32_t arm_tick;                      /* XTASK tick of the last arm */
    uint32_t p_wr0, p_wr1, p_us;            /* 1-tick rate probe right after arm */
    uint32_t rc, a_cnt, first_flag;
    /* try6 step3 speed diag (all zero-init, .bss): per-block cycles per quad x16 (fixed point), cs blocks only (cs_block is only called from cs_window) */
    uint32_t cpq_min, cpq_max, cpq_avg, nblk;   /* cpq_min 0 = not set yet; cpq_avg = running mean (window of 4096 blocks once n > 4096) */
    uint32_t wr_prev;                           /* last writer offset seen inside the current window (0 = no valid mark; offsets are < ring so 0xffffffff never stored, see wr_mark) */
    uint32_t wr_have, wr_win, rd_win;           /* wr_have = wr_prev valid; bytes the writer advanced / the reader consumed in the current window call */
    uint32_t wr_quads, rd_quads, win_us, windows, giveups, ok_windows;   /* totals, writer/reader in 32-B quads, win_us = sum of window durations (us) */
} g_dg;   /* try4: all-zero (.bss). Non-zero initialisers made a 64-B .data that the linker put in read-only ITCM after .text (no .data in s2_ap_hook.ld, loader copies only .text); first_rc/p_wr0/p_wr1 are set at arm time (cs_try), so no init value is needed */
static uint32_t cs_wr_off(void *ctx)
{
    (void)ctx;
    __asm__ volatile("dmb sy\n\t" ::: "memory");
    uint32_t st = REG32(g_cs.base + 0x5cu);    /* DMA write pointer, absolute address */
    uint32_t v = (st >= IQ_DUMP_DST && st < IQ_DUMP_DST + CS_RING_B) ? st - IQ_DUMP_DST : 0xffffffffu;
    if (v != 0xffffffffu) {   /* try6 step3: writer advance inside a window, summed over every poll (each poll is < one ring apart, so the modulo is exact) */
        if (g_dg.wr_have) g_dg.wr_win += (v >= g_dg.wr_prev) ? v - g_dg.wr_prev : CS_RING_B - g_dg.wr_prev + v;
        g_dg.wr_prev = v; g_dg.wr_have = 1u;
    }
    return v;
}
static void cs_delay(void *ctx) { (void)ctx; VTASK_DELAY(1); }
static void cs_reset(void *ctx) { (void)ctx; g_cs.prime = 1u; g_cs.o_pos = 0u; }
/* both-lane energy (mean removed) over 64 samples of the first block; lock to the stronger lane once the signal is real (rms*10 >= 80) */
static void cs_pick_lane(const volatile uint32_t *p, uint32_t quads)
{
    if (quads < 64u) return;
    uint32_t stride = quads / 64u;
    for (uint32_t l = 0; l < 2u; l++) {
        int32_t si = 0, sq = 0;
        for (uint32_t k = 0; k < 64u; k++) { uint32_t w = p[k * stride * 8u + l]; si += (int16_t)(w & 0xffffu); sq += (int16_t)(w >> 16); }
        int32_t mi = si / 64, mq = sq / 64;
        uint64_t e = 0u;
        for (uint32_t k = 0; k < 64u; k++) { uint32_t w = p[k * stride * 8u + l]; int32_t a = (int16_t)(w & 0xffffu) - mi, b = (int16_t)(w >> 16) - mq; e += (uint64_t)((int64_t)a * a + (int64_t)b * b); }
        uint32_t ms = (uint32_t)(e >> 6);
        if (ms > 40000000u) ms = 40000000u;
        g_cs.rms[l] = isqrt32(ms * 100u);
    }
    if (!g_cs.locked) {
        g_cs.lane = (g_cs.rms[1] > g_cs.rms[0]) ? 1u : 0u;
        if (g_cs.rms[g_cs.lane] >= 80u) g_cs.locked = 1u;
    }
}
static void cs_block(void *ctx, uint32_t rd_off, uint32_t quads)
{
    (void)ctx;
    uint32_t c0 = m7_cyc();
    uint32_t was_prime = g_cs.prime;   /* the first block after a (re)start also runs the lane pick: not timed */
    const uint32_t *src = (const uint32_t *)(uintptr_t)(IQ_DUMP_DST + rd_off);
    g_dg.rd_win += quads * 32u;
    if (g_cs.prime) { cs_pick_lane((const volatile uint32_t *)src, quads); g_cs.state[0] = src[g_cs.lane]; g_cs.prime = 0u; }
    g_cs.state[1] = fms_pa_shift(fms_energy((const volatile uint32_t *)src, quads, g_cs.lane));
    /* try6 step2: raw fms_block_pa output straight into the out buffer (2 int8 q per quad, like SlayMedia fm_sin_stream.h); the LUT + duplicate now run on the A53 (daemon fix35, cs_expand.h) */
    int8_t *o = (int8_t *)(g_cs_out + g_cs.o_pos);
    if (g_cs.lane) fms_block_pa_odd(src, quads, o, g_cs.state); else fms_block_pa(src, quads, o, g_cs.state);
    g_cs.o_pos += quads * 2u;
    uint32_t cyc = m7_cyc() - c0;
    g_cs.c_demod += cyc;
    if (g_dwt_state > 0 && !was_prime && quads) {   /* try6 step3: real cs block only, whole reader cost (ring read + energy + fms_block_pa), cycles per quad x16 */
        uint32_t x = (cyc << 4) / quads;   /* cyc < 2^28 for any block (<= 1.3 MB / 32 B = 40 k quads x ~200 cyc = 8 M) */
        uint32_t n = ++g_dg.nblk;
        if (g_dg.cpq_min == 0u || x < g_dg.cpq_min) g_dg.cpq_min = x;
        if (x > g_dg.cpq_max) g_dg.cpq_max = x;
        if (n == 1u) g_dg.cpq_avg = x; else g_dg.cpq_avg = (uint32_t)((int32_t)g_dg.cpq_avg + ((int32_t)x - (int32_t)g_dg.cpq_avg) / (int32_t)(n < 4096u ? n : 4096u));
    }
}
/* try6 step3: close one cs_window call: add this call's writer advance, reader bytes and duration to the totals */
static void cs_dg_window_done(int rc)
{
    g_dg.windows++; if (rc == CS_OK) g_dg.ok_windows++; if (rc == CS_LAPPED) g_dg.giveups++;
    g_dg.wr_quads += g_dg.wr_win >> 5; g_dg.rd_quads += g_dg.rd_win >> 5;
    g_dg.win_us += g_cs_stats.us_last - g_cs_stats.us_first;   /* 0 when no clock */
    /* F2: the three totals are only ever used as ratios (B/us) by the daemon, so halve all three together before any of them can wrap
     * (2^31 = half the u32 range); the ratios stay exact and the 128-B diag format is unchanged */
    if ((g_dg.wr_quads | g_dg.rd_quads | g_dg.win_us) & 0x80000000u) { g_dg.wr_quads >>= 1; g_dg.rd_quads >>= 1; g_dg.win_us >>= 1; }
    g_dg.wr_win = 0u; g_dg.rd_win = 0u; g_dg.wr_have = 0u;
}
/* arm the ring once: same register sequence as ov_arm_hw/run_iq_capture_once, ring length CS_RING_B, continuous (sf_count 0xffff) */
static void cs_arm_hw(uint32_t base, uint32_t ant_mask)
{
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
    REG32(base + 0x38u) = 1u;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    VTASK_DELAY(2u);                       /* settle between engine off and latch release (ov_arm_hw: 2 ticks) */
    REG32(base + 0x38u) = 0u;
    REG32(base + 0x20u) = 0x55aau;
    REG32(base + 0x24u) = 0x00103100u;     /* post-filter tap config */
    REG32(base + 0x28u) = CS_RING_B;
    REG32(base + 0x2cu) = IQ_DUMP_DST;
    (void)REG32(base + 0x5cu);
    REG32(base + 0x5cu) = 0u;
    REG32(base + 0x30u) = 1u;
    __asm__ volatile("isb sy\n\tdsb sy\n\t" ::: "memory");
    REG32(base + 0x30u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x04u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x08u) = 0xffffu;
    REG32(L1C_RXDFE_DUMP_CTL + 0x0cu) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x10u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x14u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x20u) = 0u;
    __asm__ volatile("dsb sy\n\t" ::: "memory");
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 1u | (1u << 8) | ((ant_mask & 0xffu) << 16);   /* enable | tap | chain mask */
}
/* try3 self-report: 64-B block (16 LE words) sent BEFORE the 16-B trailer on every reply that cs_try touched (ring reply, real-dead reply,
 * backoff-wait reply; the dead/wait replies are the ov per-field reply, which must keep serving data, so they carry the block too). */
#define CS_DG_MAGIC  0x53434744u   /* 'DGCS' little endian: marks the diag block */
#define CS_DG_BYTES  128u          /* try6 step3: 32 LE words (was 16): words 16..26 = reader/writer speed fields, see cs_dg_fill */
#define CS_GRACE_RETRIES 6u        /* GUARD: first window after an arm gets up to 6 extra tries before it may count as dead; try3 (first-window-judged-dead theory); first_rc/first_retries are reported in the diag block, 2026-12-09 */
#define CS_GRACE_TICKS   20u       /* ticks (~1 ms each) between grace tries */
static void cs_dg_fill(uint32_t d[32])
{
    d[0] = CS_DG_MAGIC;
    d[1] = g_dg.path | (g_dg.first_flag << 8) | (g_cs.lane << 16) | ((g_dg.rc & 0xffu) << 24);
    d[2] = g_cs_stats.wr_first; d[3] = g_cs_stats.wr_last; d[4] = g_cs_stats.us_last - g_cs_stats.us_first;
    d[5] = XTASK_GET_TICK() - g_dg.arm_tick;
    d[6] = (g_dg.first_rc & 0xffu) | ((g_dg.first_retries & 0xffu) << 8) | ((g_dg.wr_moved & 1u) << 16);
    d[7] = g_dg.real_dead_n; d[8] = g_dg.backoff_n;
    d[9] = (g_cs_arm.arms & 0xffffu) | (g_cs_arm.reuses << 16);
    d[10] = g_cs.c_demod; d[11] = g_dg.a_cnt;
    d[12] = g_dg.p_wr0; d[13] = g_dg.p_wr1; d[14] = g_dg.p_us; d[15] = g_dg.settled_n;
    d[16] = g_dg.cpq_min; d[17] = g_dg.cpq_max; d[18] = g_dg.cpq_avg; d[19] = g_dg.nblk;   /* cycles per quad x16; blocks timed */
    d[20] = g_dg.wr_quads; d[21] = g_dg.rd_quads; d[22] = g_dg.win_us; d[23] = g_dg.windows;   /* writer / reader 32-B quads, window microseconds, windows */
    d[24] = g_cs_stats.laps; d[25] = g_dg.giveups; d[26] = g_dg.ok_windows;   /* lap jumps (step 1), windows that hit CS_LAP_GIVEUP, windows ended CS_OK */
    for (int i = 27; i < 32; i++) d[i] = 0u;   /* reserved */
}
static int cs_dg_send(void *dev)
{
    uint32_t d[32]; cs_dg_fill(d); g_dg.pending = 0u;
    return usb_send_all(dev, (const uint8_t *)d, CS_DG_BYTES);
}
/* returns 1 = request answered from the ring; 0 = caller runs the ov per-field path (ring state forgotten, so it is re-armed later by the backoff rules) */
static int cs_try(void *dev, uint32_t cap_bytes, uint32_t ant_mask, uint32_t skip_pairs, uint32_t sf_arg, uint32_t dwt_ok)
{
    if (sf_arg != 0xffffu) return 0;       /* gate requests (a3 bit31 etc.) stay on the per-field path */
    if (!dwt_ok) return 0;                 /* F3: without the DWT clock the lap check by time is blind (cs_hosttest: corrupt windows accepted), so no cs; the per-field (ov) path serves the request */
    uint32_t npairs = cap_bytes / 8u, win_pairs = npairs - (skip_pairs < npairs ? skip_pairs : 0u);
    if (win_pairs > CS_OUT_MAX) win_pairs = CS_OUT_MAX;
    win_pairs &= ~3u;                      /* whole 32-B quads */
    if (win_pairs < 1024u) return 0;
#ifdef M7_OV
    if (g_ov.state != OV_IDLE) ov_cancel();   /* drop an armed overlap field before judging the engine state */
#endif
    uint32_t base = get_live_dump_base();
    uint32_t ctl_want = 1u | (1u << 8) | ((ant_mask & 0xffu) << 16);
    int ident = REG32(L1C_RXDFE_DUMP_CTL + 0x00u) == ctl_want && REG32(base + 0x24u) == 0x00103100u &&
                REG32(base + 0x28u) == CS_RING_B && REG32(base + 0x2cu) == IQ_DUMP_DST;
    int dec = cs_arm_decide(&g_cs_arm, XTASK_GET_TICK(), ctl_want, ident);
    if (dec == CS_ARM_WAIT) { g_cs_arm.armed_ctl = 0u; g_cs_tr_flags |= CS_TR_DEAD; g_dg.backoff_n++; g_dg.path = 3u; g_dg.rc = 0xffu; g_dg.a_cnt = 0u; g_dg.first_flag = 0u; g_dg.pending = 1u; return 0; }   /* try3: backoff wait, counted apart from real dead; ov path replies with the diag block */
    uint32_t flags = 0u;
    g_cs.base = base;
    if (dec == CS_ARM_NOW) {
        cs_arm_hw(base, ant_mask);
        cs_arm_done(&g_cs_arm, XTASK_GET_TICK(), ctl_want);
        g_cs.locked = 0u; g_cs.lapped_run = 0u;
        g_dg.arm_tick = XTASK_GET_TICK(); g_dg.first_pending = 1u; g_dg.first_rc = 0xffu; g_dg.first_retries = 0u; g_dg.wr_moved = 0u;
        VTASK_DELAY(CS_SETTLE_TICKS);
    } else flags |= CS_TR_REUSED;
    g_cs.c_last = m7_cyc(); g_cs.us = 0u; g_cs.rem = 0u; g_cs.c_demod = 0u;
    if (dec == CS_ARM_NOW && dwt_ok) {   /* try3 rate probe: writer offset twice, 1 tick apart, with the us clock = bytes/us without ring-wrap ambiguity */
        g_dg.p_wr0 = cs_wr_off(&g_cs); uint32_t t0 = cs_now_us(&g_cs); VTASK_DELAY(1);
        g_dg.p_wr1 = cs_wr_off(&g_cs); g_dg.p_us = cs_now_us(&g_cs) - t0;
        if (g_dg.p_wr0 != g_dg.p_wr1) g_dg.wr_moved = 1u;
    }
    struct cs_ops o = { cs_wr_off, cs_delay, cs_reset, cs_block, &g_cs, dwt_ok ? cs_now_us : (uint32_t (*)(void *))0 };
    g_dg.wr_have = 0u; g_dg.wr_win = 0u; g_dg.rd_win = 0u;
    int rc = cs_window(&o, CS_RING_B, win_pairs * 8u, &g_cs_stats);
    cs_dg_window_done(rc);
    uint32_t was_first = g_dg.first_pending;
    if (was_first) {   /* try3: the first window after an arm is settle, never dead: re-try while the engine warms up (CS_GRACE_RETRIES) */
        g_dg.first_rc = (uint32_t)rc; g_dg.first_pending = 0u;
        while ((rc == CS_DEAD || rc == CS_NOPROGRESS || rc == CS_LAPPED) && g_dg.first_retries < CS_GRACE_RETRIES) {
            g_dg.first_retries++; VTASK_DELAY(CS_GRACE_TICKS);
            g_cs.c_last = m7_cyc(); g_cs.us = 0u; g_cs.rem = 0u; g_cs.c_demod = 0u; g_cs.lapped_run = 0u;
            g_dg.wr_have = 0u; g_dg.wr_win = 0u; g_dg.rd_win = 0u;
            rc = cs_window(&o, CS_RING_B, win_pairs * 8u, &g_cs_stats);
            cs_dg_window_done(rc);
        }
        if (rc == CS_OK) g_dg.settled_n++;
        if (g_cs_stats.wr_first != g_cs_stats.wr_last) g_dg.wr_moved = 1u;
    }
    g_dg.rc = (uint32_t)rc; g_dg.first_flag = was_first;
    /* try6: a lapped window (CS_LAPPED = gave up after CS_LAP_GIVEUP jumps) is an empty reply, NOT dead: no 3-in-a-row rule, no backoff; laps are counted in g_cs_stats.laps */
    if (rc == CS_DEAD || rc == CS_NOPROGRESS) { cs_mark_dead_at(&g_cs_arm, XTASK_GET_TICK()); g_cs_arm.armed_ctl = 0u; g_cs_tr_flags |= CS_TR_DEAD; g_dg.real_dead_n++; g_dg.path = 2u; g_dg.a_cnt = 0u; g_dg.pending = 1u; return 0; }   /* try3: real dead window */
    if (rc == CS_BADARG) return 0;
    uint32_t a_cnt = 0u;
    if (rc == CS_OK) { g_cs.lapped_run = 0u; if (g_cs.rms[g_cs.lane] >= 80u) a_cnt = win_pairs; }   /* weak signal or lapped window: empty reply, like the ov path */
    g_rb_ctl = REG32(L1C_RXDFE_DUMP_CTL + 0x00u);
    uint32_t wp = REG32(base + 0x5cu);
    g_dg.path = 1u; g_dg.a_cnt = a_cnt;
    struct odji_rsp hdr = { ODJI_MAGIC, CMD_FM_DEMOD_FAST, wp, FMD_INFO_BYTES + a_cnt / 2u + CS_DG_BYTES + 16u };  /* raw payload = a_cnt/2 bytes (2 per quad); info[3] still says a_cnt = expanded count */;
    if (usb_send_all(dev, (const uint8_t *)&hdr, sizeof(hdr)) < 0) return 1;
    uint32_t rb = g_rb_ctl;
    uint32_t info[4] = { g_cs.rms[0], g_cs.rms[1], g_cs.lane | (((rb >> 16) & 0xffu) << 8) | ((rb & 1u) << 16) | ((ant_mask & 0xffu) << 24), a_cnt };
    uint8_t *ib = g_stream_buf;
    for (uint32_t i = 0; i < 4u; i++) { ib[4u*i] = (uint8_t)info[i]; ib[4u*i+1] = (uint8_t)(info[i] >> 8); ib[4u*i+2] = (uint8_t)(info[i] >> 16); ib[4u*i+3] = (uint8_t)(info[i] >> 24); }
    if (usb_send_all(dev, ib, FMD_INFO_BYTES) < 0) return 1;
    uint32_t c0 = m7_cyc();
    for (uint32_t done = 0u, raw_cnt = a_cnt / 2u; done < raw_cnt; ) {
        uint32_t n = raw_cnt - done; if (n > FMD_CHUNK) n = FMD_CHUNK;
        if (usb_send_all(dev, g_cs_out + done, n) < 0) return 1;
        done += n;
    }
    uint32_t cyc_usb = m7_cyc() - c0;
    if (cs_dg_send(dev) < 0) return 1;
    uint32_t tr[4] = { FMF_MAGIC, flags | CS_TR_RAW | (dwt_ok ? 0u : 0x80000000u), dwt_ok ? g_cs.c_demod : 0u, dwt_ok ? cyc_usb : 0u };
    usb_send_all(dev, (const uint8_t *)tr, 16u);
    return 1;
}
#endif

/* Reply = same layout as CMD_FM_DEMOD (16-B info + seg A + seg B) + 16-B trailer
 * {FMF_MAGIC, mode_used (bit31 = no DWT), cyc_demod, cyc_usb}. hdr.len includes the trailer.
 *   a2 = skip_pairs (low 24 bits) | read_mode << 24 (0 per-sample, 1 LDM4, 2 LDM8)
 * Body copied from run_fm_demod_cmd; only fmd_run -> fmd_run_fast, cycle counting, trailer added. */
static void run_fm_demod_fast_cmd(void *dev, uint32_t cap_bytes, uint32_t ant_mask,
                                  uint32_t a2, uint32_t sf_arg)
{
#ifdef M7_OV
    uint32_t ov_hint = (ant_mask >> 8) & 0x0fu;   /* a1 bits 8-11: chain mask of the NEXT request (0 = no overlap) */
    ant_mask &= 0xffu;
    uint32_t ov_cap_bytes = cap_bytes ? cap_bytes : 0x001e0000u;
#endif
    uint32_t skip_pairs = a2 & 0x00ffffffu;
    uint32_t read_mode  = (a2 >> 24) & 0xffu;
    if (read_mode > 2u) read_mode = 0u;      /* GUARD: unknown mode -> plain per-sample reads, reported in mode_used */
    uint32_t dwt_ok = (uint32_t)m7_dwt_init();
    if (cap_bytes == 0u || cap_bytes > IQ_DUMP_MAX) cap_bytes = 0x001e0000u;
    cap_bytes &= ~7u;
    if (ant_mask == 0u || ant_mask > 0x0fu) ant_mask = 0x04u;
    sf_arg &= ~0x40000000u;
    g_rb_ctl = 0u;
#ifdef M7_CS
    if (cs_try(dev, cap_bytes, ant_mask, skip_pairs, sf_arg, dwt_ok)) return;
#endif
    uint32_t st = 0u;
#ifdef M7_OV
    if (ov_match(&g_ov, cap_bytes, ant_mask, sf_arg)) { st = ov_finish(500u); g_rb_ctl = g_ov_rb; }   /* issue 9: keep the proof word; field was captured during the last demod */
    else { ov_cancel(); run_iq_capture(0x00103100u, cap_bytes, ant_mask, sf_arg, 500u, &st); }
#else
    run_iq_capture(0x00103100u, cap_bytes, ant_mask, sf_arg, 500u, &st);
#endif

    uint32_t npairs = cap_bytes / 8u;
    uint32_t wrap = 0u;
    if ((st & 1u) != 0u && st > IQ_DUMP_DST) {
        uint32_t off = (st - IQ_DUMP_DST) & ~7u;
        if (off != 0u && off < cap_bytes) wrap = off / 8u;
    } else if (st >= IQ_DUMP_DST && st < IQ_DUMP_DST + cap_bytes) {
        npairs = ((st - IQ_DUMP_DST) & ~7u) / 8u;
    }
    const volatile uint32_t *p = (const volatile uint32_t *)(uintptr_t)IQ_DUMP_DST;

    int32_t sm[4];
    sm[0] = 0; sm[1] = 0; sm[2] = 0; sm[3] = 0;
    const uint32_t nm = 1024u;
    uint32_t stride = npairs / nm;
    if (stride == 0u) stride = 1u;
    if (npairs < nm) npairs = 0u;
    for (uint32_t k = 0; k < nm && npairs; k++) {
        uint32_t w0 = p[2u * k * stride], w1 = p[2u * k * stride + 1u];
        sm[0] += (int16_t)(w0 & 0xffffu); sm[1] += (int16_t)(w0 >> 16);
        sm[2] += (int16_t)(w1 & 0xffffu); sm[3] += (int16_t)(w1 >> 16);
    }
    int32_t dc[4];
    for (int i = 0; i < 4; i++) dc[i] = sm[i] >> 10;
    uint64_t e0 = 0u, e1 = 0u;
    for (uint32_t k = 0; k < nm && npairs; k++) {
        uint32_t w0 = p[2u * k * stride], w1 = p[2u * k * stride + 1u];
        int32_t a = (int16_t)(w0 & 0xffffu) - dc[0], b = (int16_t)(w0 >> 16) - dc[1];
        int32_t c = (int16_t)(w1 & 0xffffu) - dc[2], d = (int16_t)(w1 >> 16) - dc[3];
        e0 += (uint32_t)(a * a + b * b);
        e1 += (uint32_t)(c * c + d * d);
    }
    uint32_t ms0 = (uint32_t)(e0 >> 10), ms1 = (uint32_t)(e1 >> 10);
    if (ms0 > 40000000u) ms0 = 40000000u;
    if (ms1 > 40000000u) ms1 = 40000000u;
    uint32_t rms[2] = { isqrt32(ms0 * 100u), isqrt32(ms1 * 100u) };
    uint32_t slot = (rms[1] > rms[0]) ? 1u : 0u;

    uint32_t sk = skip_pairs < npairs ? skip_pairs : 0u;
    uint32_t a_start, a_cnt, b_start = sk, b_cnt = 0u;
    if (wrap > 0u && wrap < npairs) {
        a_start = wrap > sk ? wrap : sk;
        a_cnt   = npairs - a_start;
        b_cnt   = wrap > sk ? wrap - sk : 0u;
    } else {
        a_start = sk;
        a_cnt   = npairs - sk;
    }
    if (rms[slot] < 80u) { a_cnt = 0u; b_cnt = 0u; }

    #ifdef M7_CS
    uint32_t dg_b = g_dg.pending ? CS_DG_BYTES : 0u;   /* try3: dead/backoff replies carry the diag block */
#else
    uint32_t dg_b = 0u;
#endif
    struct odji_rsp hdr = { ODJI_MAGIC, CMD_FM_DEMOD_FAST, st, FMD_INFO_BYTES + a_cnt + b_cnt + dg_b + 16u };
    if (usb_send_all(dev, (const uint8_t *)&hdr, sizeof(hdr)) < 0) return;

    uint32_t rb = g_rb_ctl;
    uint32_t info[4] = { rms[0], rms[1], slot | (((rb >> 16) & 0xffu) << 8) | ((rb & 1u) << 16) | ((ant_mask & 0xffu) << 24), a_cnt };
    uint8_t *out = g_stream_buf;
    uint32_t pre = FMD_INFO_BYTES;
    for (uint32_t i = 0; i < 4u; i++) {
        out[4u*i]   = (uint8_t)info[i];         out[4u*i+1] = (uint8_t)(info[i] >> 8);
        out[4u*i+2] = (uint8_t)(info[i] >> 16); out[4u*i+3] = (uint8_t)(info[i] >> 24);
    }
    uint32_t seg_start[2] = { a_start, b_start };
    uint32_t seg_cnt[2]   = { a_cnt, b_cnt };
    uint32_t cyc_demod = 0u, cyc_usb = 0u;
#ifdef M7_OV
    /* overlap only for: hint given, DWT clock ok, one segment (no wrap), full ring, no gate flag, plain 0xffff sf_arg */
    uint32_t ov_ok = ov_eligible(ov_hint, dwt_ok, b_cnt, npairs, cap_bytes, ov_cap_bytes, sf_arg, a_start, skip_pairs);
    uint32_t ov_c_start = m7_cyc();
    g_ov.overrun |= 0u;
#endif
    for (uint32_t sg = 0; sg < 2u; sg++) {
        int32_t pi = 0, pq = 0;
        int have_prev = 0;
        for (uint32_t done = 0u; done < seg_cnt[sg]; ) {
            uint32_t n = seg_cnt[sg] - done;
            if (n > FMD_CHUNK - FMD_INFO_BYTES) n = FMD_CHUNK - FMD_INFO_BYTES;
            uint32_t c0 = m7_cyc(), c1;
#ifdef M7_OV
            /* m7pick-ov: demod in sub-chunks of OV_SUB samples; after each one (and after the USB send) arm the next
             * capture when ov_arm_ok(), poll it, and check that the writer has not passed this chunk (s2_ovlap.h). */
            for (uint32_t so = 0u; so < n; ) {
                uint32_t m = n - so; if (m > OV_SUB) m = OV_SUB;
                uint32_t a_off = ((seg_start[sg] + done + so) % npairs) * 8u;
                fmd_run_fast2(p, npairs, (seg_start[sg] + done + so) % npairs, m, slot,
                              dc[2u * slot], dc[2u * slot + 1u], &pi, &pq, &have_prev,
                              (int8_t *)(out + pre + so), read_mode);
                so += m;
                if (ov_ok) {
                    uint32_t rd_off = (seg_start[sg] + done + so) * 8u;   /* absolute ring byte of the next unread sample (one segment, no modulo) */
                    uint32_t el_us = (m7_cyc() - ov_c_start) / 625u;   /* ~625 MHz M7 clock (m7-demod-speed-1209.md) */
                    if (g_ov.state == OV_IDLE && ov_arm_rel(rd_off, skip_pairs * 8u, cap_bytes, el_us)) ov_arm_hw(cap_bytes, ov_hint, sf_arg);   /* fix1: pace from demod start; fix4: arm with the NEXT request mask */
                    uint32_t w = ov_poll();
                    if (g_ov.state != OV_IDLE && !ov_chunk_clean(w, a_off)) g_ov.overrun = 1u;
                }
            }
#else
#ifdef M7_FA   /* m7demod-1209: 4-way bit-identical demod core (s2_fm_disc_fast2.h); without M7_FA the old fmd_run_fast is used */
            fmd_run_fast2(p, npairs, (seg_start[sg] + done) % npairs, n, slot,
#else
            fmd_run_fast(p, npairs, (seg_start[sg] + done) % npairs, n, slot,
#endif
                         dc[2u * slot], dc[2u * slot + 1u], &pi, &pq, &have_prev,
                         (int8_t *)(out + pre), read_mode);
#endif
            c1 = m7_cyc(); cyc_demod += c1 - c0;
            c0 = c1;
            if (usb_send_all(dev, out, pre + n) < 0) return;
            cyc_usb += m7_cyc() - c0;
#ifdef M7_OV
            if (ov_ok) { uint32_t w = ov_poll(); uint32_t a_off = (seg_start[sg] + done + n) * 8u;   /* chunk END = next unread byte (issue 7) */ if (g_ov.state != OV_IDLE && !ov_chunk_clean(w, a_off)) g_ov.overrun = 1u; }
#endif
            pre = 0u;
            done += n;
        }
    }
    if (pre != 0u) usb_send_all(dev, out, pre);
#ifdef M7_OV
    uint32_t ov_flags = (g_ov.overrun ? 0x40000000u : 0u) | (g_ov.state != OV_IDLE ? 0x20000000u : 0u);   /* trailer mode bit30 = overrun, bit29 = next field armed */
    g_ov.overrun = 0u;
#else
    uint32_t ov_flags = 0u;
#endif
#ifdef M7_CS
    ov_flags |= g_cs_tr_flags; g_cs_tr_flags = 0u;   /* bit28 = ring dead / in backoff */
#endif
#ifdef M7_CS
    if (dg_b) { if (cs_dg_send(dev) < 0) return; }
#endif
    uint32_t tr[4] = { FMF_MAGIC, read_mode | ov_flags | (dwt_ok ? 0u : 0x80000000u),
                       dwt_ok ? cyc_demod : 0u, dwt_ok ? cyc_usb : 0u };
    usb_send_all(dev, (const uint8_t *)tr, 16u);
}


/* ---- CMD_M7_PROBE ---- */
static volatile uint32_t g_bench_sink;

/* 16 KB (4096 words) read with one access kind; returns DWT cycles. kind 0 LDR, 1 LDRD, 2 LDM4, 3 LDM8 */
static uint32_t m7_bench_read(uint32_t kind, uint32_t base)
{
    const volatile uint32_t *p = (const volatile uint32_t *)(uintptr_t)base;
    uint32_t acc = 0u, c0 = REG32(DWT_CYCCNT_R);
    if (kind == 0u) {
        for (uint32_t i = 0; i < 4096u; i += 8u, p += 8) {
            acc += p[0]; acc += p[1]; acc += p[2]; acc += p[3];
            acc += p[4]; acc += p[5]; acc += p[6]; acc += p[7];
        }
    } else if (kind == 1u) {
        for (uint32_t i = 0; i < 4096u; i += 8u, p += 8) {
            uint32_t a, b, c, d, e, f, g, h;
            __asm__ volatile("ldrd %0, %1, [%8]\n\tldrd %2, %3, [%8, #8]\n\t"
                             "ldrd %4, %5, [%8, #16]\n\tldrd %6, %7, [%8, #24]"
                             : "=&r"(a), "=&r"(b), "=&r"(c), "=&r"(d), "=&r"(e), "=&r"(f), "=&r"(g), "=&r"(h)
                             : "r"(p) : "memory");
            acc += a + b + c + d + e + f + g + h;
        }
    } else if (kind == 2u) {
        for (uint32_t i = 0; i < 4096u; i += 8u, p += 8) {
            uint32_t w[8];
            fmd_ldm4(p, w); fmd_ldm4(p + 4, w + 4);
            acc += w[0] + w[1] + w[2] + w[3] + w[4] + w[5] + w[6] + w[7];
        }
    } else {
        for (uint32_t i = 0; i < 4096u; i += 8u, p += 8) {
            uint32_t w[8];
            fmd_ldm8(p, w);
            acc += w[0] + w[1] + w[2] + w[3] + w[4] + w[5] + w[6] + w[7];
        }
    }
    uint32_t c1 = REG32(DWT_CYCCNT_R);
    g_bench_sink = acc;
    return c1 - c0;
}

/* RISKY cached bench (only when a0 bit0 is set, CCR.DC == 1 and a disabled MPU region 13..15 exists):
 * temporarily maps 64 KB inside the ring (0x73200000) as cacheable Write-Through, reads 16 KB cold
 * (LDR), warm (LDR) and cold again (LDM8), then restores the region registers. Cache lines are
 * invalidated by address (DCIMVAC) + dsb/isb before and after so no stale ring data stays cached.
 * Everything runs with IRQs masked (RTOS tick may touch RNR). Write-Through never writes back
 * but see the r0p1 Write-Through erratum note in notes/m7-speed-1208.md before trusting results.
 * Returns status: 0 ok, 1 DC off, 2 no free region, 3 DWT dead. res[3] = cold LDR, warm LDR, cold LDM8. */
#define M7B_BASE 0x73200000u
static uint32_t m7_cached_bench(uint32_t *res)
{
    if (!(REG32(SCB_CCR) & (1u << 16))) return 1u;
    if (g_dwt_state <= 0) return 3u;
    uint32_t pm, region = 0xffu, sv_rbar = 0u, sv_rasr = 0u;
    __asm__ volatile("mrs %0, primask\n\tcpsid i" : "=r"(pm) :: "memory");
    uint32_t sv_rnr = REG32(MPU_RNR_R);
    for (uint32_t r = 13u; r <= 15u; r++) {
        REG32(MPU_RNR_R) = r;
        if ((REG32(MPU_RASR_R) & 1u) == 0u) { region = r; break; }
    }
    if (region == 0xffu) {
        REG32(MPU_RNR_R) = sv_rnr;
        __asm__ volatile("msr primask, %0" :: "r"(pm) : "memory");
        return 2u;
    }
    REG32(MPU_RNR_R) = region;
    sv_rbar = REG32(MPU_RBAR_R); sv_rasr = REG32(MPU_RASR_R);
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    REG32(MPU_RBAR_R) = M7B_BASE;
    REG32(MPU_RASR_R) = 0x1302001fu;         /* XN, AP=3, TEX=000 C=1 B=0 (WT), 64 KB, enabled */
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    for (uint32_t a = M7B_BASE; a < M7B_BASE + 0x10000u; a += 32u) REG32(SCB_DCIMVAC) = a;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    res[0] = m7_bench_read(0u, M7B_BASE);    /* cold */
    res[1] = m7_bench_read(0u, M7B_BASE);    /* warm (16 KB fits the 16/32 KB D-cache) */
    for (uint32_t a = M7B_BASE; a < M7B_BASE + 0x10000u; a += 32u) REG32(SCB_DCIMVAC) = a;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    res[2] = m7_bench_read(3u, M7B_BASE);    /* cold, LDM8 */
    for (uint32_t a = M7B_BASE; a < M7B_BASE + 0x10000u; a += 32u) REG32(SCB_DCIMVAC) = a;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    REG32(MPU_RNR_R) = region;               /* restore the (disabled) region exactly as found */
    REG32(MPU_RASR_R) = 0u;
    REG32(MPU_RBAR_R) = sv_rbar;
    REG32(MPU_RASR_R) = sv_rasr;
    REG32(MPU_RNR_R) = sv_rnr;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    for (uint32_t a = M7B_BASE; a < M7B_BASE + 0x10000u; a += 32u) REG32(SCB_DCIMVAC) = a;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    __asm__ volatile("msr primask, %0" :: "r"(pm) : "memory");
    return 0u;
}

/* a0 bit0 = also run the risky cached bench. Reply payload (54 words):
 * [0] M7P_MAGIC [1] version 1 [2] CCR [3] CLIDR [4] CCSIDR(L1D) [5] MPU_TYPE [6] MPU_CTRL [7] DEMCR
 * [8] DWT_CTRL [9] CYCCNT over VTASK_DELAY(10) [10] tick delta over it [11] flags (bit0 DWT ok, bit1 cached bench ran,
 * bits 8-15 cached-bench status)  [12..43] RBAR,RASR of regions 0..15  [44..49] 16 KB read cycles:
 * ring LDR, ring LDRD, ring LDM4, ring LDM8, .bss LDR, stack LDR  [50..52] cached bench (cold LDR, warm LDR, cold LDM8) */
static void run_m7_probe_cmd(void *dev, uint32_t a0)
{
    uint32_t r[54];
    for (int i = 0; i < 54; i++) r[i] = 0u;
    int ok = m7_dwt_init();
    r[0] = M7P_MAGIC; r[1] = 1u;
    r[2] = REG32(SCB_CCR); r[3] = REG32(SCB_CLIDR);
    REG32(SCB_CSSELR) = 0u;                  /* level 1 data cache */
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    r[4] = REG32(SCB_CCSIDR);
    r[5] = REG32(MPU_TYPE_R); r[6] = REG32(MPU_CTRL_R); r[7] = REG32(DEMCR_R); r[8] = REG32(DWT_CTRL_R);
    r[11] = (uint32_t)ok;
    {   /* MPU region dump: IRQs masked only around the RNR loop, RNR restored */
        uint32_t pm;
        __asm__ volatile("mrs %0, primask\n\tcpsid i" : "=r"(pm) :: "memory");
        uint32_t sv_rnr = REG32(MPU_RNR_R);
        for (uint32_t i = 0; i < 16u; i++) {
            REG32(MPU_RNR_R) = i;
            r[12 + 2u * i] = REG32(MPU_RBAR_R);
            r[13 + 2u * i] = REG32(MPU_RASR_R);
        }
        REG32(MPU_RNR_R) = sv_rnr;
        __asm__ volatile("dsb sy\n\tisb sy\n\tmsr primask, %0" :: "r"(pm) : "memory");
    }
    if (ok) {
        uint32_t t0 = XTASK_GET_TICK(), c0 = REG32(DWT_CYCCNT_R);
        VTASK_DELAY(10);
        r[9] = REG32(DWT_CYCCNT_R) - c0; r[10] = XTASK_GET_TICK() - t0;
        for (uint32_t k = 0; k < 4u; k++) r[44 + k] = m7_bench_read(k, 0x73200000u);
        r[48] = m7_bench_read(0u, (uint32_t)(uintptr_t)g_stream_buf);   /* 16 KB inside the 64 KB .bss buffer */
        uint32_t stk[256];                                                /* 1 KB stack: GUARD: 4 KB task stack */
        for (int i = 0; i < 256; i++) stk[i] = (uint32_t)i;
        {
            const volatile uint32_t *sp = stk;
            uint32_t acc = 0u, c1 = REG32(DWT_CYCCNT_R);
            for (int rep = 0; rep < 16; rep++)
                for (uint32_t i = 0; i < 256u; i += 8u) {
                    acc += sp[i]; acc += sp[i+1]; acc += sp[i+2]; acc += sp[i+3];
                    acc += sp[i+4]; acc += sp[i+5]; acc += sp[i+6]; acc += sp[i+7];
                }
            r[49] = REG32(DWT_CYCCNT_R) - c1;     /* 4096 word reads from the stack (1 KB x 16) */
            g_bench_sink = acc;
        }
        if (a0 & 2u) {   /* m7demod-1209: compute-only bench, 4096 samples from ITCM-resident real IQ, old core vs 4-way core; r[50]/r[51] = DWT cycles, r[52] = outputs equal (1) */
            static int8_t o1[128], o2[128];
            const volatile uint32_t *bp = (const volatile uint32_t *)(uintptr_t)g_bench_iq;
            int32_t pi1 = 0, pq1 = 0, pi2 = 0, pq2 = 0; int hp1 = 1, hp2 = 1;
            uint32_t c1 = REG32(DWT_CYCCNT_R);
            for (int rep = 0; rep < 32; rep++) fmd_run_fast(bp, 128u, 0u, 128u, 0u, 100, -50, &pi1, &pq1, &hp1, o1, 2u);
            r[50] = REG32(DWT_CYCCNT_R) - c1;
            c1 = REG32(DWT_CYCCNT_R);
            for (int rep = 0; rep < 32; rep++) fmd_run_fast2(bp, 128u, 0u, 128u, 0u, 100, -50, &pi2, &pq2, &hp2, o2, 2u);
            r[51] = REG32(DWT_CYCCNT_R) - c1;
            uint32_t eq = (pi1 == pi2 && pq1 == pq2);
            {   /* scalar core at -O2 and -O3: cycles into r[53] (O2) and r[54] (O3); outputs compared with the old core */
                int32_t pa = 0, pb = 0;
                uint32_t c2 = REG32(DWT_CYCCNT_R);
                if (!(a0 & 4u)) for (int rep = 0; rep < 32; rep++) fmd_groups_O2(bp, 32u, 0u, 100, -50, &pa, &pb, o2);
                else            for (int rep = 0; rep < 32; rep++) fmd_groups_O3(bp, 32u, 0u, 100, -50, &pa, &pb, o2);
                r[53] = REG32(DWT_CYCCNT_R) - c2;   /* a0 bit 2 set: -O3 core, else -O2 core */
                for (int i = 0; i < 128; i++) if (o1[i] != o2[i]) eq |= 0x10u;
                if (pa != pi1 || pb != pq1) eq |= 0x40u;
            }
            for (int i = 0; i < 128; i++) if (o1[i] != o2[i]) eq = 0u;
            r[52] = eq;
        }
        if (a0 & 1u) {
            uint32_t res[3] = { 0, 0, 0 };
            uint32_t s = m7_cached_bench(res);
            r[50] = res[0]; r[51] = res[1]; r[52] = res[2];
            r[11] |= ((s == 0u) ? 2u : 0u) | (s << 8);
        }
    }
    send_rsp(dev, CMD_M7_PROBE, 0u, r, sizeof(r));
}
/* ===================== end m7fast additions ===================== */

static void odji_sdr_task(void *arg)
{
    (void)arg;
    VTASK_DELAY(1500);
    AP_LOG(4, "[ODJI-AP] task online v2 tick=%u, locating usb0bulk10...\r\n", XTASK_GET_TICK());

    void *dev = NULL;
    for (int i = 0; i < 50 && !dev; i++) {
        dev = DEV_FIND_NAME("usb0bulk10");
        if (!dev) VTASK_DELAY(200);
    }
    if (!dev) {
        AP_LOG(4, "[ODJI-AP] usb0bulk10 not found!\r\n");
        for (;;) VTASK_DELAY(1000);
    }

    uint32_t dev_id = *(uint32_t *)((uint8_t *)dev + 12);
    void *opened = DEV_OPEN_ID(dev_id, 3u);
    if (!opened) {
        AP_LOG(4, "[ODJI-AP] usb0bulk10 open FAILED id=0x%08x\r\n", dev_id);
        for (;;) VTASK_DELAY(1000);
    }
    AP_LOG(4, "[ODJI-AP] usb0bulk10 OPEN OK! dev=%p id=0x%08x base=0x%08x\r\n",
           opened, dev_id, get_live_dump_base());

    for (;;) {
        int n = DEV_READ(opened, 0, g_rx_buf, sizeof(g_rx_buf));
        if (n < 0) {
            VTASK_DELAY(20);
            continue;
        }
        if (n < (int)sizeof(struct odji_req)) {
            continue;
        }

        const struct odji_req *req = (const struct odji_req *)g_rx_buf;
        if (req->magic != ODJI_MAGIC) {
            continue;
        }

#ifdef M7_OV
        if (req->cmd != CMD_FM_DEMOD_FAST && req->cmd != CMD_PING && req->cmd != CMD_R32 && req->cmd != CMD_READ_MEM) ov_cancel();   /* radio/DMA state may change: drop the pre-armed field */
#endif
        switch (req->cmd) {
        case CMD_PING: {
            uint32_t base = get_live_dump_base();
            uint32_t info[8];
            info[0] = XTASK_GET_TICK();
            info[1] = REG32(base + 0x00u);
            info[2] = REG32(base + 0x24u);
            info[3] = REG32(base + 0x2cu);
            info[4] = REG32(0x52040000u);
            info[5] = REG32(0x5200c000u);
            info[6] = base;
            info[7] = REG32(0x731b6850u);
            send_rsp(opened, CMD_PING, 0u, info, sizeof(info));
            break;
        }
        case CMD_R32: {
            uint32_t addr  = req->a0 & ~3u;
            uint32_t count = req->a1;
            if (count == 0u) count = 1u;
            if (count > 512u) count = 512u;
            /* Known register/memory windows only (s2_addr_guard.h): a stray
             * address would otherwise bus-fault the M7 mid-session. */
            if (!s2_is_reg_read_allowed(addr, count * 4u)) {
                uint32_t err = 0xe0000002u;
                send_rsp(opened, CMD_R32, 0xe0000002u, &err, 4u);
                break;
            }
            for (uint32_t i = 0; i < count; i++) {
                g_mmio_buf[i] = REG32(addr + i * 4u);
            }
            send_rsp(opened, CMD_R32, 0u, g_mmio_buf, count * 4u);
            break;
        }
        case CMD_W32: {
            uint32_t addr = req->a0 & ~3u;
            if (is_write_forbidden(addr)) {
                uint32_t err = 0xe0000001u;
                send_rsp(opened, CMD_W32, 0xe0000001u, &err, 4u);
                break;
            }
            REG32(addr) = req->a1;
            uint32_t rb = REG32(addr);
            send_rsp(opened, CMD_W32, 0u, &rb, 4u);
            break;
        }
        case CMD_READ_MEM: {
            uint32_t addr = req->a0;
            uint32_t len  = req->a1;
            if (len > IQ_DUMP_MAX) len = IQ_DUMP_MAX;
            /* Confine reads to the mapped SDR windows (s2_addr_guard.h) so this
             * command cannot dump arbitrary M7-addressable memory. */
            if (!s2_is_read_allowed(addr, len)) {
                uint32_t err = 0xe0000002u;
                send_rsp(opened, CMD_READ_MEM, 0xe0000002u, &err, 4u);
                break;
            }
            send_rsp(opened, CMD_READ_MEM, 0u, (const void *)(uintptr_t)addr, len);
            break;
        }
        case CMD_IQ_CAPTURE: {
            uint32_t st = 0u;
            uint32_t cap_len = run_iq_capture(req->a0, req->a1, req->a2, req->a3, 500u, &st);
            send_rsp(opened, CMD_IQ_CAPTURE, st, (const void *)(uintptr_t)IQ_DUMP_DST, cap_len);
            break;
        }
        case CMD_FM_DEMOD: {
            run_fm_demod_cmd(opened, req->a0, req->a1, req->a2, req->a3);
            break;
        }
        case CMD_FM_DEMOD_FAST: {
            run_fm_demod_fast_cmd(opened, req->a0, req->a1, req->a2, req->a3);
            break;
        }
        case CMD_M7_PROBE: {
            run_m7_probe_cmd(opened, req->a0);
            break;
        }
        case CMD_BENCH_TX: {
            uint32_t total = req->a0 ? req->a0 : 0x00400000u;
            uint32_t src   = req->a1 ? req->a1 : IQ_DUMP_DST;
            /* Every chunk re-sends [src, src+blk); confine that span to the
             * I/Q DMA buffer so a bad host src cannot bus-fault the M7 or
             * stream arbitrary memory. */
            uint32_t span  = total > 0x00100000u ? 0x00100000u : total;
            if (!s2_range_in(src, span, IQ_DUMP_DST, IQ_DUMP_DST + IQ_DUMP_MAX)) {
                uint32_t err = 0xe0000002u;
                send_rsp(opened, CMD_BENCH_TX, err, &err, 4u);
                break;
            }
            uint32_t t0 = XTASK_GET_TICK();
            struct odji_rsp hdr = { ODJI_MAGIC, CMD_BENCH_TX, t0, total };
            usb_send_all(opened, (const uint8_t *)&hdr, sizeof(hdr));
            uint32_t rem = total;
            while (rem > 0u) {
                uint32_t blk = rem > 0x00100000u ? 0x00100000u : rem;
                if (usb_send_all(opened, (const uint8_t *)(uintptr_t)src, blk) < 0) break;
                rem -= blk;
            }
            break;
        }
        case CMD_IQ_ARM_ONLY: {
            uint32_t st = 0u;
            uint32_t base = get_live_dump_base();
            uint32_t cap_len = run_iq_capture(req->a0, req->a1, req->a2, req->a3, 250u, &st);
            uint32_t res[8];
            res[0] = st;
            res[1] = cap_len;
            res[2] = REG32(base + 0x5cu);
            res[3] = REG32(base + 0x24u);
            res[4] = REG32(IQ_DUMP_DST + 0u);
            res[5] = REG32(IQ_DUMP_DST + 4u);
            res[6] = REG32(IQ_DUMP_DST + 8u);
            res[7] = REG32(IQ_DUMP_DST + 12u);
            send_rsp(opened, CMD_IQ_ARM_ONLY, st, res, sizeof(res));
            break;
        }
        case CMD_W32_BATCH: {
            uint32_t pairs = req->a0;
            if (pairs > 64u) pairs = 64u;
            const uint32_t *kv = (const uint32_t *)(g_rx_buf + sizeof(struct odji_req));
            uint32_t ok = 0u;
            for (uint32_t i = 0; i < pairs; i++) {
                uint32_t a = kv[i * 2u] & ~3u;
                if (is_write_forbidden(a)) continue;
                REG32(a) = kv[i * 2u + 1u];
                ok++;
            }
            send_rsp(opened, CMD_W32_BATCH, ok, NULL, 0u);
            break;
        }
        case CMD_TUNE_5G: {
            uint32_t nf = req->a0 & 0xffffu;
            if (!is_valid_n3_5g_nf(nf)) {
                uint32_t err = 0xe0000002u;
                send_rsp(opened, CMD_TUNE_5G, err, &err, 4u);
                break;
            }
            uint32_t ms = 0u;
            uint32_t cur = tune_5g_sync(nf, &ms);
            uint32_t res[2] = { cur, ms };
            send_rsp(opened, CMD_TUNE_5G, (cur == nf) ? 0u : 0xe0000003u, res, sizeof(res));
            break;
        }
        case CMD_SET_BW: {
            uint32_t bw = req->a0 & 0xffffu;
            if (bw != 4u && bw != 5u) {
                uint32_t err = 0xe0000004u;
                send_rsp(opened, CMD_SET_BW, err, &err, 4u);
                break;
            }
            uint32_t rb = set_bw_code(bw);
            send_rsp(opened, CMD_SET_BW, 0u, &rb, 4u);
            break;
        }
        case CMD_SCAN_CH: {
            uint32_t nf = req->a0 & 0xffffu;
            if (!is_valid_n3_5g_nf(nf)) {
                uint32_t err = 0xe0000002u;
                send_rsp(opened, CMD_SCAN_CH, err, &err, 4u);
                break;
            }
            uint32_t lock_ms = 0u;
            uint32_t cur = tune_5g_sync(nf, &lock_ms);
            uint32_t cap_len = req->a1 ? req->a1 : 0x0003c000u;
            if (cap_len > 0x000f0000u) cap_len = 0x000f0000u;
            uint32_t st = 0u;
            run_iq_capture_once(0x00103100u, cap_len, 0x0cu, 2u, 80u, &st);
            uint32_t valid = (st > IQ_DUMP_DST && (st & 1u) == 0u) ? ((st - IQ_DUMP_DST) & ~7u) : cap_len;
            if (valid > cap_len) valid = cap_len;
            uint32_t nsamp = valid / 8u;
            if (nsamp > 16384u) nsamp = 16384u;
            int32_t sum_i2 = 0, sum_q2 = 0, sum_i3 = 0, sum_q3 = 0;
            const volatile uint32_t *p = (const volatile uint32_t *)(uintptr_t)IQ_DUMP_DST;
            for (uint32_t k = 0; k < nsamp; k++) {
                uint32_t w2 = p[2u * k];
                uint32_t w3 = p[2u * k + 1u];
                sum_i2 += (int16_t)(w2 & 0xffffu);
                sum_q2 += (int16_t)(w2 >> 16);
                sum_i3 += (int16_t)(w3 & 0xffffu);
                sum_q3 += (int16_t)(w3 >> 16);
            }
            int32_t mi2 = nsamp ? (sum_i2 / (int32_t)nsamp) : 0;
            int32_t mq2 = nsamp ? (sum_q2 / (int32_t)nsamp) : 0;
            int32_t mi3 = nsamp ? (sum_i3 / (int32_t)nsamp) : 0;
            int32_t mq3 = nsamp ? (sum_q3 / (int32_t)nsamp) : 0;
            uint32_t acc2_hi = 0, acc3_hi = 0;
            uint32_t pk2 = 0, pk3 = 0;
            for (uint32_t k = 0; k < nsamp; k++) {
                uint32_t w2 = p[2u * k];
                uint32_t w3 = p[2u * k + 1u];
                int32_t di2 = (int16_t)(w2 & 0xffffu) - mi2;
                int32_t dq2 = (int16_t)(w2 >> 16)     - mq2;
                int32_t di3 = (int16_t)(w3 & 0xffffu) - mi3;
                int32_t dq3 = (int16_t)(w3 >> 16)     - mq3;
                uint32_t e2 = (uint32_t)(di2 * di2 + dq2 * dq2);
                uint32_t e3 = (uint32_t)(di3 * di3 + dq3 * dq3);
                acc2_hi += (e2 + 8u) >> 4;
                acc3_hi += (e3 + 8u) >> 4;
                if (e2 > pk2) pk2 = e2;
                if (e3 > pk3) pk3 = e3;
            }
            uint32_t m2 = nsamp ? ((acc2_hi / nsamp) * 10000u + ((acc2_hi % nsamp) * 10000u) / nsamp) : 0u;
            uint32_t m3 = nsamp ? ((acc3_hi / nsamp) * 10000u + ((acc3_hi % nsamp) * 10000u) / nsamp) : 0u;
            uint32_t rms2_x100 = 4u * isqrt32(m2);
            uint32_t rms3_x100 = 4u * isqrt32(m3);
            uint32_t res[8] = {
                cur, lock_ms, nsamp, st,
                rms2_x100, isqrt32(pk2),
                rms3_x100, isqrt32(pk3)
            };
            send_rsp(opened, CMD_SCAN_CH, (cur == nf) ? 0u : 0xe0000003u, res, sizeof(res));
            break;
        }
        case CMD_IQ_STREAM_I8: {
            run_iq_stream_i8(opened, req->a0, req->a1, req->a2, req->a3);
            break;
        }
        case CMD_IQ_STREAM_RAW: {
            run_iq_stream_raw(opened, req->a0, req->a1, req->a2, req->a3);
            break;
        }
        case CMD_RESTORE_DIGITAL: {
            restore_digital_stock();
            uint32_t ok = REG32(L1C_SCAN_BW);
            send_rsp(opened, CMD_RESTORE_DIGITAL, 0u, &ok, 4u);
            break;
        }
        default:
            send_rsp(opened, req->cmd, 0xdead0001u, NULL, 0u);
            break;
        }
    }
}

__attribute__((section(".text.entry")))
int odji_omc_hook(void)
{
    map_shareram_mpu_r12();

    extern uint32_t __bss_start, __bss_end;
    for (uint32_t *p = &__bss_start; p < &__bss_end; p++) {
        *p = 0u;
    }

    int ret = STOCK_OMC_INIT();

    struct kal_task_attr attr;
    attr.name       = "odji_sdr";
    attr.stack_buf  = NULL;
    attr.stack_size = 0x1000u;
    attr.priority   = 0x1au;
    attr.flags      = 0u;
    attr.entry      = odji_sdr_task;
    attr.arg        = NULL;
    attr.rsv[0]     = 0u;
    attr.rsv[1]     = 0u;
    attr.rsv[2]     = 0u;

    int rc = KAL_TASK_CREATE(&g_task_handle, &attr);
    AP_LOG(4, "[ODJI-AP] omc_hook v2 ret=%d task_rc=%d handle=%p\r\n", ret, rc, g_task_handle);
    return ret;
}
