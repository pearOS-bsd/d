/* mds: what a client can do after its first answer (included by mds.c after items.h): live queries, the extended
 * attributes a user set (StoreAttributes, RemoveAttributes, their values), and "last used" (com.apple.metadata.mdwrite).
 * Wire read on macOS 26.7.2 by interposing the client's XPC calls (docs/development/MDS.md). */

/* ---------- user attributes: binary plists in com.apple.metadata:<attribute>, the date of last use in com.apple.lastuseddate#PS ---------- */
extern long getxattr(const char *, const char *, void *, unsigned long, u32, int);
extern long listxattr(const char *, char *, unsigned long, int);
extern int setxattr(const char *, const char *, const void *, unsigned long, u32, int);
extern int removexattr(const char *, const char *, int);
#define XA "com.apple.metadata:"
extern unsigned long CFNumberGetTypeID(void); extern unsigned long CFBooleanGetTypeID(void); extern unsigned long CFDateGetTypeID(void);
extern unsigned char CFNumberIsFloatType(const void *); extern unsigned char CFNumberGetValue(const void *, long, void *); extern unsigned char CFBooleanGetValue(const void *); extern double CFDateGetAbsoluteTime(const void *);
static node *node_of_cf(const void *v) {
	unsigned long t; char buf[4096];
	if (!v) return NULL;
	t = CFGetTypeID(v);
	if (t == CFStringGetTypeID()) return CFStringGetCString(v, buf, sizeof buf, 0x08000100) ? n_str(adup(buf)) : NULL;
	if (t == CFBooleanGetTypeID()) return n_bool(CFBooleanGetValue(v));
	if (t == CFNumberGetTypeID()) { if (CFNumberIsFloatType(v)) { double d = 0; CFNumberGetValue(v, 13, &d); return n_dbl(d); } else { i64 q = 0; CFNumberGetValue(v, 11, &q); return n_int(q); } }	/* kCFNumberDoubleType, kCFNumberLongLongType */
	if (t == CFDateGetTypeID()) return n_date(CFDateGetAbsoluteTime(v));
	if (t == CFArrayGetTypeID()) { node *a = n_arr(); long i, n = CFArrayGetCount(v); for (i = 0; i < n; i++) { node *k = node_of_cf(CFArrayGetValueAtIndex(v, i)); if (k) add(a, k); } return a; }
	return NULL;
}
static node *xattr_value(const ent_t *e, const char *a) {
	char name[300]; u8 buf[8192]; long n;
	if (!strcmp(a, "kMDItemLastUsedDate")) { i64 t[2]; if (getxattr(e->path, "com.apple.lastuseddate#PS", t, sizeof t, 0, 0) != sizeof t) return NULL; return n_date(cfdate(t[0], t[1])); }
	if (strncmp(a, "kMDItem", 7) && strncmp(a, "_kMDItem", 8)) return NULL;
	snprintf(name, sizeof name, XA "%s", a);
	n = getxattr(e->path, name, buf, sizeof buf, 0, 0);
	if (n <= 0) return NULL;
	{ void *d = CFDataCreate(NULL, buf, n), *pl = CFPropertyListCreateWithData(NULL, d, 0, NULL, NULL); node *r = node_of_cf(pl); if (pl) CFRelease(pl); CFRelease(d); return r; }
}
static void xattr_names(const ent_t *e, node *r) {
	char list[4096]; long n = listxattr(e->path, list, sizeof list, 0), i; int k;
	for (i = 0; i < n; i += (long)strlen(list + i) + 1) {
		const char *a = !strncmp(list + i, XA, sizeof XA - 1) ? list + i + sizeof XA - 1 : !strcmp(list + i, "com.apple.lastuseddate#PS") ? "kMDItemLastUsedDate" : NULL;
		if (!a) continue;
		for (k = 0; k < r->nkid && strcmp(r->kid[k]->s, a); k++) {}
		if (k == r->nkid) add(r, n_str(adup(a)));
	}
}
/* may this user change the file? (mds runs as root) */
static int may_write(const char *path, u32 uid) { u8 st[144]; if (!uid) return 1; if (lstat_(path, st)) return 0; return *(u32 *)(st + 16) == uid || (*(u16 *)(st + 4) & 2); }

