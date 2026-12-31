/*
 * StartCalendarInterval: the next time one of its dictionaries names.  License: BSD-2-Clause.
 *
 * What macOS does, not what launchd.plist(5) says: launchd hands the dictionary to the UserEventAgent plug-in com.apple.cts, which makes NSDateComponents of
 * it and asks -[NSCalendar nextDateAfterDate:matchingComponents:options:NSCalendarMatchNextTime] (read in the plug-in of macOS 27.0; the rules below were
 * then compared with Foundation itself, test/calendar-oracle.m, docs development/LAUNCHD-PID1.md):
 *  - a unit finer than the coarsest one given, and not given, is its minimum: {Hour 3} is 03:00 once a day, {Day 15, Minute 30} is 00:30 on the 15th;
 *    a unit coarser than all the given ones means every one; an empty dictionary is every minute;
 *  - Weekday (0 or 7: Sunday) removes Day and Month; with a Minute, the Hour stays free ({Weekday 1, Minute 30}: every hour of Monday);
 *  - Day and Month that no year has (31 April; 29 February too) are both removed;
 *  - no Month, and a month without the Day: 00:00 of the 1st of the month after it;
 *  - a time that the clock skips: the first moment after the gap when the hour is fixed; a repeated time runs twice only when the hour is not fixed;
 *  - a value out of range, or not a number, is left out (not the whole dictionary).
 * The includer declares time_t, struct tm, localtime_r and mktime (launchd.c has no headers).
 */
#ifndef PEAR_CALTIME_H
#define PEAR_CALTIME_H

/* one dictionary of StartCalendarInterval; -1: not given.  mon is 1-12, wday 0-6 */
struct cal_when { int min, hour, mday, wday, mon; };

static void
cal_init(struct cal_when *w)
{
	w->min = w->hour = w->mday = w->wday = w->mon = -1;
}

static int
cal_is(const char *a, const char *b)	/* the keys are compared with their case, as xpc dictionaries are */
{
	while (*a && *a == *b)
		a++, b++;
	return (*a == *b);
}

/* puts one key with an integer value into w; -1: not a key of the calendar or out of range, w is as it was */
static int
cal_set(struct cal_when *w, const char *key, long val)
{
	if (cal_is(key, "Minute") && val >= 0 && val <= 59)
		w->min = (int)val;
	else if (cal_is(key, "Hour") && val >= 0 && val <= 23)
		w->hour = (int)val;
	else if (cal_is(key, "Day") && val >= 1 && val <= 31)
		w->mday = (int)val;
	else if (cal_is(key, "Month") && val >= 1 && val <= 12)
		w->mon = (int)val;
	else if (cal_is(key, "Weekday") && val >= 0 && val <= 7)
		w->wday = (int)val % 7;
	else
		return (-1);
	return (0);
}

static int
cal_month_days(int mon, int year)	/* mon 0-11, year as tm_year */
{
	static const char days[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
	int y = year + 1900;

	return (days[mon] + (mon == 1 && y % 4 == 0 && (y % 100 != 0 || y % 400 == 0)));
}

/* the dictionary as it is matched: what the calendar does to the components */
static struct cal_when
cal_effective(struct cal_when w)
{
	int coarsest, in_min = w.min;

	if (w.mon != -1 && w.mday > cal_month_days(w.mon - 1, 101))	/* 2001: no leap year */
		w.mday = w.mon = -1;
	if (w.wday != -1)
		w.mday = w.mon = -1;
	coarsest = w.mon != -1 ? 3 : w.mday != -1 || w.wday != -1 ? 2 : w.hour != -1 ? 1 : 0;
	if (coarsest >= 1 && w.min == -1)
		w.min = 0;
	if (coarsest >= 2 && w.hour == -1 && (w.wday == -1 || in_min == -1))
		w.hour = 0;
	if (coarsest >= 3 && w.mday == -1 && w.wday == -1)
		w.mday = 1;
	return (w);
}

/* the moment of a wall time with the given isdst; 0 when the clock of that day does not show it so */
static time_t
cal_at(const struct tm *day, int hour, int min, int isdst)
{
	struct tm tm = *day, back;
	time_t t;

	tm.tm_hour = hour;
	tm.tm_min = min;
	tm.tm_sec = 0;
	tm.tm_isdst = isdst;
	if ((t = mktime(&tm)) == -1)
		return (0);
	localtime_r(&t, &back);
	return (back.tm_hour == hour && back.tm_min == min && back.tm_mday == day->tm_mday ? t : 0);
}

static void
cal_best(time_t t, time_t now, time_t *best)
{
	if (t > now && (*best == 0 || t < *best))
		*best = t;
}

/* the next time after now, 0 if there is none */
static time_t
cal_next(const struct cal_when *in, time_t now)
{
	struct cal_when w = cal_effective(*in);
	struct tm today, day;
	int i, h, m, missed;
	time_t best = 0;

	localtime_r(&now, &today);
	for (i = 0; i < 366 * 9 && best == 0; i++) {
		day = today;
		day.tm_mday += i;
		day.tm_hour = 12;
		day.tm_min = day.tm_sec = 0;
		day.tm_isdst = -1;
		mktime(&day);
		if (w.mon != -1 && day.tm_mon + 1 != w.mon)
			continue;
		if (w.wday != -1 && day.tm_wday != w.wday)
			continue;
		missed = 0;
		if (w.mday != -1 && day.tm_mday != w.mday) {
			/* the 1st of a month, when the month before has no such day */
			missed = w.mon == -1 && day.tm_mday == 1 && w.mday > cal_month_days((day.tm_mon + 11) % 12, day.tm_mon == 0 ? day.tm_year - 1 : day.tm_year);
			if (!missed)
				continue;
		}
		if (missed) {
			cal_best(cal_at(&day, 0, 0, -1), now, &best);
			continue;
		}
		for (h = i == 0 ? today.tm_hour : 0; h < 24 && best == 0; h++) {	/* a later hour is never earlier */
			if (w.hour != -1 && h != w.hour)
				continue;
			for (m = 0; m < 60; m++) {
				time_t a, b;

				if (w.min != -1 && m != w.min)
					continue;
				a = cal_at(&day, h, m, 0);
				b = cal_at(&day, h, m, 1);
				if (a == 0 && b == 0) {		/* skipped by the clock */
					if (w.hour != -1)
						cal_best(cal_at(&day, h + 1, 0, -1), now, &best);
				} else if (w.hour != -1) {	/* once: the first of the two */
					cal_best(a != 0 && (b == 0 || a < b) ? a : b, now, &best);
				} else {
					cal_best(a, now, &best);
					cal_best(b, now, &best);
				}
			}
		}
	}
	return (best);
}

#endif
