/* mds: the Spotlight importers (included by mds.c).  The .mdimporter plug-ins of the Mac (/System/Library/Spotlight, /Library/Spotlight) run in the importer worker (mdworker.c, or Apple's
 * mdworker_shared: the protocol is Apple's); what they
 * set for a file is kept with its entry as an md03 plist.  An item asked for (mdls, FetchAttributes) is imported at once; the files of the users are imported in the background
 * after the scan and after a change, so that queries on their content (kMDItemTextContent, image sizes, authors ...) find them. */
extern int usleep(u32); extern int bootstrap_look_up(u32, const char *, u32 *); extern int mach_port_deallocate(u32, u32); extern int mach_port_mod_refs(u32, u32, u32, int);
#include "mdwire.h"
extern void *CFDictionaryCreateMutable(const void *, long, const void *, const void *); extern void CFDictionarySetValue(void *, const void *, const void *); extern const char kCFTypeDictionaryKeyCallBacks, kCFTypeDictionaryValueCallBacks;
extern void *CFDataCreate(void *, const u8 *, long); extern void *CFPropertyListCreateWithData(void *, void *, u64, void *, void *); extern const void *CFDictionaryGetValue(void *, const void *);
extern unsigned long CFGetTypeID(const void *); extern unsigned long CFStringGetTypeID(void); extern unsigned long CFDictionaryGetTypeID(void); extern unsigned char CFStringGetCString(const void *, char *, long, u32); extern void CFRelease(const void *);
extern unsigned long CFArrayGetTypeID(void); extern long CFArrayGetCount(const void *); extern const void *CFArrayGetValueAtIndex(const void *, long);

#define NIMPTYPES 256
static struct { char uti[96]; char bundle[160]; char ident[96]; } imptypes[NIMPTYPES]; static int nimptypes;
static void importers_load(const char *dir) {	/* every bundle's content types: CFBundleDocumentTypes[].LSItemContentTypes of its Info.plist */
	void *d = opendir(dir); u8 *de; if (!d) return;
	while ((de = readdir_(d))) {
		const char *nm = (const char *)de + 21; unsigned long l = strlen(nm); char bundle[160], p[220]; static u8 b[1 << 17]; long n, i, k; void *dt, *pl; const void *types, *k1, *k2;
		if (l < 12 || strcmp(nm + l - 11, ".mdimporter")) continue;
		snprintf(bundle, sizeof bundle, "%s/%s", dir, nm); snprintf(p, sizeof p, "%s/Contents/Info.plist", bundle); n = read_file(p, (char *)b, sizeof b); if (n <= 0) continue;
		dt = CFDataCreate(NULL, b, n); pl = CFPropertyListCreateWithData(NULL, dt, 0, NULL, NULL); CFRelease(dt); if (!pl) continue;
		k1 = CFStringCreateWithCString(NULL, "CFBundleDocumentTypes", 0x08000100); k2 = CFStringCreateWithCString(NULL, "LSItemContentTypes", 0x08000100);
		types = CFGetTypeID(pl) == CFDictionaryGetTypeID() ? CFDictionaryGetValue(pl, k1) : NULL;
		if (types && CFGetTypeID(types) == CFArrayGetTypeID()) for (i = 0; i < CFArrayGetCount(types); i++) {
			const void *t = CFArrayGetValueAtIndex(types, i), *u = CFGetTypeID(t) == CFDictionaryGetTypeID() ? CFDictionaryGetValue((void *)t, k2) : NULL;
			if (u && CFGetTypeID(u) == CFArrayGetTypeID()) for (k = 0; k < CFArrayGetCount(u) && nimptypes < NIMPTYPES; k++) {
				const void *s = CFArrayGetValueAtIndex(u, k); if (CFGetTypeID(s) != CFStringGetTypeID() || !CFStringGetCString(s, imptypes[nimptypes].uti, sizeof imptypes[0].uti, 0x08000100)) continue;
				strlcpy(imptypes[nimptypes].bundle, bundle, sizeof imptypes[0].bundle);
				{ void *ik = CFStringCreateWithCString(NULL, "CFBundleIdentifier", 0x08000100); const void *id = CFDictionaryGetValue(pl, ik); if (id && CFGetTypeID(id) == CFStringGetTypeID()) CFStringGetCString(id, imptypes[nimptypes].ident, sizeof imptypes[0].ident, 0x08000100); CFRelease(ik); }
				nimptypes++; } }
		CFRelease(k1); CFRelease(k2); CFRelease(pl);
	}
	closedir(d);
}
static const char *importer_for(const ent_t *e, const char **uti) {	/* the importer of the most specific type of the item's type tree */
	int ki, u, t[40], n = 0, i, k; if (!nimptypes || ((e->mode & 0xf000) != 0x8000 && !(ent_isdir(e) && pkg_dir(e->path)))) return NULL;
	u = uti_index(e, &ki); if (u < 0) return NULL; ut_tree(u, t, &n, 40);
	for (i = 0; i < n; i++) for (k = 0; k < nimptypes; k++) if (!strcmp(ut_name[t[i]], imptypes[k].uti)) { *uti = ut_name[u]; return imptypes[k].bundle; }
	return NULL;
}

