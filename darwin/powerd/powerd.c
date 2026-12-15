/* powerd of pearOS: com.apple.PowerManagement.control with the MIG messages of Apple's powerd (subsystem powermanagement 73000, powermanagement.defs of
 * apple-oss-distributions/IOKitUser), and the notify(3) keys of the power sources, so that the real IOKit.framework of the user's Mac answers IOPSCopyPowerSourcesInfo,
 * IOPSGetTimeRemainingEstimate, IOPMAssertion*, and Apple's pmset reports the battery.  The hardware is FreeBSD's ACPI (acpi.c).  README.md.  BSD-2-Clause. */
#include "mac.h"
#include "acpi.h"

#define MAXBATT		4
#define MAXASSERT	256
#define POLL_SECONDS	5

#define SUBSYS		73000
#define ID_ASSERT_CREATE	(SUBSYS + 7)
#define ID_ASSERT_SET		(SUBSYS + 8)
#define ID_ASSERT_RETAIN	(SUBSYS + 9)
#define ID_ASSERT_DETAILS	(SUBSYS + 10)
#define ID_PS_COPY		(SUBSYS + 22)

#define RET_SUCCESS	0
#define RET_BADARG	0xe00002c2u		/* kIOReturnBadArgument */
#define RET_NOSPACE	0xe00002bdu		/* kIOReturnNoMemory */
#define RET_NOTFOUND	0xe00002f0u		/* kIOReturnNotFound */
#define MIG_BAD_ID	(-303)

struct hdr { u32 bits, size, remote, local, voucher; int id; };
struct ool { u64 address; u32 flags, size; } __attribute__((packed));
static const u8 ndr[8] = { 0, 0, 0, 0, 1, 0, 0, 0 };

struct assertion { u32 id; int pid, retain; CFMutableDictionaryRef props; };
static struct assertion asserts[MAXASSERT];
static u32 next_id = 0x8001;

static struct raw_battery raw[MAXBATT];
static struct battery batt[MAXBATT];
static int nbatt, on_ac = 1;
static int tok_remaining = -1, tok_percent = -1;

static void
logs(const char *what, long n)
{
	char s[128];
	int l = snprintf(s, sizeof(s), "powerd: %s %ld\n", what, n);

	write(2, s, (unsigned long)l);
}

static CFStringRef
str(const char *s)
{
	return (CFStringCreateWithCString(0, s, UTF8));
}

static void
set(CFMutableDictionaryRef d, const char *key, CFTypeRef v)	/* takes the value */
{
	CFStringRef k = str(key);

	CFDictionarySetValue(d, k, v);
	CFRelease(k);
	CFRelease(v);
}

static void
set_int(CFMutableDictionaryRef d, const char *key, int v)
{
	set(d, key, CFNumberCreate(0, kCFNumberIntType, &v));
}

static void
set_bool(CFMutableDictionaryRef d, const char *key, int v)
{
	set(d, key, CFRetain(v ? kCFBooleanTrue : kCFBooleanFalse));
}

static CFMutableDictionaryRef
dict(void)
{
	return (CFDictionaryCreateMutable(0, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks));
}

/* the description of one internal battery, with the keys of IOPSKeys.h, as BatteryTimeRemaining.m fills it */
static CFMutableDictionaryRef
describe(int i)
{
	const struct battery *b = &batt[i];
	CFMutableDictionaryRef d = dict();
	char name[32];

	snprintf(name, sizeof(name), "InternalBattery-%d", i);
	set(d, "Name", str(name));
	set(d, "Type", str("InternalBattery"));
	set(d, "Transport Type", str("Internal"));
	set(d, "Power Source State", str(on_ac ? "AC Power" : "Battery Power"));
	set_int(d, "Power Source ID", 0x10000 + i);
	set_int(d, "Current Capacity", b->percent);
	set_int(d, "Max Capacity", 100);
	set_bool(d, "Is Present", b->present);
	set_bool(d, "Is Charging", b->charging);
	set_int(d, "Time to Empty", b->to_empty);
	set_int(d, "Time to Full Charge", b->to_full);
	if (b->charging)
		set_bool(d, "Is Finishing Charge", b->finishing);
	else if (on_ac)
		set_bool(d, "Is Charged", b->charged);
	set_int(d, "Current", b->current_ma);
	if (b->voltage_mv)
		set_int(d, "Voltage", b->voltage_mv);
	if (raw[i].serial[0])
		set(d, "Hardware Serial Number", str(raw[i].serial));
	return (d);
}

