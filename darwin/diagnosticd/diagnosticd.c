// SPDX-License-Identifier: BSD-2-Clause
// diagnosticd of pearOS (com.apple.diagnosticd): the server of `log stream` and Console's streaming.  Behaviour of macOS 26.7.2 (see README.md):
//   a program that logs, while the stream bit of the comm page is set, sends {action: 6, version: 2, entryData} through an xpc pipe;
//   a client (LoggingSupport) sends {action: 3, flags, types, stream_filter (a binary property list)} on a connection, gets an empty reply and
//   then the entries it asked for, unchanged.  diagnosticd sets the stream bit (host_set_atm_diagnostic_flag) and publishes the merged filter in
//   /Library/Preferences/Logging/com.apple.diagnosticd.filter.plist, which libtrace reads.
#include "darwin.h"

#define FLAG_STREAM 8u				// the atm configuration: 1 info, 2 debug, 8 stream
#define MAX_BARRIERS 16				// batches of 128 messages a client may have not yet taken
#define FILTER_NAME "com.apple.diagnosticd.filter"

struct client {
	struct client *next;
	xpc_connection_t conn;
	uint64_t flags, types;
	CFDictionaryRef filter;			// compiled; NULL: everything
	pid_t pid;
	uint32_t mode;
	uint64_t sent, dropped;
	int barriers, told, gone;
	char name[64];
};

static dispatch_queue_t queue;			// everything below runs on it
static struct client *clients;
static CFMutableDictionaryRef global;		// the merge of the clients' filters
static uint32_t boot_mode;			// the atm configuration at start, without our bits

static uint32_t atm_mode(void) { return *(volatile uint32_t *)0x7fffffe00048UL; }

static void set_mode(uint32_t mode)
{
	kern_return_t kr = _os_trace_set_diagnostic_flags(mode);
	if (kr) { fprintf(stderr, "diagnosticd: Unable to set global diagnostic flag (%d)\n", kr); exit(EX_OSERR_74); }
}

static void note(const char *fmt, ...)
{
	char s[1024], t[64];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(s, sizeof s, fmt, ap);
	va_end(ap);
	time_t now = time(NULL);
	struct tm tm;
	strftime(t, sizeof t, "%F %T%z", localtime_r(&now, &tm));
	struct stat st;
	if (!stat(LOG_FILE, &st) && st.st_size > 1 << 20) rename(LOG_FILE, LOG_FILE_OLD);
	int fd = open(LOG_FILE, O_WRONLY | O_APPEND | O_CREAT, 0644);
	if (fd < 0) return;
	dprintf(fd, "%s %s[%d]: %s\n", t, "diagnosticd", getpid(), s);
	close(fd);
}

// ---- filters: {key: {name: number}} leaves, or {logicalExp: {operator: 0 not / 1 and / 2 or, subfilters: [..]}}
enum { K_PID, K_PROCESS, K_UID, K_IMAGEPATH, K_SUBSYSTEM, K_CATEGORY, NKEYS };
static CFStringRef keys[NKEYS], k_logical, k_operator, k_subfilters, k_global;

static CFTypeRef get(CFDictionaryRef d, CFStringRef k) { return d ? CFDictionaryGetValue(d, k) : NULL; }

static CFDictionaryRef dict_of(CFDictionaryRef d, CFStringRef k)
{
	CFTypeRef v = get(d, k);
	return v && CFGetTypeID(v) == CFDictionaryGetTypeID() ? v : NULL;
}

static uint64_t number(CFTypeRef v)
{
	int64_t n = 0;
	if (v && CFGetTypeID(v) == CFNumberGetTypeID()) CFNumberGetValue(v, kCFNumberSInt64Type, &n);
	return (uint64_t)n;
}

static void set_number(CFMutableDictionaryRef d, CFStringRef k, uint64_t v)
{
	CFNumberRef n = CFNumberCreate(NULL, kCFNumberSInt64Type, &v);
	CFDictionarySetValue(d, k, n);
	CFRelease(n);
}