static void live_schedule(void);
/* the item changed: look at it again */
static void item_changed(ent_t *e) { u8 st[144]; if (!lstat_(e->path, st)) ix_set(e, st); }
/* StoreAttributes: the client has written the extended attributes itself; RemoveAttributes: take them away too */
static void attributes_reply(xpc_object_t peer, xpc_object_t m, xpc_object_t r, int removing) {
	unsigned long n = 0, nl = 0; const u64 *o = xpc_dictionary_get_data(m, "oids", &n); u32 at = 0, uid = xpc_connection_get_euid(peer); int fsonly = 0, k, ok = 0; ent_t *e;
	const void *np = removing ? xpc_dictionary_get_data(m, "names", &nl) : NULL; node *names = np ? plist_decode(np, nl, NULL) : NULL;
	ixlock();
	e = o ? item_by_oid(o, (u32)(n / 8), &at, &fsonly) : NULL;
	if (e && may_write(e->path, uid)) {
		for (k = 0; names && names->type == N_ARR && k < names->nkid; k++) if (names->kid[k]->s) { char x[300]; snprintf(x, sizeof x, XA "%s", names->kid[k]->s); removexattr(e->path, x, 1); }
		item_changed(e); ok = 1;
	}
	ixunlock();
	xpc_dictionary_set_int64(r, "status", ok ? 0 : 1);
	live_schedule();
}

/* ---------- results of a query ---------- */
typedef struct { u64 oid, sig; u32 vol, at; } hit_t;
static int hit_cmp(const void *a, const void *b) { const hit_t *x = a, *y = b; if (x->vol != y->vol) return x->vol < y->vol ? -1 : 1; return x->oid < y->oid ? -1 : x->oid > y->oid; }
static u64 ent_sig(const ent_t *e) { return (u64)e->mtime_ns * 1000003u ^ (u64)e->mtime << 20 ^ (u64)e->size ^ (u64)e->ctime << 40 ^ (u64)hstr(e->path) << 8; }
/* the items that match now (the index is locked by the caller); malloc'd */
static hit_t *matches(node *params, u32 *count, int *bad) {
	node *qs = dget(params, "kMDQueryString"), *sc = dget(params, "kMDScopeArray"); pp_t q; pred_t *pr; hit_t *h = NULL; u32 n = 0, cap = 0, i;
	q.p = qs && qs->s ? qs->s : ""; q.err = 0; pr = pp_or(&q); ws(&q); if (*q.p) q.err = 1;
	for (i = 0; i < nix && !q.err; i++) if (ix[i].path && vols[ix[i].vol].policy >= 2 && in_scope(&ix[i], sc) && pred_eval(pr, &ix[i])) {
		if (n == cap) { cap = cap ? cap * 2 : 256; h = realloc(h, cap * sizeof *h); }
		h[n].oid = ix[i].oid; h[n].sig = ent_sig(&ix[i]); h[n].vol = ix[i].vol; h[n].at = i; n++;
	}
	pred_free(pr); *count = n; if (bad) *bad = q.err; return h;
}
/* the values of the requested attributes of one result; the path is not sent: the client finds it from the volume and the file number */
static node *row_of(const ent_t *e, node *attrs) {
	node *r = n_arr(); int k;
	for (k = 0; k < (attrs && attrs->nkid ? attrs->nkid : 1); k++) {
		const char *a = attrs && attrs->nkid ? attrs->kid[k]->s : NULL;
		node *v = a && strcmp(a, "kMDItemPath") ? attr_value(e, a) : NULL;
		add(r, v ? v : n_null());
	}
	return r;
}
typedef struct { u64 *w; u32 nw, wcap; node **pl; u32 np, pcap; } seq_t;
static void seq_word(seq_t *s, u64 v) { if (s->nw == s->wcap) { s->wcap = s->wcap ? s->wcap * 2 : 256; s->w = realloc(s->w, s->wcap * 8UL); } s->w[s->nw++] = v; }
static void seq_plist(seq_t *s, node *p) { if (s->np == s->pcap) { s->pcap = s->pcap ? s->pcap * 2 : 16; s->pl = realloc(s->pl, s->pcap * sizeof *s->pl); } s->pl[s->np++] = p; }
/* one sequence per volume of the hits of `h` (sorted or not, but grouped here): 0xadd and 0xc8d carry rows, 0xde1 only the file numbers */
static void seq_hits(seq_t *s, const hit_t *h, u32 n, u32 cmd, node *attrs) {
	int v; u32 i, c, first;
	for (v = 0; v < nvols; v++) {
		for (i = 0; i < n;) {
			node *p = n_arr(); add(p, n_null()); first = s->nw; seq_word(s, 0);
			for (c = 0; i < n && c < 0xffff; i++) { if (h[i].vol != (u32)v) continue; seq_word(s, h[i].oid); c++; if (cmd != 0xde1) add(p, row_of(&ix[h[i].at], attrs)); }
			if (!c) { s->nw = first; break; }
			s->w[first] = (u64)store_token(v) << 32 | (u64)cmd << 16 | c; seq_plist(s, p);
		}
	}
}
static void seq_end(seq_t *s, u64 word) { node *p = n_arr(); add(p, n_null()); seq_word(s, word); seq_plist(s, p); }

