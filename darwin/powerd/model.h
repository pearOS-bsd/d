/* What powerd publishes for a battery, computed from the raw ACPI values.  Pure C (tested on any host: test/model_test.c).
 * The rules are those of Apple's powerd (apple-oss-distributions/PowerManagement, pmconfigd/BatteryTimeRemaining.m).  BSD-2-Clause. */
#ifndef PEAR_POWERD_MODEL_H
#define PEAR_POWERD_MODEL_H
#include <stdint.h>

#define ACPI_UNKNOWN		0xffffffffu
#define ST_DISCHARGING		1u		/* ACPI_BATT_STAT_* of <dev/acpica/acpiio.h> */
#define ST_CHARGING		2u
#define ST_CRITICAL		4u
#define ST_NOT_PRESENT		7u

struct raw_battery {
	uint32_t units;				/* 0: mWh / mW, 1: mAh / mA */
	uint32_t design, full, dvolt;		/* design capacity, last full capacity, design voltage (mV) */
	uint32_t state, rate, cap, volt;
	char serial[33];
};

struct battery {
	int present, charging, charged, finishing, critical;
	int percent;				/* 0..100 */
	int to_empty, to_full;			/* minutes, -1 unknown, 0 when it does not apply */
	int current_ma;				/* negative while discharging */
	int voltage_mv;
};

/* the bits of the state of com.apple.system.powersources.timeremaining and .percent (IOPowerSourcesPrivate.h) */
#define PS_EXTERNAL		(1ull << 16)
#define PS_CHARGING		(1ull << 17)
#define PS_UNKNOWN		(1ull << 18)
#define PS_VALID		(1ull << 19)
#define PS_FULL			(1ull << 21)
#define PS_BATT_SUPPORT		(1ull << 22)
#define PS_CRITICAL		(1ull << 24)
#define PS_ACTIVE_SHIFT		56		/* 1 AC, 2 battery */

static inline void
battery_compute(const struct raw_battery *r, int ac, struct battery *b)
{
	uint32_t full = r->full && r->full != ACPI_UNKNOWN ? r->full : r->design;
	int known_cap = r->cap != ACPI_UNKNOWN && full && full != ACPI_UNKNOWN;
	int known_rate = r->rate != ACPI_UNKNOWN && r->rate != 0;

	b->present = (r->state & ST_NOT_PRESENT) != ST_NOT_PRESENT;
	b->percent = 0;
	if (b->present && known_cap) {
		uint64_t p = ((uint64_t)r->cap * 100 + full / 2) / full;
		b->percent = p > 100 ? 100 : (int)p;
	}
	b->charging = b->present && (r->state & ST_CHARGING) && !(r->state & ST_DISCHARGING);
	b->finishing = b->charging && b->percent >= 99;
	b->charged = b->present && ac && !b->charging && b->percent >= 95;
	if (b->charging && b->percent == 100)
		b->percent = 99;		/* as Apple's powerd: 100 is "charged" */
	b->critical = b->present && (r->state & ST_CRITICAL) != 0;
	b->to_empty = b->to_full = 0;
	if (b->charging)
		b->to_full = known_rate && known_cap ? (int)((uint64_t)(full > r->cap ? full - r->cap : 0) * 60 / r->rate) : -1;
	else if (b->present && !ac)
		b->to_empty = known_rate && known_cap ? (int)((uint64_t)r->cap * 60 / r->rate) : -1;
	b->voltage_mv = r->volt == ACPI_UNKNOWN ? 0 : (int)r->volt;
	b->current_ma = 0;
	if (known_rate) {
		uint32_t mv = b->voltage_mv ? (uint32_t)b->voltage_mv : r->dvolt;
		int64_t ma = r->units == 1 ? r->rate : mv && mv != ACPI_UNKNOWN ? (int64_t)r->rate * 1000 / mv : 0;
		b->current_ma = (int)((r->state & ST_DISCHARGING) ? -ma : ma);
	}
}

/* state of the notification "timeremaining" */
static inline uint64_t
ps_remaining_bits(const struct battery *b, int n, int ac)
{
	uint64_t v = PS_VALID;
	int t = n ? (b->charging ? b->to_full : b->to_empty) : 0;

	if (ac)
		v |= PS_EXTERNAL;
	if (n && b->charging)
		v |= PS_CHARGING;
	if (t < 0)
		v |= PS_UNKNOWN;
	else
		v |= (uint64_t)(t > 0xffff ? 0xffff : t);
	if (n)
		v |= PS_BATT_SUPPORT;
	return v | (uint64_t)(ac || !n ? 1 : 2) << PS_ACTIVE_SHIFT;
}

/* state of the notification "percent" */
static inline uint64_t
ps_percent_bits(const struct battery *b, int n, int ac)
{
	uint64_t v = PS_VALID;

	if (ac)
		v |= PS_EXTERNAL;
	if (n)
		v |= (uint64_t)b->percent | (b->charging ? PS_CHARGING : 0) | (b->charged ? PS_FULL : 0) | (b->critical ? PS_CRITICAL : 0);
	return v;
}
#endif
