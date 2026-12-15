/* cc -Wall -o model_test test/model_test.c && ./model_test   (BSD-2-Clause) */
#include <stdio.h>
#include "../model.h"

static int fails;
#define IS(a, b) do { long long x = (long long)(a), y = (long long)(b); if (x != y) { printf("FAIL line %d: %s = %lld, not %lld\n", __LINE__, #a, x, y); fails++; } } while (0)

int
main(void)
{
	struct raw_battery r = { .units = 0, .design = 50000, .full = 40000, .dvolt = 11100, .state = ST_DISCHARGING, .rate = 10000, .cap = 20000, .volt = 11000 };
	struct battery b;

	battery_compute(&r, 0, &b);
	IS(b.percent, 50); IS(b.to_empty, 120); IS(b.to_full, 0); IS(b.charging, 0); IS(b.current_ma, -909); IS(b.present, 1);
	IS(ps_remaining_bits(&b, 1, 0), PS_VALID | PS_BATT_SUPPORT | 120 | 2ull << 56);
	IS(ps_percent_bits(&b, 1, 0), PS_VALID | 50);

	r.state = ST_CHARGING;
	battery_compute(&r, 1, &b);
	IS(b.charging, 1); IS(b.to_full, 120); IS(b.to_empty, 0); IS(b.current_ma, 909);
	IS(ps_remaining_bits(&b, 1, 1), PS_VALID | PS_EXTERNAL | PS_CHARGING | PS_BATT_SUPPORT | 120 | 1ull << 56);

	r.cap = 40000;			/* charging and full: 99 %, finishing */
	battery_compute(&r, 1, &b);
	IS(b.percent, 99); IS(b.finishing, 1); IS(b.charged, 0);

	r.state = 0; r.rate = 0;	/* on AC, not charging, full */
	battery_compute(&r, 1, &b);
	IS(b.percent, 100); IS(b.charged, 1); IS(b.to_empty, 0); IS(b.to_full, 0);

	r.state = ST_DISCHARGING; r.rate = ACPI_UNKNOWN; r.cap = 4000;
	battery_compute(&r, 0, &b);
	IS(b.percent, 10); IS(b.to_empty, -1); IS(b.current_ma, 0);
	IS(ps_remaining_bits(&b, 1, 0) & PS_UNKNOWN, PS_UNKNOWN);

	r.state = ST_NOT_PRESENT;
	battery_compute(&r, 1, &b);
	IS(b.present, 0); IS(b.percent, 0);

	IS(ps_remaining_bits(&b, 0, 1), PS_VALID | PS_EXTERNAL | 1ull << 56);	/* a desktop */
	printf(fails ? "%d failures\n" : "model: all passed\n", fails);
	return fails != 0;
}