static CFMutableDictionaryRef new_dict(void)
{
	return CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}

// the entries of a leaf's {name: number}: every number gets `bits` (and what `old` has for the name)
struct leaf { CFMutableDictionaryRef out; CFDictionaryRef old; uint64_t bits; };

static void leaf_entry(const void *key, const void *value, void *ctx)
{
	struct leaf *l = ctx;
	if (CFGetTypeID(key) != CFStringGetTypeID()) return;
	set_number(l->out, key, number(value) | number(get(l->old, key)) | l->bits);
}

static CFDictionaryRef compile(CFDictionaryRef plist, uint64_t bits)
{
	CFDictionaryRef exp = dict_of(plist, k_logical);
	if (!exp) {
		CFMutableDictionaryRef out = new_dict();
		for (int i = 0; i < NKEYS; i++) {
			CFDictionaryRef v = dict_of(plist, keys[i]);
			if (!v) continue;
			struct leaf l = { new_dict(), NULL, bits };
			CFDictionaryApplyFunction(v, leaf_entry, &l);
			if (CFDictionaryGetCount(l.out)) CFDictionarySetValue(out, keys[i], l.out);
			CFRelease(l.out);
		}
		if (CFDictionaryGetCount(out)) return out;
		CFRelease(out);
		return NULL;
	}
	CFTypeRef op = get(exp, k_operator), subs = get(exp, k_subfilters);
	if (op && (CFGetTypeID(op) != CFNumberGetTypeID() || number(op) > 2)) return NULL;
	if (!subs || CFGetTypeID(subs) != CFArrayGetTypeID()) return NULL;
	CFMutableArrayRef a = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
	for (CFIndex i = 0; i < CFArrayGetCount(subs); i++) {
		CFTypeRef s = CFArrayGetValueAtIndex(subs, i);
		if (CFGetTypeID(s) != CFDictionaryGetTypeID()) continue;
		CFDictionaryRef c = compile(s, bits);
		if (c) { CFArrayAppendValue(a, c); CFRelease(c); }
	}
	CFMutableDictionaryRef out = NULL;
	if (CFArrayGetCount(a)) {
		CFMutableDictionaryRef e = new_dict();
		out = new_dict();
		CFDictionarySetValue(e, k_subfilters, a);
		if (op) CFDictionarySetValue(e, k_operator, op);
		CFDictionarySetValue(out, k_logical, e);
		CFRelease(e);
	}
	CFRelease(a);
	return out;
}

static int is_or(CFDictionaryRef exp) { CFTypeRef op = get(exp, k_operator); return !op || number(op) == 2; }

// OR a compiled expression into the global filter (the key "global" stays beside it)
static void merge_expression(CFDictionaryRef c)
{
	CFDictionaryRef exp = dict_of(global, k_logical);
	if (exp && is_or(exp)) {
		CFDictionaryRef ce = dict_of(c, k_logical);
		CFMutableDictionaryRef e = CFDictionaryCreateMutableCopy(NULL, 0, exp);
		CFArrayRef old = get(e, k_subfilters);
		CFMutableArrayRef a = CFArrayCreateMutableCopy(NULL, 0, old);
		if (ce && is_or(ce)) {
			CFArrayRef more = get(ce, k_subfilters);
			CFArrayAppendArray(a, more, CFRangeMake(0, CFArrayGetCount(more)));
		} else CFArrayAppendValue(a, c);
		CFDictionarySetValue(e, k_subfilters, a);
		CFDictionarySetValue(global, k_logical, e);
		CFRelease(a);
		CFRelease(e);
		return;
	}
	CFTypeRef all = get(global, k_global);
	if (all) CFRetain(all);
	CFDictionaryRemoveValue(global, k_global);
	if (!CFDictionaryGetCount(global)) {
		CFRelease(global);
		global = CFDictionaryCreateMutableCopy(NULL, 0, c);
	} else {
		const void *two[2] = { global, c };
		CFArrayRef a = CFArrayCreate(NULL, two, 2, &kCFTypeArrayCallBacks);
		CFMutableDictionaryRef e = new_dict(), top = new_dict();
		CFDictionarySetValue(e, k_subfilters, a);
		CFDictionarySetValue(top, k_logical, e);
		CFRelease(a);
		CFRelease(e);
		CFRelease(global);
		global = top;
	}
	if (all) { CFDictionarySetValue(global, k_global, all); CFRelease(all); }
}

