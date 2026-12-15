# powerd

The power daemon of pearOS.  It serves `com.apple.PowerManagement.control` with the MIG messages of Apple's `powerd` (subsystem `powermanagement` 73000, `powermanagement.defs` of apple-oss-distributions/IOKitUser) and keeps the `notify(3)` keys of the power sources, so that the **real `IOKit.framework`** of the user's Mac (in the dyld shared cache) and **Apple's `pmset`** see the battery of the machine.  The hardware is FreeBSD's ACPI (`/dev/acpi`, `acpiio.h`; opened for writing, without that every ioctl of it answers `EPERM`).

It is written for pearOS (BSD-2-Clause).  Apple's own powerd (apple-oss-distributions/PowerManagement, APSL 2.0) was read for the protocol, the keys and the arithmetic; it is not built here: it sits on the kernel's `IOPMrootDomain`, `AppleSmartBattery` and many private libraries.

## Served
| routine (73000 +) | client calls |
|---|---|
| 22 `io_ps_copy_powersources_info` | `IOPSCopyPowerSourcesInfo`, `IOPSCopyPowerSourcesList`, `IOPSGetPowerSourceDescription`, `pmset -g batt` / `-g ps` |
| 7, 8, 9 assertion create / set properties / retain, release | `IOPMAssertionCreate*`, `IOPMAssertionRelease` (`caffeinate`, video players) |
| 10 `io_pm_assertion_copy_details` | `IOPMCopyAssertionsByProcess`, `IOPMCopyAssertionsStatus` |

Notifications: `com.apple.system.powersources` and `.timeremaining`, `.percent`, `.source`, `.attach` with the state words of `IOPowerSourcesPrivate.h` (they answer `IOPSGetTimeRemainingEstimate`, `IOPSGetProvidingPowerSourceType`, `IOPSNotificationCreateRunLoopSource`).  The hardware is polled every 5 seconds (no devd events yet).

## Not done
* No idle sleep on pearOS yet: assertions are kept and reported, they do not stop or start anything.
* `com.apple.iokit.powerdxpc` (adapter details), `com.apple.powerd.lowpowermode`, power events (`pmset schedule`, wake timers), UPS and accessory sources, settings (`pmset -a ...`), sleep/wake notifications (`IORegisterForSystemPower`).

## Build, test
    sh build.sh OUT                                   # FreeBSD VM: llvm21.  OUT/powerd, OUT/pstest (a client of the real IOKit)
    cc -Wall -o model_test test/model_test.c && ./model_test    # the arithmetic, any host

A machine with no battery (a VM): `PEAR_POWERD_FAKE=FILE` makes powerd read the values from a file instead of ACPI, again at every poll:

    batteries=1
    acline=0        # 1 on external power
    state=1         # ACPI_BATT_STAT: 1 discharging, 2 charging
    full=45000
    cap=22500
    rate=10000

`test/run.sh` starts a private Mach launchd with `notifyd`, `powerd` and one client, and kills only those.

## Verified (FreeBSD VM, 2026-12-15, macOS 26 frameworks in the shared cache)
* `pstest` and Apple's `pmset -g batt` against this powerd with the fake file: `-InternalBattery-0 (id=65536) 50%; discharging; 2:15 remaining present: true`; a change of the file reaches the run loop source (AC, charging, 80 %).
* Assertion create, list by process, status, release.
* Without the fake file, lab VM (no battery): `ACPIIO_BATT_GET_UNITS` gives `ENXIO`, 0 batteries, `Now drawing from 'AC Power'`.
* Real ACPI path, a FreeBSD 14.5 QEMU machine with the ACPI battery of `test/battery.asl`: Apple's `pmset -g batt` prints `80%; discharging; 3:12 remaining`, the same as `acpiconf -i 0`; `pstest` reads -1200 mA and 192 minutes through the real `IOKit.framework`.  `test/acpi_native.c` checks the reader alone, as a FreeBSD program.

**Not verified:** a physical battery: the ACPI values of real firmware, mWh batteries, charging on real hardware, two batteries, the AC adapter changing; the Control Center's battery item with this powerd; `pmset -g assertions` (on the lab VM it segfaults before it prints anything or asks powerd; probably its date header, the ICU data directory there being empty, not proven).