/* the worker: Apple's mdworker_shared protocol (mdwire.h).  One session: the job com.apple.mdworker.shared, started on demand by launchd, runs one importer plug-in; for another
 * plug-in the session is ended (an empty answer makes the worker exit) and the next one is started. */
static u8 impmtx[64] = { 0xa7, 0xab, 0xaa, 0x32 };
static struct { u32 worker, port, reply; char bundle[160]; int done; } ses;	/* the worker's service port, our session port, the reply right of the worker's pending "next file" call */
static const char *service = MDW_SERVICE;
static int ses_receive(u8 *buf, u32 cap, u32 want, u32 ms) {	/* the next message of the session: 0 = the wanted one */
	mdw_head *h = (mdw_head *)buf; { int kr = mach_msg(buf, 2 | 0x100, 0, cap, ses.port, ms, 0); if (kr) { lg("session receive 0x%lx", (u64)kr, 0); return -1; } }
	if ((u32)h->id != want) { mach_msg_destroy(buf); return -1; }
	return 0;
}
/* answer the worker's pending call: with an item plist, or with nothing (the worker exits) */
static int ses_answer(const void *bytes, u32 n) {
	mdw_next_reply r; int kr; memset(&r, 0, sizeof r);
	r.h.bits = 0x80000000u | 18 /* MOVE_SEND_ONCE */; r.h.size = sizeof r; r.h.remote = ses.reply; r.h.id = MDW_NEXT + 100; r.ndesc = 1; r.ndr[4] = 1;
	r.plist.address = (u64)bytes; r.plist.copy = 1; r.plist.type = 1; r.plist.size = n; r.count = n; r.d = 0x24;	/* the item flags and the seven words after the count: the values Apple's mds sends for a plain file (their single bits are not all known) */
	{ static const u32 f[7] = { 0x61800021, 0x40000008, 0x1a, 0, 1, 0, 0 }; memcpy(r.flags, f, sizeof f); }
	kr = mach_msg(&r, 1 | 0x10, sizeof r, 0, 0, 2000, 0); ses.reply = 0; return kr;
}
static void ses_end(void) {
	if (ses.reply) ses_answer("", 0);
	if (ses.port) mach_port_mod_refs(mach_task_self_, ses.port, 1, -1);
	if (ses.worker) mach_port_deallocate(mach_task_self_, ses.worker);
	memset(&ses, 0, sizeof ses);
}
static int ses_wait_call(void) {	/* the worker's "next file" call */
	static u8 buf[4096]; mdw_head *h = (mdw_head *)buf; if (ses_receive(buf, sizeof buf, MDW_NEXT, 15000)) return -1;	/* a worker that starts answers in a few seconds */ ses.reply = h->remote; return 0;
}
/* 46000: two descriptors, NDR, the profile name, a number, an empty string, the plug-in's name, the size of the settings plist */
static const char *plugin_id(const char *bundle) { int i; for (i = 0; i < nimptypes; i++) if (!strcmp(imptypes[i].bundle, bundle)) return imptypes[i].ident; return "com.apple.mdworker.shared"; }	/* the plug-in's bundle identifier, as Apple's mds sends it */
static int ses_start_once(const char *bundle) {
	static u32 buf[512]; u8 *m = (u8 *)buf; mdw_head *h = (mdw_head *)m; mdw_ool *o; void *c; const char *nm = strrchr(bundle, '/'); const char *strs[3]; u32 at = 0x40, i; const char *s; void *arr, *p[1];
	if (mp_load()) { lg("MetadataUtilities is not there", 0, 0); return -1; }
	ses_end(); if (bootstrap_look_up(bootstrap_port, service, &ses.worker)) { lg("no service %s", (u64)service, 0); return -1; }
	if (mach_port_allocate(mach_task_self_, 1, &ses.port)) return -1;
	strlcpy(ses.bundle, bundle, sizeof ses.bundle); nm = nm ? nm + 1 : bundle;
	p[0] = CFStringCreateWithCString(NULL, bundle, 0x08000100); arr = CFArrayCreate(NULL, (const void **)p, 1, &kCFTypeArrayCallBacks);
	c = mp_dict(); if (!c || !arr) return -1;
	mp_key(c, "IS_ANCHOR_APPLE"); mp.addBool(c, 1, 0); mp_key(c, "TEMP_DIRECTORY_IDENTIFIER"); mp_key(c, plugin_id(bundle)); mp_key(c, "FILE_EXTENSION_FULL_PATHS"); mp.addObject(c, arr, 0); mp_finish(c);
	memset(buf, 0, sizeof buf); strs[0] = "mdworker"; strs[1] = ""; strs[2] = nm;
	for (i = 0; i < 3; i++) { u32 l = (u32)strlen(strs[i]) + 1; *(u32 *)(m + at + 4) = l; memcpy(m + at + 8, strs[i], l); at += 8 + ((l + 3) & ~3u); if (i == 0) at += 4; }
	*(u32 *)(m + at) = (u32)mp.length(c); at += 4; s = mp.bytes(c);
	h->bits = 0x80000013u; h->size = at; h->remote = ses.worker; h->id = MDW_START; *(u32 *)(m + 24) = 2;
	*(u32 *)(m + 28) = ses.port; *(u32 *)(m + 36) = 20u << 16;	/* a send right made from our session port (MACH_MSG_TYPE_MAKE_SEND), a port descriptor */
	o = (mdw_ool *)(m + 40); o->address = (u64)s; o->copy = 1; o->type = 1; o->size = (u32)mp.length(c); m[0x38 + 4] = 1;
	i = (u32)mach_msg(buf, 1 | 0x10, h->size, 0, 0, 5000, 0); CFRelease(arr); CFRelease(p[0]);
	if (i) { lg("cannot start the importer worker (0x%lx)", i, 0); ses_end(); return -1; }
	return ses_wait_call();
}
/* the worker of the session before may still be on its way out (its port dies, launchd makes the service's port again): a few tries */
static int ses_start(const char *bundle) { int i; if (ses.worker) { ses_end(); usleep(200000); } for (i = 0; i < 2; i++) { if (!ses_start_once(bundle)) return 0; ses_end(); usleep(500000); } return -1; }
/* the md03 plist of what the importer says about the file (malloc'd, the attribute dictionary), NULL: nothing */
static void *cfs(const char *s) { return CFStringCreateWithCString(NULL, s, 0x08000100); }
/* FSONLY_ATTRIBUTES of the item plist: what the server knows from the file system (Apple's sends 27 of them; these are the ones about what the file is) */
static void *fs_attributes(const char *path, const char *uti) {
	void *d = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks), *names[40]; int t[40], n = 0, i, u = ut_find(uti); const char *nm = strrchr(path, '/');
	if (!d) return NULL;
	CFDictionarySetValue(d, cfs(":MD:kMDItemPath"), cfs(path)); CFDictionarySetValue(d, cfs("_kMDItemFileName"), cfs(nm ? nm + 1 : path)); CFDictionarySetValue(d, cfs("kMDItemContentType"), cfs(uti));
	if (u >= 0) { ut_tree(u, t, &n, 40); for (i = 0; i < n; i++) names[i] = cfs(ut_name[t[i]]); CFDictionarySetValue(d, cfs("kMDItemContentTypeTree"), CFArrayCreate(NULL, (const void **)names, n, &kCFTypeArrayCallBacks)); }
	return d;	/* (the CFObjects of one request are few; mds does not release them yet) */
}
static u8 *worker_import(const char *path, const char *bundle, const char *uti, u32 *len) {
	static u8 buf[4096]; mdw_result *r = (mdw_result *)buf; u8 *out_ = NULL; void *c; *len = 0;
	pthread_mutex_lock(impmtx);
	if ((!ses.worker || strcmp(ses.bundle, bundle) || ses.done >= 500) && ses_start(bundle)) goto done;
	c = mp_dict(); if (!c) goto done;
	mp_key(c, "FILE_PATH"); mp_key(c, path); mp_key(c, "QOS_LEVEL"); mp.addInt32(c, 9, 0); mp_key(c, "IMPORT_SOURCE"); mp.addInt32(c, 1, 0); mp_key(c, "IS_BACKUP"); mp.addInt32(c, 0, 0);
	mp_key(c, "ALLOW_PLUGIN_RUN_BTM"); mp.addBool(c, 1, 0); mp_key(c, "ALLOW_EMBEDDING_GENERATION"); mp.addBool(c, 0, 0);
	{ void *fsa = fs_attributes(path, uti); if (fsa) { mp_key(c, "FSONLY_ATTRIBUTES"); mp.addObject(c, fsa, 0); CFRelease(fsa); } }
	mp_finish(c);
	{ int kr = ses_answer(mp.bytes(c), (u32)mp.length(c)); if (kr || ses_receive(buf, sizeof buf, MDW_RESULT, 35000)) { lg("no result from the worker", 0, 0); ses_end(); goto done; } }
	if ((r->h.bits & 0x80000000u) && r->ndesc == 2) {
		node *d = r->attrs.size ? plist_decode((u8 *)r->attrs.address, r->attrs.size, NULL) : NULL;	/* [null, {attributes}] */
		if (d && d->type == N_ARR && d->nkid > 1 && d->kid[1]->type == N_DICT && d->kid[1]->nkid) { u8 *b = plist_bytes(d->kid[1], len); out_ = b; }
		if (r->attrs.size) vm_deallocate(mach_task_self_, r->attrs.address, r->attrs.size); if (r->report.size) vm_deallocate(mach_task_self_, r->report.address, r->report.size);
	}
	ses.done++;
	if (ses_wait_call()) ses_end();
done:	pthread_mutex_unlock(impmtx);
	return out_;
}
/* import an entry now if it has not been (the caller holds the index lock) */
static void import_entry(ent_t *e) {
	const char *uti, *bundle; if (e->impdone) return; e->impdone = 1; bundle = importer_for(e, &uti); if (!bundle) return;
	e->imp = worker_import(e->path, bundle, uti, &e->implen);
}
static node *imp_value(const ent_t *e, const char *a) {	/* an attribute the importer set */
	node *d, *v; if (!e->imp) return NULL; d = plist_decode(e->imp, e->implen, NULL); if (!d || d->type != N_DICT) return NULL;
	v = dget(d, a); if (v && v->type == N_DICT) v = dget(v, "");	/* a localised value: the default one */
	return v;
}
static int wants_import(const ent_t *e) { return !e->impdone && (e->mode & 0xf000) == 0x8000 && e->size <= (4 << 20) && under(e->path, "/Users"); }
static void import_users(void) {	/* the background pass: one file at a time, the lock is not held while the importer runs */
	u32 i = 0;
	for (;;) {
		char path[2048], bundle[160], uti[128]; const char *u, *bn = NULL; ent_t *e; u64 oid = 0; u8 *blob; u32 len;
		ixlock(); for (; i < nix; i++) { e = &ix[i]; if (!e->path || !wants_import(e)) continue; if (!(bn = importer_for(e, &u))) { e->impdone = 1; continue; } strlcpy(path, e->path, sizeof path); strlcpy(uti, u, sizeof uti); strlcpy(bundle, bn, sizeof bundle); oid = e->oid; break; } ixunlock();
		if (!bn) return;
		blob = worker_import(path, bundle, uti, &len);
		ixlock(); e = ix_by_path(path); if (e && e->oid == oid && !e->impdone) { e->imp = blob; e->implen = len; e->impdone = 1; } else free(blob); ixunlock();
		i++;
	}
}
static void importers_start(void) {
	const char *w = getenv("MDS_WORKER_SERVICE"), *d = getenv("MDS_IMPORTERS"); if (w) service = w;	/* tests: another job */
	if (d) importers_load(d); else { importers_load("/System/Library/Spotlight"); importers_load("/Library/Spotlight"); }
	lg("importers: %ld content types", (u64)nimptypes, 0);
}
