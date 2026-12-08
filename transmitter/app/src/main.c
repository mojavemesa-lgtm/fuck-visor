/* SPDX-License-Identifier: GPL-3.0-or-later
 * FM colour bars from the ESP32-S3 loop transmitter, with a UART shell.
 * Radio calls follow cyber-murmel/esp-sdr-zephyr samples/tx_tone. Bench use only. */
#include <stdlib.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>
#include <esp_sdr/esp_sdr.h>
#include <esp_sdr/esp_sdr_tx.h>
#include "bars_gen.h"

#define DAC_RATE ESP_SDR_RATE_80MSPS

static struct bars_cfg cfg;
static struct bars_info info;
static int gain_step; /* 0 = weakest */
static bool running, radio_ok;
static uint32_t pack_word(int16_t i, int16_t q)
{
	return esp_sdr_tx_word(i, q);
}

/* Field sequencer: bank 0 holds 2 bars lines, bank 1 holds [equalising-pulse line, broad-pulse line].
 * 128 bars loops + 3 vertical-interval loops (EQ line + broad line each) = 262 lines per field, switched on loop boundaries so the
 * line timing stays continuous. Without it the receiver never sees V-sync (rolling picture,
 * and the OpenDJI demod guesses PAL/NTSC from noise). */
#define FIELD_BARS_LOOPS 128
#define FIELD_VS_LOOPS 3 /* 3 x (EQ line + broad line) = 6 lines; 256 + 6 = 262 */
static volatile bool field_run;
static int fields_mode = 1; /* 0 = plain 2-line loop, 1 = V-sync fields, 2 = V-sync bank only (test) */
static size_t field_n;
static K_SEM_DEFINE(field_go, 0, 1);

static void wait_until(uint64_t deadline)
{
	uint64_t now = k_cycle_get_64();
	uint64_t hz = sys_clock_hw_cycles_per_sec();

	if (deadline > now + hz / 2000U) { /* more than 500 us away: sleep most of it */
		k_usleep((int32_t)((deadline - now) * 1000000U / hz) - 400);
	}
	while (k_cycle_get_64() < deadline) {
	}
}

static void field_thread(void *a, void *b, void *c)
{
	ARG_UNUSED(a); ARG_UNUSED(b); ARG_UNUSED(c);
	for (;;) {
		k_sem_take(&field_go, K_FOREVER);
		double hz = (double)sys_clock_hw_cycles_per_sec();
		double loop_cyc = (double)field_n / 80e6 * hz;
		double t = (double)k_cycle_get_64();

		while (field_run) {
			unsigned int key;

			t += FIELD_BARS_LOOPS * loop_cyc;
			wait_until((uint64_t)t - 200);
			key = irq_lock();
			while (k_cycle_get_64() < (uint64_t)t) {
			}
			if (field_run) {
				esp_sdr_tx_loop_start(1, field_n);
			}
			irq_unlock(key);
			t += FIELD_VS_LOOPS * loop_cyc;
			wait_until((uint64_t)t - 200);
			key = irq_lock();
			while (k_cycle_get_64() < (uint64_t)t) {
			}
			if (field_run) {
				esp_sdr_tx_loop_start(0, field_n);
			}
			irq_unlock(key);
		}
	}
}
K_THREAD_DEFINE(field_tid, 2048, field_thread, NULL, NULL, NULL, K_PRIO_PREEMPT(1), 0, 0);

static int do_stop(const struct shell *sh)
{
	if (running) {
		field_run = false;
		k_msleep(25); /* let the field thread finish its pass */
		esp_sdr_tx_loop_end();
		running = false;
		shell_print(sh, "off");
	}
	return 0;
}

