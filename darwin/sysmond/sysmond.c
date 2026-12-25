/* SPDX-License-Identifier: BSD-2-Clause
 * sysmond (com.apple.sysmond): the process table pgrep and pkill ask for through libsysmon.  Our own code, from the decompiled libsysmon and the replies of
 * Apple's daemon on macOS 26.7.2.  A request {Type, Attributes (bitmap), Flags} is answered by a message {Header, Table, Timestamp} on the same connection
 * (libsystem src/closed/sysmon has the wire); a client without the entitlement com.apple.sysmond.client is disconnected.
 * Done: type 1 (processes) with the attributes pgrep asks.  Not done: the other attributes (left out of Header), types 2 and 3 (empty table). */
#include "../common/csent.h"

#ifndef SERVICE
#define SERVICE "com.apple.sysmond"		/* -DSERVICE=: another name, to run it on a Mac beside Apple's */
#endif
#define NULL ((void *)0)
typedef void *xpc_object_t;
typedef unsigned long size_t;
typedef unsigned long long u64;
extern const void *const _xpc_type_dictionary, *const _xpc_type_data;
extern const void *xpc_get_type(xpc_object_t);
extern xpc_object_t xpc_connection_create_mach_service(const char *, void *, u64), xpc_connection_copy_entitlement_value(xpc_object_t, const char *);
extern void xpc_connection_set_event_handler(xpc_object_t, void (^)(xpc_object_t)), xpc_connection_resume(xpc_object_t), xpc_connection_cancel(xpc_object_t), xpc_connection_send_message(xpc_object_t, xpc_object_t);
extern int xpc_connection_get_pid(xpc_object_t);
extern xpc_object_t xpc_dictionary_create(const char *const *, const xpc_object_t *, size_t), xpc_dictionary_get_value(xpc_object_t, const char *);
extern u64 xpc_dictionary_get_uint64(xpc_object_t, const char *);
extern void xpc_dictionary_set_value(xpc_object_t, const char *, xpc_object_t), xpc_array_append_value(xpc_object_t, xpc_object_t), xpc_release(xpc_object_t);
extern xpc_object_t xpc_array_create(const xpc_object_t *, size_t), xpc_uint64_create(u64), xpc_int64_create(long long), xpc_string_create(const char *), xpc_date_create(long long), xpc_date_create_from_current(void);
extern const void *xpc_data_get_bytes_ptr(xpc_object_t);
extern size_t xpc_data_get_length(xpc_object_t);
extern int xpc_bool_get_value(xpc_object_t);
extern int proc_listallpids(void *, int), proc_pidinfo(int, int, u64, void *, int);
extern int sysctl(int *, unsigned int, void *, size_t *, const void *, size_t);
extern void *malloc(size_t), free(void *);
extern void dispatch_main(void) __attribute__((noreturn));

/* <sys/proc_info.h> PROC_PIDTBSDINFO, the public layout */
struct bsdinfo {
	unsigned int flags, status, xstatus, pid, ppid, uid, gid, ruid, rgid, svuid, svgid, rfu;
	char comm[16], name[32];
	unsigned int nfiles, pgid, pjobc, tdev, tpgid;
	int nice;
	u64 start_sec, start_usec;
};

/* libsysmon's attribute numbers (the ones pgrep and pkill ask for) */
enum { FLAGS = 1, PID = 4, PPID = 5, UID = 6, RUID = 8, RGID = 9, COMM = 12, PGID = 15, TDEV = 17, START = 20, ARGUMENTS = 44 };
static const int known[] = { FLAGS, PID, PPID, UID, RUID, RGID, COMM, PGID, TDEV, START, ARGUMENTS };

static void append(xpc_object_t a, xpc_object_t v) { xpc_array_append_value(a, v); xpc_release(v); }

/* argv of the process (KERN_PROCARGS2: argc, the path, NULs, the strings); its name when that cannot be read (the kernel's process) */
static xpc_object_t arguments(int pid, const char *name)
{
	int mib[3] = { 1 /* CTL_KERN */, 49 /* KERN_PROCARGS2 */, pid }, argc = 0;
	size_t n = 1 << 18;
	char *b = malloc(n), *p, *end;
	xpc_object_t a = xpc_array_create(NULL, 0);
	if (b && sysctl(mib, 3, b, &n, NULL, 0) == 0 && n > sizeof argc) {
		__builtin_memcpy(&argc, b, sizeof argc);
		end = b + n;
		for (p = b + sizeof argc; p < end && *p; p++) ;
		for (; p < end && !*p; p++) ;
		for (int i = 0; i < argc && p < end; i++) {
			char *q = p;
			while (q < end && *q) q++;
			if (q == end) break;
			append(a, xpc_string_create(p));
			p = q + 1;
		}
	} else
		argc = 0;
	if (!argc) append(a, xpc_string_create(name));
	free(b);
	return a;
}

