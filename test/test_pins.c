/*
 * test_pins.c - rtl837x_pins.c: which value of a pin's mux bit makes it a GPIO.
 *
 * Pads 0 to 27 share PIN_MUX_0: a cleared bit gives the pad to the LED engine,
 * a set bit makes it a plain GPIO. A cage's LOS on such a pad is read through
 * the GPIO input register, which with the bit cleared shows the LED instead.
 */
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>

#include "rtl837x_common.h"
#include "rtl837x_regs.h"
#include "rtl837x_pins.h"
#include "machine.h"
#include <test/hw_mock.h>
#include <test/support.h>

/* what rtl837x_pins.c links against besides the register mock */
const struct machine machine;
uint8_t sfp_buf[16];
void print_byte(uint8_t v) { (void)v; }

#define BIT10 (1UL << 10)

int main(void)
{
	/* as a board with port LEDs leaves it: every pad an LED, 27 and 29 set */
	hw_reset();
	hw_reg_set(RTL837X_PIN_MUX_0, 0x28000000);
	hw_reg_set(RTL837X_REG_GPIO_00_31_DIRECTION, 0xffffffff);
	gpio_input_setup(GPIO10_LED10);
	CHECK(hw_reg_get(RTL837X_PIN_MUX_0) == (0x28000000 | BIT10), "GPIO10 as an input: its mux bit is set, the others stay");
	CHECK(hw_reg_get(RTL837X_REG_GPIO_00_31_DIRECTION) == (uint32_t)~BIT10, "GPIO10 as an input: only its direction bit is cleared");

	hw_reset();
	gpio_output_setup(GPIO10_LED10, 1);
	CHECK(hw_reg_get(RTL837X_PIN_MUX_0) == BIT10, "GPIO10 as an output: its mux bit is set");
	CHECK(hw_reg_get(RTL837X_REG_GPIO_00_31_OUTPUT) == BIT10, "GPIO10 as an output: the level is set");
	CHECK(hw_reg_get(RTL837X_REG_GPIO_00_31_DIRECTION) == BIT10, "GPIO10 as an output: its direction bit is set");

	hw_reset();
	hw_reg_set(RTL837X_PIN_MUX_0, 0x28000000);
	gpio_input_setup(GPIO37);
	gpio_input_setup(GPIO_NA);
	CHECK(hw_reg_get(RTL837X_PIN_MUX_0) == 0x28000000, "GPIO37 and no pin at all leave the LED pads alone");

	printf("%d checks, %d failed\n", tests_run, tests_failed);
	return tests_failed != 0;
}
