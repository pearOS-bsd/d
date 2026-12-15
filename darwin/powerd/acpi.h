/* BSD-2-Clause */
#include "model.h"
int acpi_read(struct raw_battery *b, int max, int *ac);	/* the number of batteries; *ac: on external power */
extern int acpi_units;					/* what ACPIIO_BATT_GET_UNITS answered, -1 before or without an answer */
extern int acpi_errno;					/* and its errno (ENXIO: no battery device) */