static void merge(CFDictionaryRef filter, uint32_t mode, uint64_t types)
{
	uint64_t bits = types << 16 | (uint64_t)mode << 32;
	if (!global) global = new_dict();
	if (!filter) {
		set_number(global, k_global, number(get(global, k_global)) | bits);
		return;
	}
	if (dict_of(global, k_logical) || dict_of(filter, k_logical)) {
		CFDictionaryRef c = compile(filter, bits);
		if (c) { merge_expression(c); CFRelease(c); }
		return;
	}
	for (int i = 0; i < NKEYS; i++) {
		CFDictionaryRef v = dict_of(filter, keys[i]);
		if (!v) continue;
		CFDictionaryRef old = dict_of(global, keys[i]);
		struct leaf l = { old ? CFDictionaryCreateMutableCopy(NULL, 0, old) : new_dict(), old, bits };
		CFDictionaryApplyFunction(v, leaf_entry, &l);
		CFDictionarySetValue(global, keys[i], l.out);
		CFRelease(l.out);
	}
}

static void post_filter(void)
{
	char path[1024], tmp[1024];
	snprintf(path, sizeof path, "%s/%s.plist", _os_trace_prefsdir_path(), FILTER_NAME);
	if (!global || !CFDictionaryGetCount(global)) {
		if (!unlink(path)) notify_post("com.apple.system.logging.prefschanged");
		return;
	}
	CFDataRef d = CFPropertyListCreateData(NULL, global, kCFPropertyListBinaryFormat_v1_0, 0, NULL);
	if (!d) return;
	snprintf(tmp, sizeof tmp, "%s/%s.XXXXXXXX", _os_trace_prefsdir_path(), FILTER_NAME);
	int fd = mkstemp(tmp);
	if (fd < 0) { unlink(path); CFRelease(d); return; }
	int ok = !fchmod(fd, 0644) && write(fd, CFDataGetBytePtr(d), (size_t)CFDataGetLength(d)) == CFDataGetLength(d) && !fsync(fd);
	close(fd);
	if (!ok || rename(tmp, path)) { unlink(tmp); unlink(path); }
	notify_post("com.apple.system.logging.prefschanged");
	CFRelease(d);
}

// ---- one entry against one client's filter
struct entry { pid_t pid; uid_t uid; const char *process, *path, *subsystem, *category; };

static int string_matches(const char *s, const char *want, uint64_t v)
{
	return v & 1 ? strcasestr(s, want) != NULL : !strcmp(s, want);
}

struct names { const char *s; int hit; };

static void name_entry(const void *key, const void *value, void *ctx)
{
	struct names *n = ctx;
	char want[1024];
	if (n->hit || !n->s || CFGetTypeID(key) != CFStringGetTypeID() || !CFStringGetCString(key, want, sizeof want, kCFStringEncodingUTF8)) return;
	n->hit = string_matches(n->s, want, number(value));
}

static int has_number(CFDictionaryRef filter, CFStringRef k, uint32_t v)
{
	CFDictionaryRef d = dict_of(filter, k);
	if (!d) return 0;
	CFStringRef s = CFStringCreateWithFormat(NULL, NULL, CFSTR("%u"), v);
	int r = CFDictionaryContainsKey(d, s);
	CFRelease(s);
	return r;
}