typedef struct liveq { struct liveq *next; xpc_object_t c; u8 *params; u32 plen; hit_t *have; u32 nhave; } liveq_t;
static liveq_t *liveqs;
static void live_remove(xpc_object_t c) {	/* on the request queue */
	liveq_t **p = &liveqs, *q;
	while ((q = *p)) { if (q->c != c) { p = &q->next; continue; } *p = q->next; xpc_release(q->c); free(q->params); free(q->have); free(q); }
}
static void live_add(xpc_object_t c, const void *params, u32 plen, hit_t *have, u32 n) {
	liveq_t *q = calloc(1, sizeof *q);
	q->c = c; q->params = malloc(plen); memcpy(q->params, params, plen); q->plen = plen; q->have = have; q->nhave = n;
	qsort(q->have, q->nhave, sizeof *q->have, hit_cmp);
	q->next = liveqs; liveqs = q;
}
/* evaluate the live queries again and send what differs (on the request queue) */
static void live_update(void) {
	liveq_t *q;
	for (q = liveqs; q; q = q->next) {
		node *params = plist_decode(q->params, q->plen, NULL); hit_t *now, *add_, *chg, *del; u32 n, i = 0, j = 0, na = 0, nc = 0, nd = 0; seq_t s;
		if (!params) continue;
		ixlock();
		now = matches(params, &n, NULL);
		qsort(now, n, sizeof *now, hit_cmp);
		add_ = malloc((n + 1UL) * sizeof *add_); chg = malloc((n + 1UL) * sizeof *chg); del = malloc((q->nhave + 1UL) * sizeof *del);
		while (i < n || j < q->nhave) {
			int c = i >= n ? 1 : j >= q->nhave ? -1 : hit_cmp(&now[i], &q->have[j]);
			if (c < 0) add_[na++] = now[i++];
			else if (c > 0) del[nd++] = q->have[j++];
			else { if (now[i].sig != q->have[j].sig) chg[nc++] = now[i]; i++; j++; }
		}
		memset(&s, 0, sizeof s);
		{ node *at = dget(params, "kMDAttributeArray"); seq_hits(&s, add_, na, 0xadd, at); seq_hits(&s, chg, nc, 0xc8d, at); seq_hits(&s, del, nd, 0xde1, at); }
		ixunlock();
		if (s.nw) { lg("live update: %ld added, %ld changed or removed", na, nc + nd); send_seqs(q->c, s.w, s.nw, s.pl, s.np, 35); }
		free(q->have); q->have = now; q->nhave = n;
		free(add_); free(chg); free(del); free(s.w); free(s.pl);
	}
}
static int live_pending;
static void live_schedule(void) {	/* at most one evaluation a second (the client's update batch delay) */
	if (!__sync_bool_compare_and_swap(&live_pending, 0, 1)) return;
	dispatch_after(dispatch_time(0, 1000000000LL), reqq, ^{ live_pending = 0; if (liveqs) live_update(); ar_reset(); });
}

