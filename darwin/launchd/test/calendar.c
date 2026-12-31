/*
 * caltime.h by itself: "minute hour day month weekday now" lines in, the next time out, as test/calendar-oracle.m does with Foundation.
 * License: BSD-2-Clause.
 */
#define _DEFAULT_SOURCE
#include <stdio.h>
#include <time.h>

#include "../caltime.h"

int
main(void)
{
	static const char *keys[] = { "Minute", "Hour", "Day", "Month", "Weekday" };
	struct cal_when w;
	long v[5], now;

	while (scanf("%ld %ld %ld %ld %ld %ld", &v[0], &v[1], &v[2], &v[3], &v[4], &now) == 6) {
		cal_init(&w);
		for (int i = 0; i < 5; i++)
			cal_set(&w, keys[i], v[i]);
		printf("%ld\n", (long)cal_next(&w, now));
	}
	return (0);
}
