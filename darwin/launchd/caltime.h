/*
 * @APPLE_APACHE_LICENSE_HEADER_START@
 *
 * Copyright (c) 2005-2013 Apple Inc. All rights reserved.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *
 * @APPLE_APACHE_LICENSE_HEADER_END@
 */
/*
 * StartCalendarInterval: the next time an entry names.  From launchd-842 (upstream/launchd-842/core.c: cronemu*, calendarinterval_setalarm,
 * calendarinterval_new_from_obj_dict_walk).
 * Modified for pearOS: taken out of core.c into a header without system includes, so that both launchds use it (pid1/ is a FreeBSD program, launchd.c
 * a Mach-O program without headers).  The includer declares time_t, struct tm, localtime_r and mktime.
 */
#ifndef PEAR_CALTIME_H
#define PEAR_CALTIME_H

/* one dictionary of StartCalendarInterval; -1: every one.  mon is 0-11 */
struct cal_when { int min, hour, mday, wday, mon; };

static void
cal_init(struct cal_when *w)
{
	w->min = w->hour = w->mday = w->wday = w->mon = -1;
}

static int
cal_is(const char *a, const char *b)	/* without case, as launchd compares the keys */
{
	while (*a && (*a | 32) == (*b | 32))
		a++, b++;
	return (*a == 0 && *b == 0);
}

/* puts one key of the dictionary into w; -1: the value is out of range, the whole entry is left out.  A negative value or an unknown key is ignored */
static int
cal_set(struct cal_when *w, const char *key, long val)
{
	if (val < 0)
		return (0);
	if (cal_is(key, "Minute")) {
		if (val > 59) return (-1);
		w->min = (int)val;
	} else if (cal_is(key, "Hour")) {
		if (val > 23) return (-1);
		w->hour = (int)val;
	} else if (cal_is(key, "Day")) {
		if (val < 1 || val > 31) return (-1);
		w->mday = (int)val;
	} else if (cal_is(key, "Weekday")) {
		if (val > 7) return (-1);
		w->wday = (int)val;
	} else if (cal_is(key, "Month")) {
		if (val > 12) return (-1);
		w->mon = (int)val - 1;		/* cron compatibility */
	}
	return (0);
}

static int
cronemu_min(struct tm *wtm, int min)
{
	if (min == -1)
		return (1);
	if (min < wtm->tm_min)
		return (0);
	if (min > wtm->tm_min)
		wtm->tm_min = min;
	return (1);
}

static int
cronemu_hour(struct tm *wtm, int hour, int min)
{
	if (hour == -1) {
		struct tm workingtm = *wtm;
		int carrytest;

		while (!cronemu_min(&workingtm, min)) {
			workingtm.tm_hour++;
			workingtm.tm_min = 0;
			carrytest = workingtm.tm_hour;
			mktime(&workingtm);
			if (carrytest != workingtm.tm_hour)
				return (0);
		}
		*wtm = workingtm;
		return (1);
	}
	if (hour < wtm->tm_hour)
		return (0);
	if (hour > wtm->tm_hour) {
		wtm->tm_hour = hour;
		wtm->tm_min = 0;
	}
	return (cronemu_min(wtm, min));
}

static int
cronemu_mday(struct tm *wtm, int mday, int hour, int min)
{
	if (mday == -1) {
		struct tm workingtm = *wtm;
		int carrytest;

		while (!cronemu_hour(&workingtm, hour, min)) {
			workingtm.tm_mday++;
			workingtm.tm_hour = 0;
			workingtm.tm_min = 0;
			carrytest = workingtm.tm_mday;
			mktime(&workingtm);
			if (carrytest != workingtm.tm_mday)
				return (0);
		}
		*wtm = workingtm;
		return (1);
	}
	if (mday < wtm->tm_mday)
		return (0);
	if (mday > wtm->tm_mday) {
		wtm->tm_mday = mday;
		wtm->tm_hour = 0;
		wtm->tm_min = 0;
	}
	return (cronemu_hour(wtm, hour, min));
}

static int
cronemu_mon(struct tm *wtm, int mon, int mday, int hour, int min)
{
	if (mon == -1) {
		struct tm workingtm = *wtm;
		int carrytest;

		while (!cronemu_mday(&workingtm, mday, hour, min)) {
			workingtm.tm_mon++;
			workingtm.tm_mday = 1;
			workingtm.tm_hour = 0;
			workingtm.tm_min = 0;
			carrytest = workingtm.tm_mon;
			mktime(&workingtm);
			if (carrytest != workingtm.tm_mon)
				return (0);
		}
		*wtm = workingtm;
		return (1);
	}
	if (mon < wtm->tm_mon)
		return (0);
	if (mon > wtm->tm_mon) {
		wtm->tm_mon = mon;
		wtm->tm_mday = 1;
		wtm->tm_hour = 0;
		wtm->tm_min = 0;
	}
	return (cronemu_mday(wtm, mday, hour, min));
}

static void
cal_start(struct tm *tm, time_t now)	/* the minute after now */
{
	localtime_r(&now, tm);
	tm->tm_isdst = -1;
	tm->tm_sec = 0;
	tm->tm_min++;
}

static time_t
cronemu(const struct cal_when *w, time_t now)
{
	struct tm tm;

	cal_start(&tm, now);
	while (!cronemu_mon(&tm, w->mon, w->mday, w->hour, w->min)) {
		tm.tm_year++;
		tm.tm_mon = 0;
		tm.tm_mday = 1;
		tm.tm_hour = 0;
		tm.tm_min = 0;
		mktime(&tm);
	}
	return (mktime(&tm));
}

static time_t
cronemu_wday(int wday, int hour, int min, time_t now)
{
	struct tm tm;

	cal_start(&tm, now);
	mktime(&tm);
	if (wday == 7)
		wday = 0;
	while (!(tm.tm_wday == wday && cronemu_hour(&tm, hour, min))) {
		tm.tm_mday++;
		tm.tm_hour = 0;
		tm.tm_min = 0;
		mktime(&tm);
	}
	return (mktime(&tm));
}

/* the next time after now.  With Weekday and Day the earlier of the two; with Weekday alone, Month is not looked at */
static time_t
cal_next(const struct cal_when *w, time_t now)
{
	time_t later = cronemu(w, now), other;

	if (w->wday != -1) {
		other = cronemu_wday(w->wday, w->hour, w->min, now);
		if (w->mday == -1 || other < later)
			later = other;
	}
	return (later);
}

#endif
