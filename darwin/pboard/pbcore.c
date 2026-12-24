/* SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * pboard protocol core.  Wire (decompiled from CoreFoundation 5026.6.7.5 of macOS 26.7.2: the client side __CFPBXPCSendMessageWithReply(Sync),
 * _onqueue_CFPasteboardSetupInstance, BeginGeneration, UpdateCacheCounts, RebuildCacheIfNecessary, FlushLocalEntriesIfNecessary, MarkLocalChange,
 * -[_CFPasteboardEntry requestDataForPasteboard:...], __CFPasteboardDeallocate and the server side -[_CFPasteboardStore handle*:]):
 *
 *   every request: {"com.apple.pboard.message": "<command>", "com.apple.pboard.pboardName": <string>, "com.apple.pboard.uuid": <xpc uuid>}
 *   create            -> reply {uuid (the pasteboard's), generation i64, change i64, isOwner bool}
 *   get-counts        -> reply {generation u64, change u64, error i64}
 *   begin-generation  -> reply {generation u64, change u64}            (a new generation: the entries of the old one go away, the sender owns it)
 *   register-entries  {generation u64, change u64, entry-array [entry]} -> reply {change u64}
 *   has-entries       {generation u64}                                  (no reply: the owner holds entries it has not registered yet)
 *   refresh-cache     {change u64, includeAvailableData bool} -> reply {generation, change, entry-array [entry]}
 *   request-data      {entry {flavorName, identifier}, generation u64} -> reply {entry (with data), error i64}
 *   barrier           -> reply {}
 *   release           (no reply: the client dropped its CFPasteboardRef)
 *   entry = {flavorName string, identifier i64, hidden bool, dataflags u64, promise bool, uuid (promise id), data xpc_data}
 *   daemon -> client (no reply): {message: "com.apple.pboard.flush-entries" | "invalidate-cache" | "fulfill-promise", uuid, pboardName, generation, ...}
 * NOT decompiled yet (bare table, see below): make-generation-local, expiration and history
 * flags, paste verification tokens, detect-*, restrict-extension, unique-promise-file, approval dialogs, sandbox extensions.
 * Our own code (BSD-2-Clause). */
#include "pbcore.h"

typedef unsigned long size_t;
typedef void *dq;
extern void *malloc(size_t);
extern void *calloc(size_t, size_t);
extern void *realloc(void *, size_t);
extern void free(void *);
extern void *memcpy(void *, const void *, size_t);
extern int memcmp(const void *, const void *, size_t);
extern int strcmp(const char *, const char *);
extern int strncmp(const char *, const char *, size_t);
extern size_t strlen(const char *);
extern char *strdup(const char *);
extern void arc4random_buf(void *, size_t);
extern int dprintf(int fd, const char *fmt, ...);

extern xpc_object_t xpc_retain(xpc_object_t o);
extern void xpc_release(xpc_object_t o);
extern xpc_object_t xpc_dictionary_create(const char *const *k, const xpc_object_t *v, size_t n);
extern xpc_object_t xpc_dictionary_create_reply(xpc_object_t m);
extern xpc_object_t xpc_dictionary_get_remote_connection(xpc_object_t m);
extern const char *xpc_dictionary_get_string(xpc_object_t d, const char *k);
extern long xpc_dictionary_get_int64(xpc_object_t d, const char *k);
extern unsigned long xpc_dictionary_get_uint64(xpc_object_t d, const char *k);
extern _Bool xpc_dictionary_get_bool(xpc_object_t d, const char *k);
extern xpc_object_t xpc_dictionary_get_value(xpc_object_t d, const char *k);
extern xpc_object_t xpc_dictionary_get_array(xpc_object_t d, const char *k);
extern xpc_object_t xpc_dictionary_get_dictionary(xpc_object_t d, const char *k);
extern const unsigned char *xpc_dictionary_get_uuid(xpc_object_t d, const char *k);
extern void xpc_dictionary_set_value(xpc_object_t d, const char *k, xpc_object_t v);
extern void xpc_dictionary_set_string(xpc_object_t d, const char *k, const char *v);
extern void xpc_dictionary_set_int64(xpc_object_t d, const char *k, long v);
extern void xpc_dictionary_set_uint64(xpc_object_t d, const char *k, unsigned long v);
extern void xpc_dictionary_set_bool(xpc_object_t d, const char *k, _Bool v);
extern void xpc_dictionary_set_uuid(xpc_object_t d, const char *k, const unsigned char *u);
extern xpc_object_t xpc_array_create(const xpc_object_t *o, size_t n);
extern void xpc_array_append_value(xpc_object_t a, xpc_object_t v);
extern size_t xpc_array_get_count(xpc_object_t a);
extern xpc_object_t xpc_array_get_value(xpc_object_t a, size_t i);
extern xpc_object_t xpc_data_create(const void *b, size_t n);
extern size_t xpc_data_get_length(xpc_object_t d);
extern const void *xpc_data_get_bytes_ptr(xpc_object_t d);
extern void xpc_connection_send_message(xpc_object_t c, xpc_object_t m);
extern int xpc_connection_get_pid(xpc_object_t c);
extern void xpc_connection_cancel(xpc_object_t c);