static int matches(CFDictionaryRef filter, const struct entry *m)
{
	CFDictionaryRef exp = dict_of(filter, k_logical);
	if (exp) {
		CFArrayRef subs = get(exp, k_subfilters);
		CFIndex n = subs ? CFArrayGetCount(subs) : 0;
		uint64_t op = get(exp, k_operator) ? number(get(exp, k_operator)) : 2;
		if (!n) return 0;
		for (CFIndex i = 0; i < n; i++) {
			int r = matches(CFArrayGetValueAtIndex(subs, i), m);
			if (op == 0) return !r;
			if (op == 1 && !r) return 0;
			if (op == 2 && r) return 1;
		}
		return op == 1;
	}
	if (m->pid != -1 && has_number(filter, keys[K_PID], (uint32_t)m->pid)) return 1;
	if (m->uid != (uid_t)-1 && has_number(filter, keys[K_UID], m->uid)) return 1;
	const struct { int key; const char *s; } by_name[] = { { K_PROCESS, m->process }, { K_IMAGEPATH, m->path },
		{ K_SUBSYSTEM, m->subsystem }, { K_CATEGORY, m->category } };
	for (unsigned i = 0; i < 4; i++) {
		CFDictionaryRef d = dict_of(filter, keys[by_name[i].key]);
		if (!d) continue;
		struct names n = { by_name[i].s, 0 };
		CFDictionaryApplyFunction(d, name_entry, &n);
		if (n.hit) return 1;
	}
	return 0;
}

// entryData: a 0xec byte header, then the strings it points to (offsets from the header's end, 0: none)
#define ENTRY_HEADER 0xec
static const char *entry_string(const uint8_t *d, size_t len, size_t field)
{
	uint64_t off;
	memcpy(&off, d + field, 8);
	if (!off && field != 0x1c) return NULL;
	if (off >= len - ENTRY_HEADER || !memchr(d + ENTRY_HEADER + off, 0, len - ENTRY_HEADER - off)) return NULL;
	return (const char *)d + ENTRY_HEADER + off;
}

static int wanted(const struct client *c, uint64_t traceid)
{
	uint8_t ns = traceid & 0xff, level = traceid >> 8 & 0xff;
	uint64_t t = c->types;
	int leveled;
	if (!t) leveled = ns == 3 || ns == 4;
	else if ((t & 1 && ns == 2) || (t & 8 && ns == 6) || (t & 0x10 && ns == 8)) return 1;
	else if ((t & 4 && ns == 4) || (t & 2 && ns == 3)) leveled = 1;
	else return 0;
	if (!leveled) return 1;
	if (level == 2) return (c->flags & 0x20) != 0;		// debug
	if (level == 1) return (c->flags & 0x120) != 0;		// info
	return 1;
}

static void forward(xpc_connection_t from, xpc_object_t msg)
{
	size_t len = 0;
	const uint8_t *d = xpc_dictionary_get_data(msg, "entryData", &len);
	if (!d || len < ENTRY_HEADER) return;			// version 2, which libtrace sends
	uint64_t traceid;
	memcpy(&traceid, d + 0x34, 8);
	struct entry m = { xpc_connection_get_pid(from), xpc_connection_get_euid(from), NULL, NULL, NULL, NULL };
	m.path = entry_string(d, len, 0x1c);
	if (m.path) { const char *s = strrchr(m.path, '/'); m.process = s ? s + 1 : m.path; }
	m.subsystem = entry_string(d, len, 0xb4);
	m.category = entry_string(d, len, 0xbc);
	for (struct client *c = clients; c; c = c->next) {
		if (c->gone || !wanted(c, traceid) || (c->filter && !matches(c->filter, &m))) continue;
		if (c->barriers >= MAX_BARRIERS) {
			c->dropped++;
			if (!c->told) {
				xpc_object_t n = xpc_dictionary_create(NULL, NULL, 0);
				xpc_dictionary_set_uint64(n, "action", 12);
				xpc_connection_send_message(c->conn, n);
				xpc_release(n);
				c->told = 1;
			}
			continue;
		}
		c->told = 0;
		xpc_connection_send_message(c->conn, msg);
		if (!(++c->sent & 0x7f)) {
			c->barriers++;
			xpc_connection_send_barrier(c->conn, ^{ dispatch_async(queue, ^{ c->barriers--; }); });
		}
	}
}