/* storeProperties: the devices of the stores of the results, so that the client finds paths from file numbers */
static node *store_dict(int i) {
	static const u8 snap[24] = { 1, 0, 0, 0, 0, 0, 0, 0, 0x0b, 0, 0, 1, 0x1a, 0, 0, 0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff }; node *d = n_dict();
	put(d, "kMDSStoreDevice", n_int(vols[i].dev)); put(d, "kMDSStoreSnapshots", n_data(snap, 24)); put(d, "kMDSStoreSupportsVolFS", n_bool(1)); put(d, "kMDSStoreUUID", n_uuid(vols[i].suuid)); return d;
}
static void send_store_properties(xpc_object_t c) {
	u64 w[MAXVOL]; u8 *all = NULL; u32 tot = 0, l; int i; xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);
	for (i = 0; i < nvols; i++) { u8 *b = plist_bytes(store_dict(i), &l); all = realloc(all, tot + l); memcpy(all + tot, b, l); tot += l; free(b); w[i] = (u64)store_token(i) << 32 | 0x0ade0000UL; }
	xpc_dictionary_set_string(d, "message", "storeProperties"); xpc_dictionary_set_data(d, "oidVector", w, nvols * 8UL); xpc_dictionary_set_data(d, "valueArray", all, tot);
	xpc_connection_send_message(c, d); xpc_release(d); free(all);
}
static void open_query(xpc_object_t m) {
	unsigned long pl = 0; const void *pd = xpc_dictionary_get_data(m, "params", &pl); node *params, *at, *live, *qs; u32 used, n, i; int bad = 0; hit_t *h; seq_t s;
	xpc_object_t ep = xpc_dictionary_get_value(m, "streamConnection"); xpc_object_t c;
	if (!ep || !pd) return; params = plist_decode(pd, pl, &used); if (!params) return;
	c = xpc_connection_create_from_endpoint(ep); if (!c) return;
	xpc_connection_set_target_queue(c, reqq);
	xpc_connection_set_event_handler(c, ^(xpc_object_t e) { if (xpc_get_type(e) != &_xpc_type_dictionary) live_remove(c); });	/* the client stopped or went away */
	xpc_connection_resume(c);
	qs = dget(params, "kMDQueryString"); at = dget(params, "kMDAttributeArray"); live = dget(params, "kMDQueryIsLive");
	if (logon && qs && qs->s) { out("mds: kMDQueryString = "); out(qs->s); out("\n"); }
	send_store_properties(c);
	/* what Apple's mds sends: per store a sequence 0xadd with the file numbers and values of the hits, then 0xe01 for the store, 0xe01 of store 0 for the query */
	ixlock();
	h = matches(params, &n, &bad);
	memset(&s, 0, sizeof s);
	seq_hits(&s, h, n, 0xadd, at);
	{ int v; for (v = 0; v < nvols; v++) { for (i = 0; i < n && h[i].vol != (u32)v; i++) {} if (i < n) seq_end(&s, (u64)store_token(v) << 32 | 0xe01UL << 16); } }
	seq_end(&s, 0xe01UL << 16);
	ixunlock();
	send_seqs(c, s.w, s.nw, s.pl, s.np, 0);
	lg("query done: %ld hits (parse error %ld)", n, bad);
	free(s.w); free(s.pl);
	if (live && live->num) live_add(c, pd, (u32)pl, h, n); else free(h);
}

/* ---------- com.apple.metadata.mdwrite: {path, data: seconds and nanoseconds, service_id} marks a file as used ---------- */
static void mdwrite_message(xpc_object_t peer, xpc_object_t m) {
	unsigned long n = 0; const char *path; const void *d; u8 st[144];
	if (xpc_get_type(m) != &_xpc_type_dictionary) return;
	path = xpc_dictionary_get_string(m, "path"); d = xpc_dictionary_get_data(m, "data", &n);
	if (!path || !d || n != 16) return;
	if (stat_(path, st) && !strncmp(path, "/System/Volumes/Data/", 21)) path += 20;
	if (!may_write(path, xpc_connection_get_euid(peer))) return;
	if (setxattr(path, "com.apple.lastuseddate#PS", d, n, 0, 0)) return;
	ixlock(); { ent_t *e = ix_by_path(path); if (e) item_changed(e); } ixunlock();
	live_schedule();
}
static void mdwrite_start(void) {
	xpc_object_t l = xpc_connection_create_mach_service("com.apple.metadata.mdwrite", reqq, 1);
	if (!l) return;
	xpc_connection_set_event_handler(l, ^(xpc_object_t peer) {
		if (xpc_get_type(peer) != &_xpc_type_connection) return;
		xpc_connection_set_target_queue(peer, reqq);
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) { mdwrite_message(peer, m); ar_reset(); });
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(l);
}
