# launchd as process 1: a static program of the base system (no Mach-O, no cache disk)
CFLAGS?= -O2 -Wall -Wextra

launchd: pid1.c plist.c plist.h ../caltime.h
	$(CC) $(CFLAGS) -static -o launchd pid1.c plist.c -lbsdxml -lutil

clean:
	rm -f launchd