#define K_MSG   "com.apple.pboard.message"
#define K_NAME  "com.apple.pboard.pboardName"
#define K_UUID  "com.apple.pboard.uuid"
#define K_GEN   "com.apple.pboard.generation"
#define K_CHG   "com.apple.pboard.change"
#define K_ERR   "com.apple.pboard.error"
#define K_OWN   "com.apple.pboard.isOwner"
#define K_ENT   "com.apple.pboard.entry"
#define K_ENTS  "com.apple.pboard.entry-array"
#define K_INCL  "com.apple.pboard.includeAvailableData"
#define K_EUUID "com.apple.pboard.entry-uuid"

static int verbose;
void pb_set_verbose(int v) { verbose = v; }
#define LOG(...) do { if (verbose) dprintf(2, "pboard: " __VA_ARGS__); } while (0)

typedef struct entry {
	long id;			/* item identifier */
	char *flavor;
	xpc_object_t data;		/* xpc_data or 0 (a promise that was not fulfilled yet) */
	unsigned long flags;
	_Bool hidden, promise, has_uuid;
	unsigned char uuid[16];
} entry;

typedef struct client { xpc_object_t conn; struct client *next; } client;

typedef struct waiter { xpc_object_t msg; unsigned long gen; struct waiter *next; } waiter;

typedef struct store {
	char *name;
	unsigned long generation, change;
	xpc_object_t owner;		/* the connection that began the current generation */
	_Bool owner_pending;		/* has-entries seen, register-entries not yet */
	entry *e; size_t n, cap;
	unsigned char owner_uuid[16];	/* the instance of the owner that began the generation */
	/* the CFPasteboardRefs that look at the store (they get invalidations): each create is given its own uuid, which every later message of that
	 * ref carries and every message to it names (Apple's server: _CFPasteboardClientInstanceID) */
	struct user { xpc_object_t conn; unsigned char uuid[16]; } *users; size_t nusers;
	waiter *wait;
	struct store *next;
} store;

static store *stores;
static void ask_flush(store *s, void (*done)(void *, xpc_object_t), void *ctx);
static client *clients;

/* the change count is a random number: Apple gives a new one to every generation (measured, pbwire) */
static unsigned long
new_change(void)
{
	unsigned int v;

	do arc4random_buf(&v, sizeof v); while (v == 0);
	return v;
}

static store *
store_find(const char *name, _Bool make)
{
	store *s;

	for (s = stores; s; s = s->next) if (!strcmp(s->name, name)) return s;
	if (!make) return 0;
	s = calloc(1, sizeof *s);
	s->name = strdup(name);
	s->generation = 0; s->change = new_change();	/* Apple (measured): a fresh store is at generation 0 with a random change count */
	s->next = stores; stores = s;
	return s;
}