/* read the hardware; publish the states and post what changed (the keys of IOPowerSources.h) */
static void
poll_power(void)
{
	static u64 last_remaining, last_percent, last_sources = ~0ull;
	u64 remaining, percent, sources;
	struct battery none = { 0 };

	nbatt = acpi_read(raw, MAXBATT, &on_ac);
	{
		static int units = -2;

		if (acpi_units != units) {
			logs("battery units of /dev/acpi (-1: no answer)", units = acpi_units);
			logs("errno of that ioctl", acpi_errno);
		}
	}
	for (int i = 0; i < nbatt; i++)
		battery_compute(&raw[i], on_ac, &batt[i]);
	remaining = ps_remaining_bits(nbatt ? &batt[0] : &none, nbatt, on_ac);
	percent = ps_percent_bits(nbatt ? &batt[0] : &none, nbatt, on_ac);
	sources = (u64)nbatt << 1 | (u64)on_ac;
	if (remaining != last_remaining && tok_remaining >= 0) {
		notify_set_state(tok_remaining, remaining);
		notify_post("com.apple.system.powersources.timeremaining");
	}
	if (percent != last_percent && tok_percent >= 0) {
		notify_set_state(tok_percent, percent);
		notify_post("com.apple.system.powersources.percent");
	}
	if (sources != last_sources) {
		if (last_sources != ~0ull && (last_sources >> 1) != (sources >> 1))
			notify_post("com.apple.system.powersources.attach");
		notify_post("com.apple.system.powersources.source");
		logs("batteries", nbatt);
	}
	if (remaining != last_remaining || percent != last_percent || sources != last_sources)
		notify_post("com.apple.system.powersources");
	last_remaining = remaining;
	last_percent = percent;
	last_sources = sources;

	for (int i = 0; i < MAXASSERT; i++)		/* the assertions of the processes that exited */
		if (asserts[i].id && kill(asserts[i].pid, 0) != 0 && *__error() == 3 /* ESRCH */) {
			CFRelease(asserts[i].props);
			asserts[i].id = 0;
			notify_post("com.apple.system.powermanagement.assertions");
		}
}

/* ---- replies ---- */

static void
send_msg(u32 *m, u32 size, u32 rp, int id, int complex)
{
	struct hdr *h = (struct hdr *)m;
	int kr;

	h->bits = (complex ? 0x80000000u : 0) | 18;		/* MOVE_SEND_ONCE */
	h->size = size;
	h->remote = rp;
	h->local = h->voucher = 0;
	h->id = id + 100;
	if ((kr = mach_msg(m, 1, size, 0, 0, 0, 0)) != 0)
		logs("reply failed", kr);
}

/* a reply with no descriptor: the MIG return code and n integers */
static void
reply_ints(u32 rp, int id, int rc, const u32 *v, int n)
{
	u32 m[24];

	memcpy(&m[6], ndr, 8);
	m[8] = (u32)rc;
	for (int i = 0; i < n; i++)
		m[9 + i] = v[i];
	send_msg(m, (u32)(36 + 4 * n), rp, id, 0);
}

/* a reply of one out of line array (the plist, deallocated by the send) and the return code */
static void
reply_plist(u32 rp, int id, CFTypeRef plist, u32 code)
{
	u32 m[16], len = 0;
	u64 addr = 0;
	struct ool *o;

	if (plist) {
		CFDataRef d = CFPropertyListCreateData(0, plist, 200 /* binary */, 0, 0);

		if (d) {
			len = (u32)CFDataGetLength(d);
			if (vm_allocate(mach_task_self_, &addr, len, 1) == 0)
				memcpy((void *)addr, CFDataGetBytePtr(d), len);
			else
				len = 0, addr = 0;
			CFRelease(d);
		}
	}
	m[6] = 1;
	o = (struct ool *)&m[7];
	o->address = addr;
	o->flags = 1 | (1u << 24);		/* deallocate, virtual copy, MACH_MSG_OOL_DESCRIPTOR */
	o->size = len;
	memcpy(&m[11], ndr, 8);
	m[13] = len;
	m[14] = code;
	send_msg(m, 60, rp, id, 1);
}

/* ---- assertions: what keeps the machine awake; pearOS does not sleep when idle yet, so they are kept and reported ---- */

static struct assertion *
find_assert(u32 id, int pid)
{
	for (int i = 0; i < MAXASSERT; i++)
		if (id && asserts[i].id == id && asserts[i].pid == pid)
			return (&asserts[i]);
	return (0);
}

static int
get_int(CFTypeRef d, const char *key, int def)
{
	CFStringRef k = str(key);
	CFTypeRef v = CFDictionaryGetValue(d, k);
	int n = def;

	CFRelease(k);
	if (v && CFGetTypeID(v) == CFNumberGetTypeID())
		CFNumberGetValue(v, kCFNumberIntType, &n);
	return (n);
}

static CFTypeRef
unflatten(const struct ool *o)
{
	CFDataRef d;
	CFTypeRef p = 0;

	if (o->address && o->size && (d = CFDataCreate(0, (const u8 *)o->address, o->size))) {
		p = CFPropertyListCreateWithData(0, d, 0, 0, 0);
		CFRelease(d);
	}
	return (p);
}

