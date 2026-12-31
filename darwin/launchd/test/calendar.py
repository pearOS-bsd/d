#!/usr/bin/env python3
# caltime.h against Foundation.  calendar.py record ORACLE: writes calendar.txt with the answers of the built calendar-oracle (on a Mac);
# calendar.py check PROGRAM: compares the answers of test/calendar.c with calendar.txt.
import datetime as dt, os, random, subprocess, sys, zoneinfo

HERE = os.path.dirname(os.path.abspath(__file__))
FILE = os.path.join(HERE, 'calendar.txt')
ZONES = ['UTC', 'America/New_York', 'Europe/Bucharest']

def cases(zone):
    z, r, out = zoneinfo.ZoneInfo(zone), random.Random(zone), []
    def at(*a): return int(dt.datetime(*a, tzinfo=z).timestamp())
    starts = [at(2026, 4, 30, 23, 58, 30), at(2026, 2, 28, 23, 59, 30), at(2026, 1, 31, 12), at(2026, 3, 8, 1, 40), at(2026, 3, 29, 2, 10),
              at(2026, 10, 25, 2, 40), at(2026, 11, 1, 0, 30), at(2026, 12, 31, 23, 59, 59), at(2028, 2, 28, 12)]
    for _ in range(600):
        v = [r.choice([-1, -1, x]) for x in (r.choice([0, 1, 30, 59]), r.choice([0, 2, 3, 4, 23]), r.choice([1, 8, 15, 29, 30, 31]),
             r.choice([1, 2, 3, 4, 10, 11, 12]), r.choice([0, 1, 6, 7]))]
        t = r.choice(starts) if r.random() < 0.7 else at(2026, 1, 1) + r.randrange(2 * 31536000)
        out.append(tuple(v) + (t,))
    out += [(60, 24, 32, 13, 8, starts[0])]
    return out

def run(program, zone, rows):
    text = ''.join('%d %d %d %d %d %d\n' % c for c in rows)
    p = subprocess.run([program], input=text, capture_output=True, text=True, env=dict(os.environ, TZ=zone), check=True)
    return [int(x) for x in p.stdout.split()]

if sys.argv[1] == 'record':
    with open(FILE, 'w') as f:
        for zone in ZONES:
            rows = cases(zone)
            for c, n in zip(rows, run(sys.argv[2], zone, rows)):
                f.write('%s %d %d %d %d %d %d %d\n' % ((zone,) + c + (n,)))
else:
    bad = total = 0
    lines = [l.split() for l in open(FILE)]
    for zone in ZONES:
        rows = [tuple(map(int, l[1:])) for l in lines if l[0] == zone]
        for c, got in zip(rows, run(sys.argv[2], zone, [c[:6] for c in rows])):
            total += 1
            if got != c[6]:
                bad += 1
                if bad <= 15:
                    z = zoneinfo.ZoneInfo(zone)
                    f = lambda x: dt.datetime.fromtimestamp(x, z).strftime('%a %F %T %Z')
                    print('FAIL %s min=%d hour=%d day=%d month=%d weekday=%d from %s: %s, Foundation %s' % ((zone,) + c[:5] + (f(c[5]), f(got), f(c[6]))))
    print('calendar: %d of %d as Foundation' % (total - bad, total))
    sys.exit(bad != 0)