static void
entry_free(entry *e)
{
	free(e->flavor);
	if (e->data) xpc_release(e->data);
}
static void
store_clear(store *s)
{
	size_t i;

	for (i = 0; i < s->n; i++) entry_free(&s->e[i]);
	s->n = 0;
}
static void
random_uuid(unsigned char *u)
{
	arc4random_buf(u, 16);
	u[6] = (u[6] & 0x0f) | 0x40; u[8] = (u[8] & 0x3f) | 0x80;	/* a version 4 UUID */
}
static _Bool
same_uuid(const unsigned char *a, const unsigned char *b)
{
	return a && b && !memcmp(a, b, 16);
}
static void
store_user(store *s, xpc_object_t c, const unsigned char *u)
{
	size_t i;

	for (i = 0; i < s->nusers; i++) if (s->users[i].conn == c && (!u || same_uuid(s->users[i].uuid, u))) return;
	s->users = realloc(s->users, (s->nusers + 1) * sizeof *s->users);
	s->users[s->nusers].conn = xpc_retain(c);
	if (u) memcpy(s->users[s->nusers].uuid, u, 16); else random_uuid(s->users[s->nusers].uuid);
	s->nusers++;
}
/* the CFPasteboardRef `u` of this connection is gone (release); u = 0: the connection is */
static void
store_unuse(store *s, xpc_object_t c, const unsigned char *u)
{
	size_t i, left = 0;

	for (i = 0; i < s->nusers;) {
		if (s->users[i].conn != c || (u && !same_uuid(s->users[i].uuid, u))) { left += s->users[i].conn == c; i++; continue; }
		xpc_release(c);
		s->users[i] = s->users[--s->nusers];
	}
	if (s->owner == c && !left) { xpc_release(c); s->owner = 0; s->owner_pending = 0; }
}
static void
store_owner(store *s, xpc_object_t c, const unsigned char *u)
{
	if (s->owner != c) { if (s->owner) xpc_release(s->owner); s->owner = xpc_retain(c); }
	if (u) memcpy(s->owner_uuid, u, 16);
}

static entry *
store_entry(store *s, long id, const char *flavor)
{
	size_t i;

	for (i = 0; i < s->n; i++) if (s->e[i].id == id && !strcmp(s->e[i].flavor, flavor)) return &s->e[i];
	return 0;
}

/* an entry as it travels: metadata always, the data only when asked */
static xpc_object_t
entry_to_xpc(const entry *e, _Bool with_data)
{
	xpc_object_t d = xpc_dictionary_create(0, 0, 0);

	xpc_dictionary_set_string(d, "flavorName", e->flavor);
	xpc_dictionary_set_bool(d, "hidden", e->hidden);
	xpc_dictionary_set_int64(d, "identifier", e->id);
	if (e->flags) xpc_dictionary_set_uint64(d, "dataflags", e->flags);	/* Apple leaves out keys that are at their default (measured) */
	if (e->promise) xpc_dictionary_set_bool(d, "promise", 1);
	if (e->has_uuid) xpc_dictionary_set_uuid(d, "uuid", e->uuid);
	if (with_data && e->data) xpc_dictionary_set_value(d, "data", e->data);
	return d;
}

/* store a decoded entry into the current generation (replaces the same item / flavor) */
static void
store_put(store *s, xpc_object_t d)
{
	const char *flavor = xpc_dictionary_get_string(d, "flavorName");
	xpc_object_t idv = xpc_dictionary_get_value(d, "identifier"), data = xpc_dictionary_get_value(d, "data");
	const unsigned char *u = xpc_dictionary_get_uuid(d, "uuid");
	long id = xpc_dictionary_get_int64(d, "identifier");
	entry *e;

	LOG("entry '%s' id %ld data %s promise %d uuid %s flags %lu\n", flavor ? flavor : "?", id, data ? "yes" : "no", (int)xpc_dictionary_get_bool(d, "promise"), u ? "yes" : "no", (unsigned long)xpc_dictionary_get_uint64(d, "dataflags"));
	if (!flavor || !idv) { LOG("failed to decode entry\n"); return; }
	if ((e = store_entry(s, id, flavor)) == 0) {
		if (s->n == s->cap) { s->cap = s->cap ? s->cap * 2 : 8; s->e = realloc(s->e, s->cap * sizeof *s->e); }
		e = &s->e[s->n++];
		e->flavor = strdup(flavor); e->id = id; e->data = 0;
	}
	if (data) { if (e->data) xpc_release(e->data); e->data = xpc_retain(data); }
	e->flags = xpc_dictionary_get_uint64(d, "dataflags");
	e->hidden = xpc_dictionary_get_bool(d, "hidden");
	e->promise = xpc_dictionary_get_bool(d, "promise") && !e->data;
	e->has_uuid = u != 0;
	if (u) memcpy(e->uuid, u, 16);
}

