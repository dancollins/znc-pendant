/*
 * Raw XPT2046 sampler for calibration. Prints one line per sample while the
 * panel reports a touch on PENIRQ:
 *
 *   raw <ms> x <x> y <y> z1 <z1> z2 <z2> z <z1 + 4096 - z2>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/sys/printk.h>

#define TOUCH DT_CHOSEN(zephyr_touch)

#define START    BIT(7)
#define CH(ch)   (((ch) & 0x7) << 4)
#define POWER_ON 0x03
#define CH_Y     1
#define CH_Z1    3
#define CH_Z2    4
#define CH_X     5

static const struct spi_dt_spec bus =
	SPI_DT_SPEC_GET(TOUCH, SPI_OP_MODE_CONTROLLER | SPI_WORD_SET(8) | SPI_TRANSFER_MSB);
static const struct gpio_dt_spec penirq = GPIO_DT_SPEC_GET(TOUCH, int_gpios);

static uint16_t conv(const uint8_t *buf, size_t idx)
{
	return ((uint16_t)(buf[idx] & 0x7F) << 5) | (buf[idx + 1] >> 3);
}

static void touch_raw_thread(void *p1, void *p2, void *p3)
{
	/* 16 clocks per conversion, commands interleaved with results */
	static const uint8_t tx[9] = {
		[0] = START | CH(CH_Z1) | POWER_ON,
		[2] = START | CH(CH_Z2) | POWER_ON,
		[4] = START | CH(CH_X) | POWER_ON,
		[6] = START | CH(CH_Y), /* power down: re-enables PENIRQ */
	};
	uint8_t rx[9];
	const struct spi_buf txb = {.buf = (void *)tx, .len = sizeof(tx)};
	const struct spi_buf rxb = {.buf = rx, .len = sizeof(rx)};
	const struct spi_buf_set txs = {.buffers = &txb, .count = 1};
	const struct spi_buf_set rxs = {.buffers = &rxb, .count = 1};
	bool touching = false;

	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);

	if (!spi_is_ready_dt(&bus) || !gpio_is_ready_dt(&penirq) ||
	    gpio_pin_configure_dt(&penirq, GPIO_INPUT) != 0) {
		printk("touch_raw: init failed\n");
		return;
	}

	printk("touch_raw: streaming while PENIRQ asserted\n");

	while (true) {
		k_msleep(10);

		if (gpio_pin_get_dt(&penirq) != 1) {
			if (touching) {
				printk("raw release\n");
				touching = false;
			}
			continue;
		}

		if (spi_transceive_dt(&bus, &txs, &rxs) != 0) {
			continue;
		}

		const uint16_t z1 = conv(rx, 1);
		const uint16_t z2 = conv(rx, 3);

		if (!touching) {
			printk("raw press\n");
			touching = true;
		}

		printk("raw %u x %u y %u z1 %u z2 %u z %d\n", k_uptime_get_32(), conv(rx, 5),
		       conv(rx, 7), z1, z2, z1 + 4096 - z2);
	}
}

K_THREAD_DEFINE(touch_raw, 2048, touch_raw_thread, NULL, NULL, NULL, 7, 0, 0);
