/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * containermanagerd for pearOS: the daemon of the containers (MobileContainerManager), wire compatible with the containermanagerd of macOS 26.7.2 for the
 * requests that libsystem_containermanager sends.  Mach service com.apple.containermanagerd (the user's instance; the Mac's root instance also serves
 * com.apple.containermanagerd.system).  A request is a dictionary with "Command" (uint64), "Platform", "PersonaKernelID" and the arguments of the command.
 *
 * Done: Command 38, container_create_or_lookup_app_group_path_by_app_group_identifier (the group container of ~/Library/Group Containers):
 *   request {Command 38, Identifier "group.x", Platform 1, PersonaKernelID 0xffffffff};
 *   reply   {ContainerIdentifier, ContainerUniquePathComponent, ContainerClass 7, ContainerUUID (xpc uuid), ContainerUID, ContainerPersonaUniqueString, ReplyCacheable true,
 *            ContainerMetadata {ContainerMetadataPath, ContainerMetadataExisted, ContainerMetadataTransient false, ContainerMetadataSandboxToken}}.
 * The group is made (common/mcm.c, the layout of containermanagerd) when the caller's entitlement com.apple.security.application-groups lists it; otherwise the folder is
 * not made and the reply has no sandbox token (what the Mac answers for a group that is not in the entitlement, measured).  The token is the Mac's extension of class
 * com.apple.sandbox.application-group for the caller's process.
 * Done: Command 39, the query behind the lookups of data containers (class 2, and the classes that keep data like it: 4, 6, 9, 11) and group containers (class 7):
 *   request {Command 39, Flags (bit 0: create), Platform, ContainerClass, IdentifiersArray, GroupIdentifiers, Explicit, PersonaKernelID, PrivateFlags};
 *   reply   {ReplyContainerSet (the "CSet" bytes, made with container_frozenset_create of libsystem_containermanager), ReplyContainerTokens (one string or null per
 *            container), ReplyFlags, ReplyGeneration, ReplyCacheable} or {ReplyErrorExtended {ErrorType, ErrorCategory 3, ErrorPOSIXErrno}, ReplyCacheable}.
 *   A program gets its own data container (identifier = its signing identifier) and the groups of its entitlement; anything else is error 55, classes not served 72.
 * Done: Command 32, container_copy_persona_unique_strings: {ReplyPersonaUniqueStringsArray [the user's persona], ReplyCacheable}.
 * Not done: every other command (bundle and system containers, delete, disk usage, the reference and info calls ...): the reply is the empty dictionary.
 * Evidence: docs development/SECINITD.md.
 */
typedef void *xpc_object_t;
typedef void *dq;
typedef unsigned long size_t;
typedef struct { unsigned int val[8]; } audit_token_t;

extern void xpc_connection_set_event_handler(xpc_object_t c, void (^h)(xpc_object_t));
extern xpc_object_t xpc_connection_create_mach_service(const char *name, dq q, unsigned long flags);
extern void xpc_connection_resume(xpc_object_t c);
extern void xpc_connection_send_message(xpc_object_t c, xpc_object_t m);
extern int xpc_connection_get_pid(xpc_object_t c);
extern unsigned int xpc_connection_get_euid(xpc_object_t c);
extern void xpc_connection_get_audit_token(xpc_object_t c, audit_token_t *t);
extern xpc_object_t xpc_dictionary_create_reply(xpc_object_t m);
extern xpc_object_t xpc_dictionary_create(const char *const *k, xpc_object_t *v, size_t n);
extern xpc_object_t xpc_dictionary_get_value(xpc_object_t d, const char *k);
extern const char *xpc_dictionary_get_string(xpc_object_t d, const char *k);
extern unsigned long xpc_dictionary_get_uint64(xpc_object_t d, const char *k);
extern void xpc_dictionary_set_bool(xpc_object_t d, const char *k, int v);
extern void xpc_dictionary_set_uint64(xpc_object_t d, const char *k, unsigned long v);
extern void xpc_dictionary_set_string(xpc_object_t d, const char *k, const char *v);
extern void xpc_dictionary_set_uuid(xpc_object_t d, const char *k, const unsigned char *u);
extern void xpc_dictionary_set_value(xpc_object_t d, const char *k, xpc_object_t v);
extern size_t xpc_array_get_count(xpc_object_t a);
extern const char *xpc_array_get_string(xpc_object_t a, size_t i);
extern xpc_object_t xpc_array_create(xpc_object_t *v, size_t n);
extern void xpc_array_append_value(xpc_object_t a, xpc_object_t v);
extern xpc_object_t xpc_string_create(const char *s);
extern xpc_object_t xpc_null_create(void);
extern xpc_object_t xpc_data_create(const void *p, size_t n);
extern int access(const char *path, int mode);
/* libsystem_containermanager: the objects and the set of a query reply, as Apple's daemon makes them */
extern void *container_object_create(const unsigned char *uuid, const char *identifier, unsigned long cls, unsigned int uid, const char *path,
    const char *unique_path_component, const char *persona, xpc_object_t info, const char *token, _Bool is_new, _Bool transient, const char *uma,
    const char *creator, unsigned long *error);
extern void *container_frozenset_create(unsigned int generation, void **objects, unsigned int count, _Bool path, _Bool uma, _Bool creator, void *allocator);
extern void container_frozenset_destroy(void *set);
extern void container_object_free(void *object);
extern xpc_object_t xpc_create_from_plist(const void *p, size_t n);
extern int xpc_bool_get_value(xpc_object_t b);
extern void xpc_release(xpc_object_t o);
extern void *xpc_get_type(xpc_object_t o);
extern const struct _xpc_type_s _xpc_type_connection, _xpc_type_dictionary, _xpc_type_array;
extern dq dispatch_queue_create(const char *label, void *attr);
extern void dispatch_main(void);
extern long write(int fd, const void *buf, size_t n);
extern void free(void *p);
extern int proc_pidpath(int pid, void *buf, unsigned int size);
extern int snprintf(char *, size_t, const char *, ...);
struct passwd { char *pw_name, *pw_passwd; unsigned int pw_uid, pw_gid; long pw_change; char *pw_class, *pw_gecos, *pw_dir, *pw_shell; long pw_expire; };
extern struct passwd *getpwuid(unsigned int uid);
extern char *sandbox_extension_issue_file_to_process(const char *ext_class, const char *path, unsigned int flags, audit_token_t token);

#include "../common/mcm.h"
#include "../common/csent.h"

static size_t slen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
static void out(const char *s) { write(2, s, slen(s)); }
static int streq(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }

/* is `group` in the application-groups entitlement of the program of pid */
static int
group_entitled(int pid, const char *group)
{
	char path[1024], ident[64];
	char *xml;
	xpc_object_t e, g;
	size_t i;
	int r = 0;

	if (proc_pidpath(pid, path, sizeof(path)) <= 0 || (xml = csent_xml(path, ident, sizeof(ident))) == 0) return (0);
	if ((e = xpc_create_from_plist(xml, slen(xml))) != 0) {
		if (xpc_get_type(e) == (void *)&_xpc_type_dictionary && (g = xpc_dictionary_get_value(e, "com.apple.security.application-groups")) != 0 && xpc_get_type(g) == (void *)&_xpc_type_array)
			for (i = 0; i < xpc_array_get_count(g); i++) { const char *s = xpc_array_get_string(g, i); if (s != 0 && streq(s, group)) r = 1; }
		xpc_release(e);
	}
	free(xml);
	return (r);
}

static void
uuid_bytes(const char *s, unsigned char *u)
{
	int i, n = 0;

	for (i = 0; s[i] && n < 16; i++) {
		int c = s[i], v;

		if (c == '-') continue;
		v = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : 0;
		if (s[i + 1] == 0) break;
		u[n++] = (unsigned char)(v << 4 | (s[i + 1] >= '0' && s[i + 1] <= '9' ? s[i + 1] - '0' : s[i + 1] >= 'A' && s[i + 1] <= 'F' ? s[i + 1] - 'A' + 10 : s[i + 1] - 'a' + 10));
		i++;
	}
}

static void
app_group(xpc_object_t peer, xpc_object_t m, xpc_object_t r)
{
	const char *id = xpc_dictionary_get_string(m, "Identifier");
	struct mcm_user u;
	struct passwd *pw;
	char path[1200], uuid[40], persona[48], *token = 0;
	unsigned char ub[16] = { 0 };
	int pid = xpc_connection_get_pid(peer), entitled, existed;
	audit_token_t tok;
	xpc_object_t md;

	if (id == 0 || id[0] == 0 || (pw = getpwuid(xpc_connection_get_euid(peer))) == 0) return;
	snprintf(u.home, sizeof(u.home), "%s", pw->pw_dir);
	u.uid = pw->pw_uid; u.gid = pw->pw_gid;
	entitled = group_entitled(pid, id);
	existed = mcm_group_exists(&u, id);
	snprintf(path, sizeof(path), "%s/Library/Group Containers/%s", u.home, id);
	if (entitled) {
		if (mcm_group_container(&u, id, id, path, sizeof(path)) != 0) return;
		xpc_connection_get_audit_token(peer, &tok);
		token = sandbox_extension_issue_file_to_process("com.apple.sandbox.application-group", path, 32, tok);
	}
	if (!mcm_container_uuid(path, uuid)) snprintf(uuid, sizeof(uuid), "00000000-0000-0000-0000-000000000000");
	uuid_bytes(uuid, ub);
	snprintf(persona, sizeof(persona), "FEEDEEEE-DDDD-CCCC-BBBB-%012X", u.uid);
	md = xpc_dictionary_create(0, 0, 0);
	xpc_dictionary_set_bool(md, "ContainerMetadataTransient", 0);
	xpc_dictionary_set_bool(md, "ContainerMetadataExisted", entitled ? existed : 1);
	if (token != 0) xpc_dictionary_set_string(md, "ContainerMetadataSandboxToken", token);
	xpc_dictionary_set_string(md, "ContainerMetadataPath", path);
	xpc_dictionary_set_value(r, "ContainerMetadata", md);
	xpc_release(md);
	xpc_dictionary_set_uuid(r, "ContainerUUID", ub);
	xpc_dictionary_set_uint64(r, "ContainerClass", 7);
	xpc_dictionary_set_bool(r, "ReplyCacheable", 1);
	xpc_dictionary_set_string(r, "ContainerPersonaUniqueString", persona);
	xpc_dictionary_set_uint64(r, "ContainerUID", u.uid);
	xpc_dictionary_set_string(r, "ContainerUniquePathComponent", id);
	xpc_dictionary_set_string(r, "ContainerIdentifier", id);
	free(token);
	out("containermanagerd: pid "); { char c[16]; snprintf(c, sizeof c, "%d", pid); out(c); } out(" group "); out(id); out(entitled ? " (entitled)\n" : " (not in its entitlement)\n");
}

static void
query_error(xpc_object_t r, unsigned long type)
{
	xpc_object_t e = xpc_dictionary_create(0, 0, 0);

	xpc_dictionary_set_uint64(e, "ErrorType", type);
	xpc_dictionary_set_uint64(e, "ErrorCategory", 3);
	xpc_dictionary_set_uint64(e, "ErrorPOSIXErrno", 0);
	xpc_dictionary_set_value(r, "ReplyErrorExtended", e);
	xpc_release(e);
	xpc_dictionary_set_bool(r, "ReplyCacheable", 1);
}

/* the application groups of the program's entitlement, a retained array or 0 */
static xpc_object_t
entitled_groups(int pid)
{
	char path[1024], ident[256];
	char *xml;
	xpc_object_t e, g, a = xpc_array_create(0, 0);
	size_t i;

	if (proc_pidpath(pid, path, sizeof(path)) <= 0 || (xml = csent_xml(path, ident, sizeof(ident))) == 0) return (a);
	if ((e = xpc_create_from_plist(xml, slen(xml))) != 0) {
		if (xpc_get_type(e) == (void *)&_xpc_type_dictionary && (g = xpc_dictionary_get_value(e, "com.apple.security.application-groups")) != 0 && xpc_get_type(g) == (void *)&_xpc_type_array)
			for (i = 0; i < xpc_array_get_count(g); i++) {
				const char *s = xpc_array_get_string(g, i);
				xpc_object_t v;

				if (s == 0) continue;
				v = xpc_string_create(s);
				xpc_array_append_value(a, v);
				xpc_release(v);
			}
		xpc_release(e);
	}
	free(xml);
	return (a);
}

#define QUERY_MAX 32

static void
query(xpc_object_t peer, xpc_object_t m, xpc_object_t r)
{
	unsigned long cls = xpc_dictionary_get_uint64(m, "ContainerClass"), flags = xpc_dictionary_get_uint64(m, "Flags"), why = 0;
	xpc_object_t ids = xpc_dictionary_get_value(m, "IdentifiersArray"), groups = 0, tokens;
	int pid = xpc_connection_get_pid(peer), create = flags & 1, sandboxed, any_token = 0, fail = 0;
	char ident[256], persona[48], path[1200], folder[1200], uuid[40];
	const char *own[1];
	void *objects[QUERY_MAX], *set;
	char *found_token[QUERY_MAX];
	unsigned int n = 0, i, count;
	struct mcm_user u;
	struct passwd *pw;
	audit_token_t tok;

	if (cls == 4 || cls == 6 || cls == 9 || cls == 11) cls = 2;
	if (cls == 10) { query_error(r, 55); return; }
	/* class 1, the app bundle containers: none are made here, so the answer is the empty set */
	if (cls != 1 && cls != 2 && cls != 7) { query_error(r, 72); return; }
	if ((pw = getpwuid(xpc_connection_get_euid(peer))) == 0 || !csent_identifier(pid, ident, sizeof(ident))) { query_error(r, 55); return; }
	snprintf(u.home, sizeof(u.home), "%s", pw->pw_dir);
	u.uid = pw->pw_uid; u.gid = pw->pw_gid;
	snprintf(persona, sizeof(persona), "FEEDEEEE-DDDD-CCCC-BBBB-%012X", u.uid);
	sandboxed = csent_bool(pid, "com.apple.security.app-sandbox");
	xpc_connection_get_audit_token(peer, &tok);
	if (cls == 7) {
		/* IdentifiersArray names the owner, which is the caller; GroupIdentifiers the groups, by default all of the entitlement */
		if (ids != 0 && xpc_get_type(ids) == (void *)&_xpc_type_array)
			for (i = 0; i < xpc_array_get_count(ids); i++)
				if (!streq(xpc_array_get_string(ids, i), ident)) { query_error(r, 55); return; }
		groups = entitled_groups(pid);
		if ((ids = xpc_dictionary_get_value(m, "GroupIdentifiers")) == 0) ids = groups;
	}
	own[0] = ident;
	count = ids != 0 && xpc_get_type(ids) == (void *)&_xpc_type_array ? (unsigned int)xpc_array_get_count(ids) : 1;
	if (count > QUERY_MAX) count = QUERY_MAX;
	for (i = 0; i < count && !fail; i++) {
		const char *id = ids != 0 ? xpc_array_get_string(ids, i) : own[0];
		char *token = 0;
		unsigned char ub[16] = { 0 };
		int existed, allowed = 0;
		size_t k;

		if (id == 0 || id[0] == 0) continue;
		if (cls == 1) { if (!streq(id, ident)) { fail = 55; break; } continue; }
		if (cls == 2) allowed = streq(id, ident);
		else for (k = 0; k < xpc_array_get_count(groups); k++) if (streq(id, xpc_array_get_string(groups, k))) allowed = 1;
		if (!allowed) { fail = 55; break; }
		if (cls == 7) snprintf(folder, sizeof(folder), "%s/Library/Group Containers/%s", u.home, id);
		else snprintf(folder, sizeof(folder), "%s/Library/Containers/%s", u.home, id);
		existed = access(folder, 0) == 0;
		if (!existed && !create) continue;
		if (cls == 7) {
			if (mcm_group_container(&u, id, ident, path, sizeof(path)) != 0) { fail = 72; break; }
			token = sandbox_extension_issue_file_to_process("com.apple.sandbox.application-group", path, 32, tok);
		} else {
			if (mcm_data_container(&u, id, path, sizeof(path)) != 0) { fail = 72; break; }
			if (sandboxed) token = sandbox_extension_issue_file_to_process("com.apple.sandbox.container", path, 32, tok);
		}
		if (!mcm_container_uuid(folder, uuid)) { free(token); continue; }
		uuid_bytes(uuid, ub);
		objects[n] = container_object_create(ub, id, cls, u.uid, path, id, persona, 0, token, !existed, 0, 0, 0, &why);
		if (objects[n] == 0) { free(token); continue; }
		found_token[n++] = token;
	}
	if (!fail && (set = container_frozenset_create(0, objects, n, 1, 0, 0, 0)) == 0) fail = 72;
	if (!fail) {
		/* the size of the set is its header's field at 16 */
		xpc_object_t d = xpc_data_create(set, ((const unsigned long *)set)[2]);

		xpc_dictionary_set_value(r, "ReplyContainerSet", d);
		xpc_release(d);
		container_frozenset_destroy(set);
		tokens = xpc_array_create(0, 0);
		for (i = 0; i < n; i++) {
			xpc_object_t t = found_token[i] != 0 ? xpc_string_create(found_token[i]) : xpc_null_create();

			if (found_token[i] != 0) any_token = 1;
			xpc_array_append_value(tokens, t);
			xpc_release(t);
		}
		xpc_dictionary_set_value(r, "ReplyContainerTokens", tokens);
		xpc_release(tokens);
		xpc_dictionary_set_uint64(r, "ReplyFlags", any_token ? 9 : 1);
		xpc_dictionary_set_uint64(r, "ReplyGeneration", 1000);	/* nothing is deleted or moved yet: the generation never changes */
		xpc_dictionary_set_bool(r, "ReplyCacheable", 1);
	} else query_error(r, (unsigned long)fail);
	for (i = 0; i < n; i++) { container_object_free(objects[i]); free(found_token[i]); }
	if (groups != 0) xpc_release(groups);
	out("containermanagerd: pid "); { char c[64]; snprintf(c, sizeof c, "%d query class %lu: %u containers, error %d\n", pid, cls, n, fail); out(c); }
}

/* Command 32: the persona of the caller's user (a desktop Mac has the primary one only) */
static void
personas(xpc_object_t peer, xpc_object_t r)
{
	char persona[48];
	xpc_object_t a = xpc_array_create(0, 0), s;

	snprintf(persona, sizeof(persona), "FEEDEEEE-DDDD-CCCC-BBBB-%012X", xpc_connection_get_euid(peer));
	s = xpc_string_create(persona);
	xpc_array_append_value(a, s);
	xpc_release(s);
	xpc_dictionary_set_value(r, "ReplyPersonaUniqueStringsArray", a);
	xpc_release(a);
	xpc_dictionary_set_bool(r, "ReplyCacheable", 1);
}

static void
handle(xpc_object_t peer, xpc_object_t m)
{
	xpc_object_t r;
	unsigned long cmd;

	if (xpc_get_type(m) != (void *)&_xpc_type_dictionary) return;
	if ((r = xpc_dictionary_create_reply(m)) == 0) return;
	cmd = xpc_dictionary_get_uint64(m, "Command");
	if (cmd == 38) app_group(peer, m, r);
	else if (cmd == 39) query(peer, m, r);
	else if (cmd == 32) personas(peer, r);
	else { char c[48]; snprintf(c, sizeof c, "%lu", cmd); out("containermanagerd: command "); out(c); out(": empty answer\n"); }
	xpc_connection_send_message(peer, r);
	xpc_release(r);
}

int
main(int argc, char **argv)
{
	const char *name = "com.apple.containermanagerd";
	dq q;
	xpc_object_t svc;

	if (argc >= 2 && argv[1][0] == 'n' && argv[1][1] == 'a' && argv[1][2] == 'm' && argv[1][3] == 'e' && argv[1][4] == '=') name = argv[1] + 5;
	q = dispatch_queue_create("com.apple.containermanagerd", 0);
	svc = xpc_connection_create_mach_service(name, q, 1);
	xpc_connection_set_event_handler(svc, ^(xpc_object_t peer) {
		if (xpc_get_type(peer) != (void *)&_xpc_type_connection) return;	/* an error of the listener: only connections are taken */
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) { handle(peer, m); });
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(svc);
	out("containermanagerd: serving "); out(name); out("\n");
	dispatch_main();
	return (0);
}