static void
tell(xpc_object_t conn, const unsigned char *uuid, store *s, const char *cmd, unsigned long gen)
{
	xpc_object_t m = xpc_dictionary_create(0, 0, 0);

	xpc_dictionary_set_string(m, K_MSG, cmd);
	if (strcmp(cmd, "com.apple.pboard.invalidate-cache") && strcmp(cmd, "com.apple.pboard.invalidate-entries")) xpc_dictionary_set_string(m, K_NAME, s->name);	/* Apple's invalidations carry only message, uuid, generation (+ nonowner) (measured) */
	if (!strcmp(cmd, "com.apple.pboard.invalidate-entries")) xpc_dictionary_set_bool(m, "com.apple.pboard.nonowner", 0);
	xpc_dictionary_set_uuid(m, K_UUID, uuid);
	if (!strcmp(cmd, "com.apple.pboard.flush-entries")) xpc_dictionary_set_int64(m, K_GEN, gen);	/* the client reads this one as int64 */
	else xpc_dictionary_set_uint64(m, K_GEN, gen);
	xpc_connection_send_message(conn, m);
	xpc_release(m);
}
static void
entries_changed(store *s, xpc_object_t from, const unsigned char *except)
{
	size_t i;

	for (i = 0; i < s->nusers; i++) if (s->users[i].conn != from || (except && !same_uuid(s->users[i].uuid, except))) tell(s->users[i].conn, s->users[i].uuid, s, "com.apple.pboard.invalidate-entries", s->generation);
}
static void
invalidate_all(store *s)
{
	size_t i;

	for (i = 0; i < s->nusers; i++) tell(s->users[i].conn, s->users[i].uuid, s, "com.apple.pboard.invalidate-cache", s->generation);
}

static xpc_object_t
reply_for(xpc_object_t msg)
{
	return xpc_dictionary_create_reply(msg);
}
static void
send_reply(xpc_object_t r)
{
	if (!r) return;
	xpc_connection_send_message(xpc_dictionary_get_remote_connection(r), r);
	xpc_release(r);
}

static void
fill_entries(xpc_object_t r, store *s, _Bool with_data)
{
	xpc_object_t a = xpc_array_create(0, 0);
	size_t i;

	for (i = 0; i < s->n; i++) {
		xpc_object_t d = entry_to_xpc(&s->e[i], with_data);

		xpc_array_append_value(a, d);
		xpc_release(d);
	}
	xpc_dictionary_set_value(r, K_ENTS, a);
	xpc_release(a);
}

static void handle(xpc_object_t conn, xpc_object_t msg, _Bool replayed);

/* a promise whose owner was asked for the data: the reader's request waits for the owner's reply */
typedef struct asked { xpc_object_t msg; store *s; unsigned long gen; long id; char *flavor; } asked;
/* Apple's server invalidates the connection of a malformed request (the client's reply is an XPC error) */
static void pb_drop(xpc_object_t conn) { xpc_connection_cancel(conn); }

/* a request that needs the owner's entries first waits until register-entries comes (or the owner goes away) */
static void
defer(store *s, xpc_object_t msg, const entry *promise)
{
	waiter *w = calloc(1, sizeof *w), **p;

	w->msg = xpc_retain(msg);
	for (p = &s->wait; *p; p = &(*p)->next) ;
	*p = w;
	if (promise && promise->has_uuid && s->owner) {
		/* measured (pbwire 3, Apple's server): the owner is sent {message fulfill-promise, entry-uuid} and nothing else */
		xpc_object_t m = xpc_dictionary_create(0, 0, 0);

		xpc_dictionary_set_string(m, K_MSG, "com.apple.pboard.fulfill-promise");
		xpc_dictionary_set_uuid(m, "com.apple.pboard.entry-uuid", promise->uuid);
		xpc_connection_send_message(s->owner, m);
		xpc_release(m);
	} else if (s->owner) tell(s->owner, s->owner_uuid, s, "com.apple.pboard.flush-entries", s->generation);
	LOG("%s: request waits for the owner's entries\n", s->name);
}
static void
run_waiters(store *s)
{
	waiter *w = s->wait;

	s->wait = 0;
	while (w) {
		waiter *n = w->next;

		handle(xpc_dictionary_get_remote_connection(w->msg), w->msg, 1);
		xpc_release(w->msg);
		free(w);
		w = n;
	}
}