static u32
assert_create(CFTypeRef props, int pid, u32 *id)
{
	*id = 0;
	if (!props || CFGetTypeID(props) != CFDictionaryGetTypeID())
		return (RET_BADARG);
	for (int i = 0; i < MAXASSERT; i++) {
		struct assertion *a = &asserts[i];

		if (a->id)
			continue;
		a->id = *id = next_id++;
		a->pid = pid;
		a->retain = 1;
		a->props = CFDictionaryCreateMutableCopy(0, 0, props);
		set_int(a->props, "AssertPID", pid);
		set_int(a->props, "AssertionId", (int)a->id);
		set_int(a->props, "GlobalUniqueID", (int)a->id);
		notify_post("com.apple.system.powermanagement.assertions");
		return (RET_SUCCESS);
	}
	return (RET_NOSPACE);
}

/* the array of { AssertPID, PerTaskAssertions } that IOPMCopyAssertionsByProcess turns into its dictionary */
static CFMutableArrayRef
by_process(int inactive)
{
	CFMutableArrayRef all = CFArrayCreateMutable(0, 0, &kCFTypeArrayCallBacks);

	for (int i = 0; i < MAXASSERT; i++) {
		CFMutableArrayRef list;
		CFMutableDictionaryRef d;
		int seen = 0;

		if (!asserts[i].id || (get_int(asserts[i].props, "AssertLevel", 255) == 0) != inactive)
			continue;
		for (int k = 0; k < i; k++)
			if (asserts[k].id && asserts[k].pid == asserts[i].pid && (get_int(asserts[k].props, "AssertLevel", 255) == 0) == inactive)
				seen = 1;
		if (seen)
			continue;
		list = CFArrayCreateMutable(0, 0, &kCFTypeArrayCallBacks);
		for (int k = i; k < MAXASSERT; k++)
			if (asserts[k].id && asserts[k].pid == asserts[i].pid && (get_int(asserts[k].props, "AssertLevel", 255) == 0) == inactive)
				CFArrayAppendValue(list, asserts[k].props);
		d = dict();
		set_int(d, "AssertPID", asserts[i].pid);
		set(d, "PerTaskAssertions", list);
		CFArrayAppendValue(all, d);
		CFRelease(d);
	}
	return (all);
}

/* the levels by type that IOPMCopyAssertionsStatus and pmset -g assertions show: all the types of Apple's powerd (IOPMLib.h, IOPMLibPrivate.h) */
static CFMutableDictionaryRef
status(void)
{
	static const char *const types[] = { "CPUBoundAssertion", "PreventUserIdleSystemSleep", "PreventSystemSleep", "DisableInflow", "ChargeInhibit",
	    "DisableLowPowerBatteryWarnings", "PreventUserIdleDisplaySleep", "EnableIdleSleep", "ExternalMedia", "UserIsActive", "ApplePushServiceTask",
	    "BackgroundTask", "SystemIsActive", "InternalPreventSleep", "DisplayWake", "PreventDiskIdle", "NetworkClientActive",
	    "InternalPreventDisplaySleep", "InteractivePushServiceTask", "AwakeOnReservePower", "SoftwareUpdateTask" };
	/* the old names count as the new ones */
	static const char *const old[][2] = { { "NoIdleSleepAssertion", "PreventUserIdleSystemSleep" }, { "NoDisplaySleepAssertion", "PreventUserIdleDisplaySleep" } };
	CFMutableDictionaryRef d = dict();
	CFStringRef key = str("AssertType");

	for (int t = 0; t < (int)(sizeof(types) / sizeof(types[0])); t++) {
		CFStringRef want = str(types[t]), alias = 0;
		int on = 0;

		for (int k = 0; k < 2; k++) {
			CFStringRef n = str(old[k][1]);

			if (CFEqual(n, want))
				alias = str(old[k][0]);
			CFRelease(n);
		}
		for (int i = 0; i < MAXASSERT; i++) {
			const void *v;

			if (!asserts[i].id || get_int(asserts[i].props, "AssertLevel", 255) == 0)
				continue;
			v = CFDictionaryGetValue(asserts[i].props, key);
			if (v && (CFEqual(v, want) || (alias && CFEqual(v, alias))))
				on = 1;
		}
		set_int(d, types[t], on);
		CFRelease(want);
		if (alias)
			CFRelease(alias);
	}
	CFRelease(key);
	return (d);
}

/* ---- requests ---- */

