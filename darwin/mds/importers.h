/* mds: the Spotlight importers (included by mds.c).  The .mdimporter plug-ins of the Mac (/System/Library/Spotlight, /Library/Spotlight) run in mdworker (mdworker.c); what they
 * set for a file is kept with its entry as an md03 plist.  An item asked for (mdls, FetchAttributes) is imported at once; the files of the users are imported in the background
 * after the scan and after a change, so that queries on their content (kMDItemTextContent, image sizes, authors ...) find them. */
extern int pipe(int *); extern int kill(int, int); extern int waitpid(int, int *, int); struct pollfd_ { int fd; short events, revents; }; extern int poll(struct pollfd_ *, u32, int);
extern int posix_spawn(int *, const char *, const void *, const void *, char *const *, char *const *);
extern int posix_spawn_file_actions_init(void **); extern int posix_spawn_file_actions_adddup2(void **, int, int); extern int posix_spawn_file_actions_addclose(void **, int); extern int posix_spawn_file_actions_destroy(void **);
extern char ***_NSGetEnviron(void);
extern void *CFDataCreate(void *, const u8 *, long); extern void *CFPropertyListCreateWithData(void *, void *, u64, void *, void *); extern const void *CFDictionaryGetValue(void *, const void *);
extern unsigned long CFGetTypeID(const void *); extern unsigned long CFStringGetTypeID(void); extern unsigned long CFDictionaryGetTypeID(void); extern unsigned char CFStringGetCString(const void *, char *, long, u32); extern void CFRelease(const void *);
extern unsigned long CFArrayGetTypeID(void); extern long CFArrayGetCount(const void *); extern const void *CFArrayGetValueAtIndex(const void *, long);

#define NIMPTYPES 256
static struct { char uti[96]; char bundle[160]; } imptypes[NIMPTYPES]; static int nimptypes;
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
				strlcpy(imptypes[nimptypes].bundle, bundle, sizeof imptypes[0].bundle); nimptypes++; } }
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

/* the worker: one at a time, started on demand, replaced when it dies, hangs or has done its share of files */
static u8 impmtx[64] = { 0xa7, 0xab, 0xaa, 0x32 };
static int w_pid, w_in = -1, w_out = -1, w_done;
static const char *worker_path = "/usr/libexec/pearos/mdworker";
static void worker_stop(void) { int st; if (w_pid <= 0) return; close(w_in); close(w_out); kill(w_pid, 9); waitpid(w_pid, &st, 0); w_pid = 0; w_done = 0; }
static int worker_start(void) {
	int in[2], o[2], r; void *fa; char *argv[2] = { (char *)worker_path, NULL };
	if (pipe(in)) return -1; if (pipe(o)) { close(in[0]); close(in[1]); return -1; }
	posix_spawn_file_actions_init(&fa); posix_spawn_file_actions_adddup2(&fa, in[0], 0); posix_spawn_file_actions_adddup2(&fa, o[1], 1);
	posix_spawn_file_actions_addclose(&fa, in[0]); posix_spawn_file_actions_addclose(&fa, in[1]); posix_spawn_file_actions_addclose(&fa, o[0]); posix_spawn_file_actions_addclose(&fa, o[1]);
	r = posix_spawn(&w_pid, worker_path, &fa, NULL, argv, *_NSGetEnviron()); posix_spawn_file_actions_destroy(&fa); close(in[0]); close(o[1]);
	if (r) { close(in[1]); close(o[0]); w_pid = 0; lg("cannot start mdworker (%ld)", (u64)r, 0); return -1; }
	w_in = in[1]; w_out = o[0]; return 0;
}
static int w_read(void *b, u32 n) { u8 *p = b; while (n) { struct pollfd_ f = { w_out, 1, 0 }; long r; if (poll(&f, 1, 35000) <= 0) return -1; r = read(w_out, p, n); if (r <= 0) return -1; p += r; n -= (u32)r; } return 0; }
/* the md03 plist of what the importer says about the file (malloc'd), NULL: nothing */
static u8 *worker_import(const char *path, const char *uti, const char *bundle, u32 *len) {
	char req[2600]; u32 n, a = (u32)strlen(path) + 1, b = (u32)strlen(uti) + 1, c = (u32)strlen(bundle) + 1, rl = 0; u8 *out_ = NULL; *len = 0;
	n = a + b + c; if (n + 4 > sizeof req) return NULL; memcpy(req, &n, 4); memcpy(req + 4, path, a); memcpy(req + 4 + a, uti, b); memcpy(req + 4 + a + b, bundle, c);
	pthread_mutex_lock(impmtx);
	if (w_pid > 0 && w_done >= 500) worker_stop();
	if (w_pid > 0 || !worker_start()) {
		if (write(w_in, req, n + 4) != (long)(n + 4) || w_read(&rl, 4) || rl > (1u << 21)) worker_stop();
		else { w_done++; if (rl) { out_ = malloc(rl); if (w_read(out_, rl)) { free(out_); out_ = NULL; worker_stop(); } else *len = rl; } }
	}
	pthread_mutex_unlock(impmtx);
	return out_;
}
/* import an entry now if it has not been (the caller holds the index lock) */
static void import_entry(ent_t *e) {
	const char *uti, *bundle; if (e->impdone) return; e->impdone = 1; bundle = importer_for(e, &uti); if (!bundle) return;
	e->imp = worker_import(e->path, uti, bundle, &e->implen);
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
		blob = worker_import(path, uti, bundle, &len);
		ixlock(); e = ix_by_path(path); if (e && e->oid == oid && !e->impdone) { e->imp = blob; e->implen = len; e->impdone = 1; } else free(blob); ixunlock();
		i++;
	}
}
static void importers_start(void) {
	const char *w = getenv("MDS_WORKER"), *d = getenv("MDS_IMPORTERS"); if (w) worker_path = w;
	if (d) importers_load(d); else { importers_load("/System/Library/Spotlight"); importers_load("/Library/Spotlight"); }
	lg("importers: %ld content types", (u64)nimptypes, 0);
}