// ---- clients
static void refilter(void)
{
	if (global) { CFRelease(global); global = NULL; }
	for (struct client *c = clients; c; c = c->next) merge(c->filter, c->mode, c->types);
	post_filter();
}

static void remove_client(struct client *c)
{
	uint32_t others = boot_mode;
	struct client **pp = &clients;
	while (*pp && *pp != c) pp = &(*pp)->next;
	if (!*pp) return;
	*pp = c->next;
	for (struct client *o = clients; o; o = o->next) others |= o->mode;
	uint32_t clear = ~others & c->mode;
	if (clear) set_mode(atm_mode() & ~clear);
	note("System mode client stopped - %s (%d) - clearing mode: 0x%x, still active: 0x%x", c->name, c->pid, clear, others & ~boot_mode);
	refilter();
	if (c->dropped)
		note("Stream client PID: %d - Dropped %llu of %llu messages because streaming client could not keep up with the datastream.", c->pid,
			c->dropped, c->sent + c->dropped);
	c->gone = 1;
	// freed after the barriers that still name it have run
	xpc_connection_send_barrier(c->conn, ^{ dispatch_async(queue, ^{
		if (c->filter) CFRelease(c->filter);
		xpc_release(c->conn);
		free(c);
	}); });
}

static int peer_entitled(xpc_connection_t peer, const char *name)
{
	xpc_object_t v = xpc_connection_copy_entitlement_value(peer, name);
	int r = v && xpc_get_type(v) == XPC_TYPE_BOOL && xpc_bool_get_value(v);
	if (v) xpc_release(v);
	return r;
}

static int peer_admin(xpc_connection_t peer)
{
	uid_t uid = xpc_connection_get_euid(peer);
	if (!uid) return 1;
	struct passwd *pw = getpwuid(uid);
	struct group *gr = getgrnam("admin");
	if (!pw || !gr) return 0;
	if (pw->pw_gid == gr->gr_gid) return 1;
	for (char **m = gr->gr_mem; *m; m++)
		if (!strcmp(*m, pw->pw_name)) return 1;
	return 0;
}

// a program may always stream its own messages: the filter is exactly {pid: {its pid: n}}
static int sees_itself(CFDictionaryRef filter, pid_t pid)
{
	return filter && CFDictionaryGetCount(filter) == 1 && dict_of(filter, keys[K_PID]) &&
		CFDictionaryGetCount(dict_of(filter, keys[K_PID])) == 1 && has_number(filter, keys[K_PID], (uint32_t)pid);
}

static void subscribe(xpc_connection_t peer, xpc_object_t msg)
{
	pid_t pid = xpc_connection_get_pid(peer);
	char name[64] = "";
	proc_name(pid, name, sizeof name);
	CFDictionaryRef filter = NULL;
	size_t len = 0;
	const void *data = xpc_dictionary_get_data(msg, "stream_filter", &len);
	if (data && len) {
		CFDataRef d = CFDataCreate(NULL, data, (CFIndex)len);
		CFPropertyListRef p = CFPropertyListCreateWithData(NULL, d, kCFPropertyListImmutable, NULL, NULL);
		CFRelease(d);
		if (p && CFGetTypeID(p) == CFDictionaryGetTypeID()) filter = compile(p, 0);
		if (p) CFRelease(p);
	}
	if (!sees_itself(filter, pid) && !peer_admin(peer) && !peer_entitled(peer, "com.apple.private.logging.stream")) {
		note("denying stream client (insufficient access) %s (%d)", name, pid);
		xpc_object_t r = xpc_dictionary_create_reply(msg);
		if (r) {
			xpc_dictionary_set_uint64(r, "error", 1);
			xpc_connection_send_message(peer, r);
			xpc_release(r);
		}
		xpc_connection_cancel(peer);
		if (filter) CFRelease(filter);
		return;
	}
	struct client *c = calloc(1, sizeof *c);
	if (!c) return;
	c->conn = xpc_retain(peer);
	c->flags = xpc_dictionary_get_uint64(msg, "flags");
	c->types = xpc_dictionary_get_uint64(msg, "types");
	c->filter = filter;
	c->pid = pid;
	c->mode = c->flags & 0x20 ? 0xb : (uint32_t)(c->flags >> 8 & 1) + 8;
	memcpy(c->name, name, sizeof c->name);
	// its later events are handled on `queue` (the connection's target), so the list needs no lock
	xpc_connection_set_context(peer, c);
	c->next = clients;
	clients = c;
	merge(c->filter, c->mode, c->types);
	post_filter();
	set_mode((c->mode & ~3u) | atm_mode());
	note("System mode client started - %s (%d) - mode: 0x%x", c->name, c->pid, c->mode);
	xpc_object_t r = xpc_dictionary_create_reply(msg);
	if (r) { xpc_connection_send_message(peer, r); xpc_release(r); }
}