static void
fulfilled(void *ctx, xpc_object_t reply)
{
	asked *k = ctx;
	entry *e = k->gen == k->s->generation ? store_entry(k->s, k->id, k->flavor) : 0;
	xpc_object_t r = reply_for(k->msg);

	(void)reply;	/* what counts is whether the data is here now: the register-entries came before the reply */
	if (!r) ;
	else if (!e) xpc_dictionary_set_int64(r, K_ERR, -6);
	else if (!e->data) xpc_dictionary_set_int64(r, K_ERR, -11);
	else {
		xpc_object_t d = entry_to_xpc(e, 1);

		xpc_dictionary_set_value(r, K_ENT, d);
		xpc_release(d);
	}
	send_reply(r);
	xpc_release(k->msg);
	free(k->flavor);
	free(k);
}

/* resolve-pboard-promises / resolve-all-promises: an owner that has only announced its entries (has-entries) is asked to register them first
 * (flush-entries, which it answers when it has), then for every promise; the caller is answered when all have replied */
typedef struct group { xpc_object_t msg; int left; } group;
static void
group_done(void *ctx, xpc_object_t reply)
{
	group *g = ctx;

	(void)reply;
	if (--g->left) return;
	send_reply(reply_for(g->msg));
	xpc_release(g->msg);
	free(g);
}
static _Bool
has_promises(const store *s)
{
	size_t i;

	for (i = 0; i < s->n; i++) if (s->e[i].promise && !s->e[i].data && s->e[i].has_uuid) return 1;
	return 0;
}
static void
ask_promises(store *s, group *g)
{
	size_t i;

	if (!s->owner) return;
	for (i = 0; i < s->n; i++) {
		entry *e = &s->e[i];
		xpc_object_t m;

		if (!e->promise || e->data || !e->has_uuid) continue;
		m = xpc_dictionary_create(0, 0, 0);
		xpc_dictionary_set_string(m, K_MSG, "com.apple.pboard.fulfill-promise");
		xpc_dictionary_set_uuid(m, "com.apple.pboard.entry-uuid", e->uuid);
		g->left++;
		pb_ask_peer(s->owner, m, group_done, g);
		xpc_release(m);
	}
}
typedef struct flushing { group *g; store *s; } flushing;
static void
flushed(void *ctx, xpc_object_t reply)
{
	flushing *f = ctx;

	ask_promises(f->s, f->g);
	group_done(f->g, reply);
	free(f);
}
static void
resolve_store(store *s, group *g)
{
	if (s->owner && s->owner_pending) {
		flushing *f = calloc(1, sizeof *f);

		f->g = g; f->s = s;
		g->left++;
		ask_flush(s, flushed, f);
	} else ask_promises(s, g);
}
/* s = 0: every pasteboard this connection owns */
static void
resolve(xpc_object_t conn, xpc_object_t msg, store *s)
{
	group *g = calloc(1, sizeof *g);
	store *t;

	g->msg = xpc_retain(msg);
	g->left = 1;
	if (s) resolve_store(s, g);
	else for (t = stores; t; t = t->next) if (t->owner == conn) resolve_store(t, g);
	group_done(g, 0);
}

/* a request about entries the owner has only announced (has-entries): the owner is asked to register them (flush-entries, answered when it has),
 * then the request is handled (Apple's server: flushOwnerChangesIfNecessaryInResponseToMessage) */
typedef struct held { xpc_object_t conn, msg; } held;
static void
owner_flushed(void *ctx, xpc_object_t reply)
{
	held *h = ctx;

	(void)reply;	/* also when the owner dropped the message: answer with what there is */
	handle(h->conn, h->msg, 1);
	xpc_release(h->conn);
	xpc_release(h->msg);
	free(h);
}
static void
ask_flush(store *s, void (*done)(void *, xpc_object_t), void *ctx)
{
	xpc_object_t m = xpc_dictionary_create(0, 0, 0);

	xpc_dictionary_set_string(m, K_MSG, "com.apple.pboard.flush-entries");
	xpc_dictionary_set_string(m, K_NAME, s->name);
	xpc_dictionary_set_uuid(m, K_UUID, s->owner_uuid);
	xpc_dictionary_set_int64(m, K_GEN, s->generation);	/* the client reads this one as int64 */
	pb_ask_peer(s->owner, m, done, ctx);
	xpc_release(m);
}

