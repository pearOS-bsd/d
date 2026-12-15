/* The batteries and the AC adapter of FreeBSD: the ioctls of /dev/acpi (<dev/acpica/acpiio.h>; darwinator hands them to the FreeBSD kernel as they are).
 * PEAR_POWERD_FAKE=FILE replaces the hardware with the values of a file, to test on a machine with no battery (README.md).  BSD-2-Clause. */
#include "mac.h"
#include "acpi.h"

/* struct acpi_bif and struct acpi_bst, and their ioctls: the _v1 forms, whose argument is the union of the size of struct acpi_bif */
struct bif { u32 units, dcap, lfcap, btech, dvol, wcap, lcap, gra1, gra2; char model[32], serial[32], type[32], oem[32]; };
union arg { int unit; struct bif bif; struct { u32 state, rate, cap, volt; } bst; };
#define IOC(dir, g, n, len)	((unsigned long)(dir) | ((unsigned long)((len) & 0x1fff) << 16) | ((g) << 8) | (n))
#define BATT_GET_UNITS		IOC(0x40000000, 'B', 0x01, sizeof(int))
#define BATT_GET_BIF		IOC(0xc0000000, 'B', 0x10, sizeof(union arg))
#define BATT_GET_BST		IOC(0xc0000000, 'B', 0x11, sizeof(union arg))
#define ACAD_GET_STATUS		IOC(0x40000000, 'A', 1, sizeof(int))
_Static_assert(sizeof(union arg) == 164, "the size of union acpi_battery_ioctl_arg_v1");

int acpi_units = -1, acpi_errno;

static unsigned long
value(const char *text, const char *key, unsigned long def)
{
	unsigned long n = strlen(key);
	const char *p = text;

	while (p && *p) {
		if (!strncmp(p, key, n) && p[n] == '=')
			return (strtoul(p + n + 1, 0, 0));
		p = strchr(p, '\n');
		p = p ? p + 1 : 0;
	}
	return (def);
}

static int
fake(const char *path, struct raw_battery *b, int max, int *ac)
{
	char text[1024];
	long n;
	int fd = open(path, 0), count;

	*ac = 1;
	if (fd < 0)
		return (0);
	n = read(fd, text, sizeof(text) - 1);
	close(fd);
	text[n > 0 ? n : 0] = 0;
	*ac = (int)value(text, "acline", 1);
	count = (int)value(text, "batteries", 0);
	if (count > max)
		count = max;
	for (int i = 0; i < count; i++) {
		memset(&b[i], 0, sizeof(b[i]));
		b[i].units = (u32)value(text, "units", 0);
		b[i].design = (u32)value(text, "design", 50000);
		b[i].full = (u32)value(text, "full", 45000);
		b[i].dvolt = (u32)value(text, "dvolt", 11100);
		b[i].state = (u32)value(text, "state", ST_DISCHARGING);
		b[i].rate = (u32)value(text, "rate", 10000);
		b[i].cap = (u32)value(text, "cap", 22500);
		b[i].volt = (u32)value(text, "volt", 11400);
		snprintf(b[i].serial, sizeof(b[i].serial), "FAKE%d", i);
	}
	return (count);
}

int
acpi_read(struct raw_battery *b, int max, int *ac)
{
	const char *f = getenv("PEAR_POWERD_FAKE");
	int fd, units = 0, count = 0, line = 1;

	if (f)
		return (fake(f, b, max, ac));
	*ac = 1;
	if ((fd = open("/dev/acpi", 2 /* O_RDWR: acpiioctl() of FreeBSD answers EPERM without FWRITE */)) < 0)
		return (0);
	if (ioctl(fd, ACAD_GET_STATUS, &line) == 0)
		*ac = line != 0;
	*__error() = 0;
	if (ioctl(fd, BATT_GET_UNITS, &units) != 0)
		units = 0;
	else
		acpi_units = units;
	acpi_errno = *__error();
	for (int i = 0; i < units && count < max; i++) {
		struct raw_battery *r = &b[count];
		union arg a;

		memset(r, 0, sizeof(*r));
		memset(&a, 0, sizeof(a));
		a.unit = i;
		if (ioctl(fd, BATT_GET_BIF, &a) != 0)
			continue;
		r->units = a.bif.units;
		r->design = a.bif.dcap;
		r->full = a.bif.lfcap;
		r->dvolt = a.bif.dvol;
		memcpy(r->serial, a.bif.serial, 32);
		memset(&a, 0, sizeof(a));
		a.unit = i;
		if (ioctl(fd, BATT_GET_BST, &a) != 0)
			continue;
		r->state = a.bst.state;
		r->rate = a.bst.rate;
		r->cap = a.bst.cap;
		r->volt = a.bst.volt;
		if ((r->state & ST_NOT_PRESENT) != ST_NOT_PRESENT)
			count++;
	}
	close(fd);
	return (count);
}