static xpc_object_t value(int attribute, int pid, const struct bsdinfo *i, const char *name)
{
	switch (attribute) {
	case FLAGS: return xpc_uint64_create(i->flags);
	case PID: return xpc_uint64_create(pid);
	case PPID: return xpc_uint64_create(i->ppid);
	case UID: return xpc_uint64_create(i->uid);
	case RUID: return xpc_uint64_create(i->ruid);
	case RGID: return xpc_uint64_create(i->rgid);
	case COMM: return xpc_string_create(name);
	case PGID: return xpc_uint64_create(i->pgid);
	case TDEV: return xpc_int64_create((int)i->tdev == 0 ? -1 : (long long)(int)i->tdev);
	case START: return xpc_date_create((long long)(i->start_sec * 1000000000ULL + i->start_usec * 1000ULL));
	default: return arguments(pid, name);
	}
}

static xpc_object_t processes(const unsigned char *wanted, size_t length)
{
	static int pids[8192];
	int n = proc_listallpids(pids, sizeof pids);
	xpc_object_t table = xpc_array_create(NULL, 0);
	for (int k = 0; k < n; k++) {
		struct bsdinfo i;
		char name[17];
		if (proc_pidinfo(pids[k], 3, 0, &i, sizeof i) < (int)sizeof i) continue;
		size_t l = 0;		/* p_comm (MAXCOMLEN), as Apple's sysmond answers: macOS 26.7.2 gives "AirPlayXPCHelpe" */
		for (; l < sizeof i.comm && i.comm[l]; l++) name[l] = i.comm[l];
		name[l] = 0;
		xpc_object_t row = xpc_array_create(NULL, 0);
		for (unsigned int a = 0; a < 8 * length; a++)
			if (wanted[a / 8] & (1 << (a % 8))) append(row, value(a, pids[k], &i, name));
		append(table, row);
	}
	return table;
}

static void serve(xpc_object_t peer, xpc_object_t request)
{
	xpc_object_t asked = xpc_dictionary_get_value(request, "Attributes");
	u64 type = xpc_dictionary_get_uint64(request, "Type");
	if (!asked || xpc_get_type(asked) != &_xpc_type_data) return;
	const unsigned char *in = xpc_data_get_bytes_ptr(asked);
	size_t length = xpc_data_get_length(asked);
	unsigned char header[10] = { 0 };
	if (length > sizeof header) length = sizeof header;
	for (size_t i = 0; type == 1 && i < sizeof known / sizeof *known; i++)
		if ((size_t)(known[i] / 8) < length) header[known[i] / 8] |= in[known[i] / 8] & (1 << (known[i] % 8));
	extern xpc_object_t xpc_data_create(const void *, size_t);
	const char *keys[] = { "Header", "Table", "Timestamp" };
	xpc_object_t v[] = { xpc_data_create(header, length), type == 1 ? processes(header, length) : xpc_array_create(NULL, 0), xpc_date_create_from_current() };
	xpc_object_t answer = xpc_dictionary_create(keys, v, 3);
	xpc_connection_send_message(peer, answer);
	xpc_release(answer);
	for (int i = 0; i < 3; i++) xpc_release(v[i]);
}

#ifndef ENTITLEMENT		/* the test changes it where AMFI refuses an ad-hoc signature with an entitlement of Apple */
#define ENTITLEMENT "com.apple.sysmond.client"
#endif
static int entitled(xpc_object_t peer)
{
	xpc_object_t v = xpc_connection_copy_entitlement_value(peer, ENTITLEMENT);
	if (v) { int yes = xpc_bool_get_value(v); xpc_release(v); return yes; }
	return csent_bool(xpc_connection_get_pid(peer), "com.apple.sysmond.client");
}

int main(void)
{
	xpc_object_t listener = xpc_connection_create_mach_service(SERVICE, NULL, 1 /* XPC_CONNECTION_MACH_SERVICE_LISTENER */);
	xpc_connection_set_event_handler(listener, ^(xpc_object_t peer) {
		int ok = entitled(peer);
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			if (xpc_get_type(m) != &_xpc_type_dictionary) return;
			if (ok) serve(peer, m);
			else xpc_connection_cancel(peer);
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);
	dispatch_main();
}