static void
handle(xpc_object_t conn, xpc_object_t msg, _Bool replayed)
{
	const char *cmd = xpc_dictionary_get_string(msg, K_MSG), *name = xpc_dictionary_get_string(msg, K_NAME);
	const unsigned char *me = xpc_dictionary_get_uuid(msg, K_UUID);
	store *s;
	xpc_object_t r;

	if (cmd && !strcmp(cmd, "com.apple.pboard.resolve-all-promises")) {	/* the only message about no particular pasteboard */
		resolve(conn, msg, 0);
		return;
	}
	if (!cmd || !name) { LOG("message without command or pasteboard name\n"); return; }
	LOG("%s '%s' from pid %d\n", cmd, name, xpc_connection_get_pid(conn));
	s = store_find(name, !strcmp(cmd, "com.apple.pboard.create"));
	if (!s) { if (!strcmp(cmd, "com.apple.pboard.release")) return; s = store_find(name, 1); }	/* a client that outlived the daemon asks again */
	if (!strcmp(cmd, "com.apple.pboard.create")) {
		unsigned char u[16];

		random_uuid(u);
		store_user(s, conn, u);
		r = reply_for(msg);
		xpc_dictionary_set_uuid(r, K_UUID, u);
		xpc_dictionary_set_uint64(r, K_GEN, s->generation);
		xpc_dictionary_set_uint64(r, K_CHG, s->change);
		xpc_dictionary_set_bool(r, K_OWN, s->owner == conn || s->generation == 0);	/* measured: true for the first client of a fresh store; later creators: not measured */
		send_reply(r);
		return;
	}
	if (strcmp(cmd, "com.apple.pboard.release")) store_user(s, conn, me);
	if (!replayed && s->owner && s->owner_pending && s->owner != conn
	    && (!strcmp(cmd, "com.apple.pboard.refresh-cache") || !strcmp(cmd, "com.apple.pboard.request-data"))) {
		held *h = calloc(1, sizeof *h);

		h->conn = xpc_retain(conn); h->msg = xpc_retain(msg);
		ask_flush(s, owner_flushed, h);
		return;
	}
	if (!strcmp(cmd, "com.apple.pboard.get-counts")) {
		r = reply_for(msg);
		xpc_dictionary_set_uint64(r, K_GEN, s->generation);
		xpc_dictionary_set_uint64(r, K_CHG, s->change);
		send_reply(r);
	} else if (!strcmp(cmd, "com.apple.pboard.begin-generation")) {
		store_clear(s);
		s->generation++; s->change = new_change(); s->owner_pending = 0;
		store_owner(s, conn, me);
		invalidate_all(s);	/* measured: every client, the sender too, hears it before the reply */
		r = reply_for(msg);
		xpc_dictionary_set_uint64(r, K_GEN, s->generation);
		xpc_dictionary_set_uint64(r, K_CHG, s->change);
		send_reply(r);
		run_waiters(s);
	} else if (!strcmp(cmd, "com.apple.pboard.has-entries")) {
		if (xpc_dictionary_get_uint64(msg, K_GEN) == s->generation) {
			store_owner(s, conn, me);
			s->owner_pending = 1;
			entries_changed(s, conn, me);	/* measured: the other clients hear invalidate-entries, nobody waits and the owner gets no flush request */
		}
	} else if (!strcmp(cmd, "com.apple.pboard.register-entries")) {
		unsigned long gen = xpc_dictionary_get_uint64(msg, K_GEN);
		xpc_object_t a = xpc_dictionary_get_array(msg, K_ENTS);
		size_t i, n = a ? xpc_array_get_count(a) : 0, did = 0;

		if (gen == s->generation) {
			_Bool was_pending = s->owner == conn && s->owner_pending;

			for (i = 0; i < n; i++) { store_put(s, xpc_array_get_value(a, i)); did++; }
			if (s->owner == conn) s->owner_pending = 0;
			if (was_pending) entries_changed(s, conn, me);	/* measured: after has-entries the register-entries is announced; a plain one (also the data of a promise) is not (pbwire 3) */
		}
		LOG("%s: registered %zu of %zu entries for generation %lu (store is at %lu)\n", name, did, n, gen, s->generation);
		r = reply_for(msg);	/* measured: the reply is empty, also for a stale generation */
		send_reply(r);
		run_waiters(s);
	} else if (!strcmp(cmd, "com.apple.pboard.refresh-cache")) {
		r = reply_for(msg);
		xpc_dictionary_set_uint64(r, K_GEN, s->generation);
		xpc_dictionary_set_uint64(r, K_CHG, s->change);
		fill_entries(r, s, xpc_dictionary_get_bool(msg, K_INCL));
		send_reply(r);
	} else if (!strcmp(cmd, "com.apple.pboard.request-data")) {
		xpc_object_t q = xpc_dictionary_get_dictionary(msg, K_ENT);
		const char *flavor = q ? xpc_dictionary_get_string(q, "flavorName") : 0;
		entry *e = flavor ? store_entry(s, xpc_dictionary_get_int64(q, "identifier"), flavor) : 0;
		unsigned long gen = xpc_dictionary_get_uint64(msg, K_GEN);

		/* a promise whose data the owner has not given yet: ask the owner to flush and wait (the flush-entries push is from the decompiled
		 * client, not measured on Apple's server) */
		if (!replayed && e && e->promise && !e->data && s->owner && s->owner != conn && e->has_uuid) {
			/* Apple's server sends the owner fulfill-promise {entry-uuid} (measured, pbwire 3) as a message that wants a reply: the owner's
			 * CoreFoundation registers the data and replies {success}; the reader is answered then (measured: a reader of Apple's pboard
			 * gets the data of a live owner).  An owner that drops the message: -11. */
			xpc_object_t m = xpc_dictionary_create(0, 0, 0);
			asked *k = calloc(1, sizeof *k);

			xpc_dictionary_set_string(m, K_MSG, "com.apple.pboard.fulfill-promise");
			xpc_dictionary_set_uuid(m, "com.apple.pboard.entry-uuid", e->uuid);
			k->msg = xpc_retain(msg); k->s = s; k->gen = s->generation; k->id = e->id; k->flavor = strdup(e->flavor);
			pb_ask_peer(s->owner, m, fulfilled, k);
			xpc_release(m);
			return;
		}
		if (!replayed && e && e->promise && !e->data && s->owner && s->owner != conn) { defer(s, msg, 0); return; }
		r = reply_for(msg);
		if (gen != s->generation) xpc_dictionary_set_int64(r, K_ERR, -6);	/* measured: wrong generation -6, unknown flavor -9 (names not known) */
		else if (!e || !e->data) xpc_dictionary_set_int64(r, K_ERR, -9);
		else {
			xpc_object_t d = entry_to_xpc(e, 1);

			xpc_dictionary_set_value(r, K_ENT, d);	/* measured: no error key on success */
			xpc_release(d);
		}
		send_reply(r);
	} else if (!strcmp(cmd, "com.apple.pboard.get-is-excluded-from-history") || !strcmp(cmd, "com.apple.pboard.get-paste-source")) {
		/* measured: wrong (missing) generation -6; with the right one get-is-excluded-from-history answers {isExcluded false} and get-paste-source -10
		 * (no source recorded; what a recorded one looks like is not known: only an entitled client can record it) */
		_Bool ex = !strcmp(cmd, "com.apple.pboard.get-is-excluded-from-history");

		r = reply_for(msg);
		if (xpc_dictionary_get_uint64(msg, K_GEN) != s->generation) xpc_dictionary_set_int64(r, K_ERR, -6);
		else if (ex) xpc_dictionary_set_bool(r, "com.apple.pboard.isExcluded", 0);
		else xpc_dictionary_set_int64(r, K_ERR, -21);	/* measured live: -21 for a client without Apple's entitlement (pbwire's in-process server, which trusts itself, says -10) */
		send_reply(r);
	} else if (!strcmp(cmd, "com.apple.pboard.restrict-extension") || !strcmp(cmd, "com.apple.pboard.restrict-extension-process")) {
		/* measured: wrong (missing) generation -6; with the right one {error 0} (the key is present, value 0) whatever url / pid / entry is sent.  What
		 * the sandbox extension does is not modelled (pearOS has no sandbox extensions). */
		r = reply_for(msg);
		xpc_dictionary_set_int64(r, K_ERR, xpc_dictionary_get_uint64(msg, K_GEN) != s->generation ? -6 : 0);
		send_reply(r);
	} else if (!strcmp(cmd, "com.apple.pboard.set-data-flags")) {
		/* measured (pbwire apple set-data-flags entry=e:FLAVOR generation=g:0): no entry -5, wrong generation -6, unknown flavor -9; on success the reply has
		 * only a new random change count, which the store keeps (get-counts returns it).  The flags are not visible in refresh-cache whatever key carries them
		 * (entry.dataflags, dataflags, flags tried), so nothing is stored. */
		xpc_object_t q = xpc_dictionary_get_dictionary(msg, K_ENT);
		const char *flavor = q ? xpc_dictionary_get_string(q, "flavorName") : 0;
		unsigned long gen = xpc_dictionary_get_uint64(msg, K_GEN);

		r = reply_for(msg);
		if (!q) xpc_dictionary_set_int64(r, K_ERR, -5);
		else if (gen != s->generation) xpc_dictionary_set_int64(r, K_ERR, -6);
		else if (!flavor || !store_entry(s, xpc_dictionary_get_int64(q, "identifier"), flavor)) xpc_dictionary_set_int64(r, K_ERR, -9);
		else { s->change = new_change(); xpc_dictionary_set_uint64(r, K_CHG, s->change); }
		send_reply(r);
	} else if (!strcmp(cmd, "com.apple.pboard.resolve-pboard-promises")) {
		/* Apple's client sends only the name and the uuid; a pasteboard with nothing promised: -11 (measured) */
		if (!has_promises(s) && !s->owner_pending) {
			r = reply_for(msg);
			xpc_dictionary_set_int64(r, K_ERR, -11);
			send_reply(r);
		} else resolve(conn, msg, s);
	} else if (!strcmp(cmd, "com.apple.pboard.barrier")) {
		r = reply_for(msg);
		send_reply(r);
	} else if (!strcmp(cmd, "com.apple.pboard.release")) {
		store_unuse(s, conn, me);
	} else {
		/* the other commands: arguments not decompiled.  What Apple's server answers to each one sent bare, on a store with entries (pbwire apple CMD,
		 * macOS 26.7.2): a table of error numbers, or the connection is dropped (the message is malformed for it).  Full semantics are future work. */
		static const struct { const char *cmd; int err; } bare[] = {
			{ "unique-promise-file", 0 },
			{ "resolve-pboard-promises", -11 }, 
			{ "detect-patterns", -10 }, { "detect-values", -10 }, { "detect-metadata", -10 }, { 0, 0 } };
		const char *c = cmd + (strlen(cmd) > 17 ? 17 : strlen(cmd));
		int i;

		for (i = 0; bare[i].cmd; i++) if (!strcmp(c, bare[i].cmd)) break;
		LOG("%s: not implemented, bare answer of Apple's table\n", cmd);
		if (!bare[i].cmd || strncmp(cmd, "com.apple.pboard.", 17)) { pb_drop(conn); return; }
		r = reply_for(msg);
		if (r) {
			if (bare[i].err) xpc_dictionary_set_int64(r, K_ERR, bare[i].err);
			send_reply(r);
		}
	}
}

void
pb_client_new(xpc_object_t conn)
{
	client *c = calloc(1, sizeof *c);

	c->conn = xpc_retain(conn);
	c->next = clients; clients = c;
}
void
pb_client_message(xpc_object_t conn, xpc_object_t msg)
{
	handle(conn, msg, 0);
}
void
pb_client_gone(xpc_object_t conn)
{
	store *s;
	client **p;

	for (s = stores; s; s = s->next) {
		_Bool was_owner = s->owner == conn;

		store_unuse(s, conn, 0);
		if (was_owner) run_waiters(s);
	}
	for (p = &clients; *p; p = &(*p)->next) if ((*p)->conn == conn) { client *d = *p; *p = d->next; xpc_release(d->conn); free(d); break; }
}
int
pb_debug_entries(const char *name)
{
	store *s = store_find(name, 0);

	return s ? (int)s->n : -1;
}