static void peer_event(xpc_connection_t peer, xpc_object_t ev)
{
	if (xpc_get_type(ev) == XPC_TYPE_ERROR) {
		struct client *c = xpc_connection_get_context(peer);
		if (ev != XPC_ERROR_CONNECTION_INVALID) { xpc_connection_cancel(peer); return; }
		if (c) { xpc_connection_set_context(peer, NULL); remove_client(c); }
		return;
	}
	if (xpc_get_type(ev) != XPC_TYPE_DICTIONARY) return;
	uint64_t action = xpc_dictionary_get_uint64(ev, "action");
	if (action == 6) forward(peer, ev);
	else if (action == 3) { if (!xpc_connection_get_context(peer)) subscribe(peer, ev); }
	else if (action != 1 && action != 2) {
		char *s = xpc_copy_description(ev);
		note("Unimplemented action %lld [%s]", (long long)action, s);
		free(s);
	}
}

int main(void)
{
	static const char *const names[NKEYS] = { "pid", "process", "uid", "processImagePath", "subsystem", "category" };
	for (int i = 0; i < NKEYS; i++) keys[i] = CFStringCreateWithCString(NULL, names[i], kCFStringEncodingUTF8);
	k_logical = CFSTR("logicalExp"); k_operator = CFSTR("operator"); k_subfilters = CFSTR("subfilters"); k_global = CFSTR("global");
	queue = dispatch_queue_create("com.apple.diagnosticd", NULL);
	boot_mode = atm_mode() & ~FLAG_STREAM;
	os_trace_set_mode(0x100);		// its own messages do not come back to it
	if (atm_mode() & FLAG_STREAM) {		// left by a diagnosticd that died
		note("Startup - clearing mode: 0x%x", FLAG_STREAM);
		set_mode(atm_mode() & ~FLAG_STREAM);
	}
	mkdir(_os_trace_prefsdir_path(), 0755);		// libsystem_trace's preference folder, where the filter is published
	post_filter();
	note("diagnosticd starting");
	signal(SIGTERM, SIG_IGN);
	dispatch_source_t term = dispatch_source_create(DISPATCH_SOURCE_TYPE_SIGNAL, SIGTERM, 0, queue);
	dispatch_source_set_event_handler(term, ^{
		while (clients) remove_client(clients);
		exit(0);
	});
	dispatch_activate(term);
	xpc_connection_t service = xpc_connection_create_mach_service("com.apple.diagnosticd", queue, XPC_CONNECTION_MACH_SERVICE_LISTENER);
	if (!service) { fprintf(stderr, "diagnosticd: failed to create mach service com.apple.diagnosticd\n"); return 70; }
	xpc_connection_set_event_handler(service, ^(xpc_object_t peer) {
		if (xpc_get_type(peer) != XPC_TYPE_CONNECTION) return;
		xpc_connection_set_target_queue(peer, queue);
		xpc_connection_set_event_handler(peer, ^(xpc_object_t ev) { peer_event(peer, ev); });
		xpc_connection_activate(peer);
	});
	xpc_connection_activate(service);
	dispatch_main();
}
