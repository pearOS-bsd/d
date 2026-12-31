// What com.apple.cts of macOS does with a StartCalendarInterval dictionary, asked of Foundation itself: the reference for ../caltime.h (test/calendar.py).
// Read in the plug-in: -[CTSCalendarInterval initWithToken:andEvent:], parseComponent:inEvent:, setEveryMinuteIfNothingElseSet, resetFireDate.
// stdin: "minute hour day month weekday now" (-1: absent); stdout: the next time, seconds since 1970
#import <Foundation/Foundation.h>
int main(void) { @autoreleasepool {
  int mi, h, d, mo, wd; long now;
  NSCalendar *cal = [NSCalendar calendarWithIdentifier:NSCalendarIdentifierGregorian];
  while (scanf("%d %d %d %d %d %ld", &mi, &h, &d, &mo, &wd, &now) == 6) {
    NSDateComponents *c = [NSDateComponents new]; c.calendar = cal;
    int v[5] = {mi, h, d, mo, wd}; NSCalendarUnit u[5] = {NSCalendarUnitMinute, NSCalendarUnitHour, NSCalendarUnitDay, NSCalendarUnitMonth, NSCalendarUnitWeekday};
    int lo[5] = {0, 0, 1, 1, 0}, hi[5] = {59, 23, 31, 12, 7};
    for (int i = 0; i < 5; i++) {
      if (v[i] < lo[i] || v[i] > hi[i]) continue;
      long val = v[i];
      if (u[i] == NSCalendarUnitWeekday) { c.day = NSDateComponentUndefined; c.month = NSDateComponentUndefined; val = val % 7 + 1; }
      [c setValue:val forComponent:u[i]];
      if (!c.isValidDate && c.month != NSDateComponentUndefined) { c.day = NSDateComponentUndefined; c.month = NSDateComponentUndefined; }
    }
    if (c.minute == NSDateComponentUndefined && c.hour == NSDateComponentUndefined && c.day == NSDateComponentUndefined && c.month == NSDateComponentUndefined && c.weekday == NSDateComponentUndefined) c.second = 0;
    NSDate *n = [cal nextDateAfterDate:[NSDate dateWithTimeIntervalSince1970:now] matchingComponents:c options:NSCalendarMatchNextTime];
    printf("%ld\n", n ? (long)n.timeIntervalSince1970 : 0L);
  } } return 0; }