static int do_start(const struct shell *sh, int mode)
{
	size_t words;
	uint32_t *bank;
	int ret;

	if (!radio_ok) {
		shell_error(sh, "radio not initialised");
		return -ENODEV;
	}
	do_stop(sh);
	cfg.mode = mode;
	ret = bars_plan(&cfg, ESP_SDR_SAMPLES_MAX, &info);
	if (ret) {
		shell_error(sh, "bad parameters (harmonic 1..3, line length)");
		return ret;
	}
	ret = esp_sdr_set_freq(info.lo_mhz);
	if (ret) {
		shell_error(sh, "LO %d MHz refused: %d (S3 locks about 1828..2781 MHz)", info.lo_mhz, ret);
		return ret;
	}
	esp_sdr_tx_set_gain(gain_step);
	ret = esp_sdr_tx_loop_begin(DAC_RATE);
	if (ret) {
		shell_error(sh, "loop_begin %d", ret);
		return ret;
	}
	bank = esp_sdr_tx_loop_buf(0, &words);
	if (!bank || words < info.n) {
		esp_sdr_tx_loop_end();
		shell_error(sh, "bank too small");
		return -ENOMEM;
	}
	ret = bars_fill_words(&cfg, bank, pack_word, words, &info);
	if (ret) {
		esp_sdr_tx_loop_end();
		shell_error(sh, "bad parameters");
		return ret;
	}
	bool fields = false;

	if (mode == BARS_MODE_BARS && ESP_SDR_BANKS > 1 && fields_mode) {
		struct bars_cfg vc = cfg;
		struct bars_info vi;
		uint32_t *b1 = esp_sdr_tx_loop_buf(1, &words);

		vc.mode = BARS_MODE_VI;
		if (b1 && bars_fill_words(&vc, b1, pack_word, words, &vi) == 0 && vi.n == info.n) {
			fields = true;
		}
	}
	ret = esp_sdr_tx_loop_start(fields && fields_mode == 2 ? 1 : 0, info.n);
	if (ret) {
		esp_sdr_tx_loop_end();
		shell_error(sh, "loop_start %d", ret);
		return ret;
	}
	running = true;
	if (fields && fields_mode == 1) {
		field_n = info.n;
		field_run = true;
		k_sem_give(&field_go);
		shell_print(sh, "V-sync fields on (%d+%d loops of 2 lines)", FIELD_BARS_LOOPS, FIELD_VS_LOOPS);
	}
	shell_print(sh, "ON AIR (%s): LO %d MHz + offset %.4f MHz = %.4f MHz; x%d -> %.3f MHz; "
		    "n=%u, gain step %d, fsc %.1f Hz", mode ? "carrier" : "bars", info.lo_mhz,
		    info.offset_hz * 1e-6, info.rf_mhz, cfg.harmonic, info.target_actual_mhz,
		    (unsigned int)info.n, gain_step, info.fsc_used_hz);
	return 0;
}

static int cur_mode = BARS_MODE_BARS;

static void restart_if_running(const struct shell *sh)
{
	if (running) {
		do_start(sh, cur_mode);
	}
}

static int cmd_start(const struct shell *sh, size_t argc, char **argv)
{
	cur_mode = BARS_MODE_BARS;
	return do_start(sh, cur_mode);
}

static int cmd_carrier(const struct shell *sh, size_t argc, char **argv)
{
	cur_mode = BARS_MODE_CARRIER;
	return do_start(sh, cur_mode);
}

static int cmd_stop(const struct shell *sh, size_t argc, char **argv)
{
	do_stop(sh);
	return 0;
}

static void set_preset(int harm, double target, double offset)
{
	cfg.harmonic = harm;
	cfg.target_mhz = target;
	cfg.offset_mhz = offset;
}

static int cmd_h1(const struct shell *sh, size_t argc, char **argv)
{
	double t = argc > 1 ? strtod(argv[1], NULL) : 2440.0;

	if (t < 2400.0 || t > 2483.0) {
		shell_error(sh, "h1 is for 2400..2483 MHz");
		return -EINVAL;
	}
	set_preset(1, t, 16.0);
	return cmd_start(sh, 0, NULL);
}

static int cmd_h2(const struct shell *sh, size_t argc, char **argv)
{
	set_preset(2, argc > 1 ? strtod(argv[1], NULL) : 5584.0, 16.0);
	return cmd_start(sh, 0, NULL);
}

static int cmd_h3(const struct shell *sh, size_t argc, char **argv)
{
	set_preset(3, argc > 1 ? strtod(argv[1], NULL) : 5800.0, 16.0);
	return cmd_start(sh, 0, NULL);
}

static int cmd_target(const struct shell *sh, size_t argc, char **argv)
{
	cfg.target_mhz = strtod(argv[1], NULL);
	restart_if_running(sh);
	return 0;
}

static int cmd_harm(const struct shell *sh, size_t argc, char **argv)
{
	int h = atoi(argv[1]);

	if (h < 1 || h > 3) {
		return -EINVAL;
	}
	cfg.harmonic = h;
	restart_if_running(sh);
	return 0;
}

static int cmd_dev(const struct shell *sh, size_t argc, char **argv)
{
	cfg.dev_pp_mhz = strtod(argv[1], NULL);
	restart_if_running(sh);
	return 0;
}

static int cmd_gain(const struct shell *sh, size_t argc, char **argv)
{
	int g = atoi(argv[1]), max = esp_sdr_tx_gain_max();

	if (g < 0 || g > max) {
		shell_error(sh, "gain step 0..%d", max);
		return -EINVAL;
	}
	gain_step = g;
	restart_if_running(sh);
	return 0;
}

static int cmd_pol(const struct shell *sh, size_t argc, char **argv)
{
	cfg.polarity = (argv[1][0] == '-' || argv[1][0] == 'n') ? -1 : 1;
	restart_if_running(sh);
	return 0;
}

static int cmd_fields(const struct shell *sh, size_t argc, char **argv)
{
	fields_mode = atoi(argv[1]);
	restart_if_running(sh);
	return 0;
}

static int cmd_offset(const struct shell *sh, size_t argc, char **argv)
{
	cfg.offset_mhz = strtod(argv[1], NULL);
	restart_if_running(sh);
	return 0;
}

