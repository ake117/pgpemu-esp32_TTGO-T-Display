#include <math.h>
#include <stdint.h>
#include <stdio.h>

#include "pgp_battery.h"

#ifndef ESP_PLATFORM

static int g_checks_run = 0;
static int g_checks_failed = 0;

#define CHECK_EQ_U8(actual, expected) do { \
	uint8_t _a = (actual); \
	uint8_t _e = (expected); \
	g_checks_run++; \
	if (_a != _e) { \
		g_checks_failed++; \
		fprintf(stderr, "FAIL %s:%d: %s == %u (expected %u)\n", \
		        __FILE__, __LINE__, #actual, (unsigned)_a, (unsigned)_e); \
	} \
} while (0)

#define CHECK(expr) do { \
	g_checks_run++; \
	if (!(expr)) { \
		g_checks_failed++; \
		fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
	} \
} while (0)

/*
 * Contract for 1S LiPo piecewise-linear discharge curve in
 * pgp_battery_voltage_to_percent(float voltage):
 *
 * Anchor points (voltage -> percent):
 *   <= 3.30 V ->   0%
 *      3.50 V ->   5%
 *      3.60 V ->  10%
 *      3.70 V ->  20%
 *      3.75 V ->  30%
 *      3.80 V ->  45%
 *      3.85 V ->  60%
 *      3.90 V ->  70%
 *      3.95 V ->  80%
 *      4.00 V ->  85%
 *      4.10 V ->  93%
 *   >= 4.20 V -> 100%
 *
 * Values between adjacent anchors are linearly interpolated and rounded
 * to the nearest integer (half-up). Non-finite values: NaN and -INFINITY
 * return 0; +INFINITY returns 100.
 */
int main(void)
{
	/* Defensive bounds and non-finite inputs */
	CHECK_EQ_U8(pgp_battery_voltage_to_percent(NAN), 0);
	CHECK_EQ_U8(pgp_battery_voltage_to_percent(-INFINITY), 0);
	CHECK_EQ_U8(pgp_battery_voltage_to_percent(INFINITY), 100);
	CHECK_EQ_U8(pgp_battery_voltage_to_percent(-1.0f), 0);
	CHECK_EQ_U8(pgp_battery_voltage_to_percent(0.0f), 0);
	CHECK_EQ_U8(pgp_battery_voltage_to_percent(3.29f), 0);
	CHECK_EQ_U8(pgp_battery_voltage_to_percent(4.50f), 100);

	/* Exact LiPo anchor points */
	CHECK_EQ_U8(pgp_battery_voltage_to_percent(3.30f), 0);
	CHECK_EQ_U8(pgp_battery_voltage_to_percent(3.50f), 5);
	CHECK_EQ_U8(pgp_battery_voltage_to_percent(3.60f), 10);
	CHECK_EQ_U8(pgp_battery_voltage_to_percent(3.70f), 20);
	CHECK_EQ_U8(pgp_battery_voltage_to_percent(3.75f), 30);
	CHECK_EQ_U8(pgp_battery_voltage_to_percent(3.80f), 45);
	CHECK_EQ_U8(pgp_battery_voltage_to_percent(3.85f), 60);
	CHECK_EQ_U8(pgp_battery_voltage_to_percent(3.90f), 70);
	CHECK_EQ_U8(pgp_battery_voltage_to_percent(3.95f), 80);
	CHECK_EQ_U8(pgp_battery_voltage_to_percent(4.00f), 85);
	CHECK_EQ_U8(pgp_battery_voltage_to_percent(4.10f), 93);
	CHECK_EQ_U8(pgp_battery_voltage_to_percent(4.20f), 100);

	/* Midpoint linear interpolation (nearest integer, half-up) */
	CHECK_EQ_U8(pgp_battery_voltage_to_percent(3.65f), 15);
	CHECK_EQ_U8(pgp_battery_voltage_to_percent(3.825f), 53);
	CHECK_EQ_U8(pgp_battery_voltage_to_percent(4.05f), 89);
	CHECK_EQ_U8(pgp_battery_voltage_to_percent(4.15f), 97);

	/* Monotonicity and range invariant across 3.20 V .. 4.30 V */
	int monotonic = 1;
	int in_range = 1;
	uint8_t prev = 0;
	for (int mv = 3200; mv <= 4300; mv += 10) {
		uint8_t cur = pgp_battery_voltage_to_percent((float)mv / 1000.0f);
		if (cur > 100) {
			in_range = 0;
		}
		if (cur < prev) {
			monotonic = 0;
		}
		prev = cur;
	}
	CHECK(in_range);
	CHECK(monotonic);

	printf("%d checks, %d failed\n", g_checks_run, g_checks_failed);
	return g_checks_failed ? 1 : 0;
}

#endif /* !ESP_PLATFORM */