static void
handle(u8 *buf)
{
	struct hdr *h = (struct hdr *)buf;
	u32 rp = h->remote, *w = (u32 *)buf;
	int id = h->id, complex = (h->bits & 0x80000000u) != 0, pid;
	const struct ool *o = (const struct ool *)(buf + 28);		/* of the requests with a property list: header, count, descriptor, NDR, then the integers */
	u32 *body = (u32 *)(buf + 52), *plain = (u32 *)(buf + 32);	/* plain requests: header, NDR, then the integers */
	/* the trailer: type, size, sequence number, security token (2 words), audit token (8 words: the 6th is the process) */
	pid = (int)w[((h->size + 3) & ~3u) / 4 + 5 + 5];

	if (id == ID_PS_COPY) {
		int type = (int)plain[0];
		CFMutableArrayRef a = CFArrayCreateMutable(0, 0, &kCFTypeArrayCallBacks);

		poll_power();
		if (type == 0 /* all */ || type == 1 /* internal */ || type == 3 /* internal and UPS */)
			for (int i = 0; i < nbatt; i++) {
				CFMutableDictionaryRef d = describe(i);

				CFArrayAppendValue(a, d);
				CFRelease(d);
			}
		reply_plist(rp, id, a, RET_SUCCESS);
		CFRelease(a);
	} else if (id == ID_ASSERT_CREATE && complex) {
		CFTypeRef props = unflatten(o);
		u32 v[4] = { 0, 0, (u32)-1, 0 };

		v[3] = assert_create(props, pid, &v[0]);
		reply_ints(rp, id, 0, v, 4);
		if (props)
			CFRelease(props);
	} else if (id == ID_ASSERT_SET && complex) {
		struct assertion *a = find_assert(body[0], pid);
		CFTypeRef props = unflatten(o);
		u32 v[4] = { 0, 0, (u32)-1, RET_NOTFOUND };

		if (a && props && CFGetTypeID(props) == CFDictionaryGetTypeID()) {
			static const char *const keys[] = { "AssertLevel", "AssertName", "AssertType", "Details", "HumanReadableReason", "TimeoutSeconds" };

			for (int i = 0; i < 6; i++) {
				CFStringRef k = str(keys[i]);
				const void *x = CFDictionaryGetValue(props, k);

				if (x)
					CFDictionarySetValue(a->props, k, x);
				CFRelease(k);
			}
			v[3] = RET_SUCCESS;
			notify_post("com.apple.system.powermanagement.assertions");
		}
		reply_ints(rp, id, 0, v, 4);
		if (props)
			CFRelease(props);
	} else if (id == ID_ASSERT_RETAIN) {
		struct assertion *a = find_assert(plain[0], pid);
		u32 v[4] = { 0, 0, 0, RET_NOTFOUND };

		if (a) {
			a->retain += (int)plain[1] >= 0 ? 1 : -1;	/* kIOPMAssertionMIGDoRetain 1, DoRelease -1 */
			v[0] = (u32)a->retain;
			v[3] = RET_SUCCESS;
			if (a->retain <= 0) {
				CFRelease(a->props);
				a->id = 0;
				notify_post("com.apple.system.powermanagement.assertions");
			}
		}
		reply_ints(rp, id, 0, v, 4);
	} else if (id == ID_ASSERT_DETAILS && complex) {
		u32 aid = body[0], which = body[1], code = RET_SUCCESS;
		CFTypeRef r = 0;
		int owned = 1;

		if (which == 1) {
			struct assertion *a = find_assert(aid, pid);

			r = a ? a->props : 0;
			owned = 0;
			code = a ? RET_SUCCESS : RET_NOTFOUND;
		} else if (which == 2 || which == 7)
			r = by_process(which == 7);
		else if (which == 3)
			r = status();
		reply_plist(rp, id, r, code);
		if (r && owned)
			CFRelease(r);
	} else {
		logs("routine not served", id - SUBSYS);
		if (rp)
			reply_ints(rp, id, MIG_BAD_ID, 0, 0);
	}
	if (complex && o->address)		/* the property list of the request */
		vm_deallocate(mach_task_self_, o->address, o->size);
}

int
main(void)
{
	static u8 buf[65536];
	u32 port = 0;
	long last = 0;
	int kr;

	if ((kr = bootstrap_check_in(bootstrap_port, "com.apple.PowerManagement.control", &port)) != 0) {
		logs("bootstrap_check_in failed", kr);
		return (1);
	}
	notify_register_check("com.apple.system.powersources.timeremaining", &tok_remaining);
	notify_register_check("com.apple.system.powersources.percent", &tok_percent);
	poll_power();
	for (;;) {
		struct hdr *h = (struct hdr *)buf;

		/* receive with a timeout and the audit token of the sender */
		kr = mach_msg(buf, 2 | 0x100 | (3 << 24), 0, sizeof(buf) - 64, port, 1000, 0);
		if (kr == 0 && h->id >= SUBSYS && h->id < SUBSYS + 100)
			handle(buf);
		if (time(0) - last >= POLL_SECONDS) {
			poll_power();
			last = time(0);
		}
	}
}