static int cmd_amp(const struct shell *sh, size_t argc, char **argv)
{
	int a = atoi(argv[1]);

	cfg.amp = CLAMP(a, 1, 500);
	restart_if_running(sh);
	return 0;
}

static const struct { const char *name; size_t off; } knobs[] = {
	{"line_us", offsetof(struct bars_cfg, line_us)},
	{"hsync_us", offsetof(struct bars_cfg, hsync_us)},
	{"burst_start_us", offsetof(struct bars_cfg, burst_start_us)},
	{"burst_len_us", offsetof(struct bars_cfg, burst_len_us)},
	{"active_start_us", offsetof(struct bars_cfg, active_start_us)},
	{"active_end_us", offsetof(struct bars_cfg, active_end_us)},
	{"edge_us", offsetof(struct bars_cfg, edge_us)},
	{"setup_ire", offsetof(struct bars_cfg, setup_ire)},
	{"white_ire", offsetof(struct bars_cfg, white_ire)},
	{"burst_ire", offsetof(struct bars_cfg, burst_ire)},
	{"bar_level", offsetof(struct bars_cfg, bar_level)},
	{"fsc_hz", offsetof(struct bars_cfg, fsc_hz)},
};

static int cmd_set(const struct shell *sh, size_t argc, char **argv)
{
	for (size_t k = 0; k < ARRAY_SIZE(knobs); k++) {
		if (strcmp(argv[1], knobs[k].name) == 0) {
			*(double *)((char *)&cfg + knobs[k].off) = strtod(argv[2], NULL);
			restart_if_running(sh);
			return 0;
		}
	}
	shell_error(sh, "unknown knob; see 'bars status'");
	return -EINVAL;
}

static int cmd_status(const struct shell *sh, size_t argc, char **argv)
{
	shell_print(sh, "%s; target %.3f MHz, harmonic %d, offset %.3f MHz, dev p-p %.3f MHz (at target), "
		    "polarity %s, amp %d, gain step %d (max %d)", running ? "ON AIR" : "off",
		    cfg.target_mhz, cfg.harmonic, cfg.offset_mhz, cfg.dev_pp_mhz,
		    cfg.polarity > 0 ? "+ (sync tip lowest)" : "- (inverted)", cfg.amp, gain_step,
		    esp_sdr_tx_gain_max());
	for (size_t k = 0; k < ARRAY_SIZE(knobs); k++) {
		shell_print(sh, "  set %s = %.4f", knobs[k].name,
			    *(double *)((char *)&cfg + knobs[k].off));
	}
	return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(bars_cmds,
	SHELL_CMD_ARG(start, NULL, "start bars with current settings", cmd_start, 1, 0),
	SHELL_CMD_ARG(stop, NULL, "stop transmitting", cmd_stop, 1, 0),
	SHELL_CMD_ARG(carrier, NULL, "plain tone at the same target", cmd_carrier, 1, 0),
	SHELL_CMD_ARG(h1, NULL, "[MHz] bars direct, 2400..2483 (default 2440)", cmd_h1, 1, 1),
	SHELL_CMD_ARG(h2, NULL, "[MHz] bars via 2nd harmonic (default 5584)", cmd_h2, 1, 1),
	SHELL_CMD_ARG(h3, NULL, "[MHz] bars via 3rd harmonic (default 5800)", cmd_h3, 1, 1),
	SHELL_CMD_ARG(target, NULL, "<MHz> on-air target", cmd_target, 2, 0),
	SHELL_CMD_ARG(harmonic, NULL, "<1|2|3>", cmd_harm, 2, 0),
	SHELL_CMD_ARG(dev, NULL, "<MHz> p-p deviation at the target", cmd_dev, 2, 0),
	SHELL_CMD_ARG(gain, NULL, "<step> 0 = weakest", cmd_gain, 2, 0),
	SHELL_CMD_ARG(polarity, NULL, "<+|-> + = sync tip lowest freq", cmd_pol, 2, 0),
	SHELL_CMD_ARG(fields, NULL, "<0|1|2> 0 plain loop, 1 V-sync fields, 2 V-sync bank only", cmd_fields, 2, 0),
	SHELL_CMD_ARG(offset, NULL, "<MHz> wanted baseband offset", cmd_offset, 2, 0),
	SHELL_CMD_ARG(amp, NULL, "<1..500> DAC amplitude", cmd_amp, 2, 0),
	SHELL_CMD_ARG(set, NULL, "<knob> <value> timing/level knobs", cmd_set, 3, 0),
	SHELL_CMD_ARG(status, NULL, "show settings", cmd_status, 1, 0),
	SHELL_SUBCMD_SET_END);
SHELL_CMD_REGISTER(bars, &bars_cmds, "FM colour bars (bench test)", NULL);

int main(void)
{
	bars_cfg_default(&cfg);
	radio_ok = esp_sdr_init() == 0;
	printk("fpv_bars_tx: radio %s. Nothing is transmitted until 'bars start|h1|h2|h3|carrier'.\n",
	       radio_ok ? "ready" : "INIT FAILED");
	return 0;
}
