/*
 * test_sfp_rate.c - an SFP module of any rate sets the mode of its own SerDes only.
 *
 * RTL837X_REG_SDS_MODES holds the modes of both. The test puts a module of each
 * rate that the EEPROM's byte 12 can have into each slot, and takes it out again,
 * by calling handle_sfp() like the main loop does.
 */
#include <stdio.h>
#include <string.h>

#include "rtl837x_common.h"
#include "rtl837x_sfr.h"
#include "rtl837x_regs.h"
#include "rtl837x_serdes.h"
#include "rtl837x_pins.h"
#include "machine.h"
#include "sfp.h"
#include "timer.h"

/* What belongs to each SerDes there: the mode, USXGMII's sub mode, and the bit for an RTL8221B. */
static const uint32_t own[2] = { 0x1f | 0x1f << 10 | 1 << 21, 0x1f << 5 | 0x1f << 16 | 1 << 22 };

const struct machine machine = {
	.log_to_phys_port = { 0, 0, 0, 5, 1, 2, 3, 4, 6 },
	.sds_settings = {
		{ .usage = SDS_SFP, .sds_settings_t.sfp = { .pin_detect = 0, .pin_los = GPIO_NA } },
		{ .usage = SDS_SFP, .sds_settings_t.sfp = { .pin_detect = 1, .pin_los = GPIO_NA } },
	},
};
struct machine_runtime machine_detected;
uint8_t sfr_data[4];
volatile uint16_t SFR_DATA_U16;
extern uint8_t sfp_buf[16];

static uint32_t modes;		/* the register */
static bool in[2];		/* is there a module in the slot, and its rate */
static uint8_t rate;
static int fails;

#define CHECK(cond, ...) do { \
	printf(cond ? "  ok:   " : "  FAIL: "); printf(__VA_ARGS__); printf("\n"); \
	fails += !(cond); \
} while (0)

void write_char(char c) { (void)c; }
void print_string(const char *s) { (void)s; }
void print_string_no_syslog(const char *s) { (void)s; }
void print_byte(uint8_t b) { (void)b; }
void print_phys_port(uint8_t port) { (void)port; }
void delay(uint16_t t) { (void)t; }
void gpio_input_setup(uint8_t pin) { (void)pin; }
void gpio_output_setup(uint8_t pin, bool initial_val) { (void)pin; (void)initial_val; }
bool gpio_pin_test(uint8_t pin) { return !in[pin]; }
void timer_set(struct timer *t, clock_time_t interval) { (void)t; (void)interval; }
int timer_expired(struct timer *t) { (void)t; return 1; }
void sds_read(uint8_t sds, uint8_t page, uint8_t reg) { (void)sds; (void)page; (void)reg; SFR_DATA_U16 = 0; }
void sds_write_v(uint8_t sds, uint8_t page, uint8_t reg, uint16_t v) { (void)sds; (void)page; (void)reg; (void)v; }
void sds_modify(uint8_t sds, uint8_t page, uint8_t reg, uint16_t mask, uint16_t set) { (void)sds; (void)page; (void)reg; (void)mask; (void)set; }

bool sfp_read_block(uint8_t slot, uint8_t reg, uint8_t len)
{
	(void)slot;
	memset(sfp_buf, 'A', len);
	if (reg <= 12 && reg + len > 12)
		sfp_buf[12 - reg] = rate;
	return true;
}

void reg_read_m(uint16_t reg)
{
	uint32_t v = reg == RTL837X_REG_SDS_MODES ? modes : 0;

	sfr_data[0] = v >> 24;
	sfr_data[1] = v >> 16;
	sfr_data[2] = v >> 8;
	sfr_data[3] = v;
}

void reg_write_m(uint16_t reg)
{
	if (reg == RTL837X_REG_SDS_MODES)
		modes = (uint32_t)sfr_data[0] << 24 | sfr_data[1] << 16 | sfr_data[2] << 8 | sfr_data[3];
}

void reg_bit_clear(uint16_t reg, char bit)
{
	if (reg == RTL837X_REG_SDS_MODES)
		modes &= ~(1u << bit);
}

/* The mode for a module of that rate, off if there is none. */
static uint8_t mode_for(uint8_t r)
{
	return r == 0x01 || r == 0x02 ? SDS_100FX : r == 0x0c || r == 0x0d ? SDS_1000BASEX :
	       r >= 0x19 && r <= 0x20 ? SDS_2500BASEX : r >= 0x62 ? SDS_10GBASER : SDS_OFF;
}

/* A module of each rate in and out of the slot, while the other SerDes has these bits. */
static void slot(uint8_t sds, uint32_t others, const char *what)
{
	int wrong = 0, spilled = 0, stayed = 0, first = -1;

	for (int r = 0; r < 256; r++) {
		modes = (others & ~own[sds]) | (uint32_t)SDS_OFF << (sds ? 5 : 0);
		rate = r;
		in[sds] = true;
		handle_sfp();
		handle_sfp();
		wrong += (modes >> (sds ? 5 : 0) & 0x1f) != mode_for(r);
		if ((modes ^ others) & ~own[sds]) {
			spilled++;
			first = first < 0 ? r : first;
		}
		in[sds] = false;
		handle_sfp();
		stayed += ((modes ^ others) & ~own[sds]) != 0;
	}
	CHECK(!wrong, "slot %u: each rate gets its mode, and one that has none gets off", sds);
	if (wrong)
		printf("        %d don't\n", wrong);
	CHECK(!spilled && !stayed, "slot %u: %s, with the module in and out again", sds, what);
	if (spilled || stayed)
		printf("        %d rates change it, the first is %#x, and %d still do when the module is out\n", spilled, first, stayed);
}

int main(void)
{
	sfp_pins_last = 0x11;	/* both slots empty */
	printf("[test] a module of each rate in one slot, 10G in the other\n");
	slot(0, SDS_10GBASER << 5, "the other one stays at 10G");
	slot(1, SDS_10GBASER, "the other one stays at 10G");
	printf("[test] ... and on a board with an RTL8224 on SerDes 0\n");
	slot(1, SDS_10G_USXGMII | 2 << 10, "the way to the RTL8224 stays as it is");

	printf("test_sfp_rate: %s\n", fails ? "FAILED" : "ALL PASSED");
	return fails != 0;
}
