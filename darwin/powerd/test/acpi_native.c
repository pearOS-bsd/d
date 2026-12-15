/* The ACPI reader of powerd built as a FreeBSD program, against the battery of the machine (or an ACPI table given to QEMU, test/battery.asl):
 *   cc -o acpi_native test/acpi_native.c acpi.c && sudo ./acpi_native      BSD-2-Clause */
#include <stdio.h>
#include "../acpi.h"

int
main(void)
{
	struct raw_battery r[4];
	struct battery b;
	int ac = -1, n = acpi_read(r, 4, &ac);

	printf("batteries %d ac %d units %d errno %d\n", n, ac, acpi_units, acpi_errno);
	for (int i = 0; i < n; i++) {
		battery_compute(&r[i], ac, &b);
		printf("battery %d: %d%% charging %d, to empty %d min, to full %d min, %d mA, %d mV, serial %s\n",
		    i, b.percent, b.charging, b.to_empty, b.to_full, b.current_ma, b.voltage_mv, r[i].serial);
	}
	return (n < 0);
}
