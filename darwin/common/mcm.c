/* SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * mcm: see mcm.h.  The layout below is what macOS 26.7.2 creates for a sandboxed program (probe programs signed with app-sandbox on the Mac VM, TextEdit's own
 * container, the metadata plist of both; docs development/SECINITD.md).  Symlinks are relative, as Apple's. */
#include "mcm.h"

typedef unsigned long size_t;
extern int mkdir(const char *, unsigned short);
extern int symlink(const char *, const char *);
extern int open(const char *, int, ...);
extern long write(int, const void *, size_t);
extern int close(int);
extern int rename(const char *, const char *);
extern int unlink(const char *);
extern int access(const char *, int);
extern long getxattr(const char *, const char *, void *, size_t, unsigned int, int);
extern int setxattr(const char *, const char *, const void *, size_t, unsigned int, int);
extern void *malloc(size_t);
extern void *calloc(size_t, size_t);
extern void *realloc(void *, size_t);
extern void free(void *);
extern void arc4random_buf(void *, size_t);
extern int snprintf(char *, size_t, const char *, ...);

static size_t slen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
static int scpy(char *d, size_t n, const char *s) { size_t i; for (i = 0; s[i] && i + 1 < n; i++) d[i] = s[i]; d[i] = 0; return s[i] == 0; }

/* ---- bplist00 writer ---- */

enum { N_DICT, N_ARRAY, N_STR, N_INT, N_BOOL, N_DATA };
struct mcm_node {
	int type;
	long v;				/* int, bool */
	char *s;			/* string, data */
	size_t len;
	struct mcm_node **kid;		/* array items; dict: keys then values (2 * n) */
	size_t n, cap;
	unsigned int id;
};

static struct mcm_node *
node(int t)
{
	struct mcm_node *n = calloc(1, sizeof(*n));

	if (n) n->type = t;
	return n;
}

static int
push(struct mcm_node *p, struct mcm_node *k)
{
	if (p == 0 || k == 0) return 0;
	if (p->n == p->cap) {
		struct mcm_node **nk = realloc(p->kid, (p->cap ? p->cap * 2 : 8) * sizeof(*nk));

		if (nk == 0) return 0;
		p->kid = nk; p->cap = p->cap ? p->cap * 2 : 8;
	}
	p->kid[p->n++] = k;
	return 1;
}

struct mcm_node *mcm_dict(void) { return node(N_DICT); }
struct mcm_node *mcm_array(void) { return node(N_ARRAY); }
struct mcm_node *mcm_int(long v) { struct mcm_node *n = node(N_INT); if (n) n->v = v; return n; }
struct mcm_node *mcm_bool(int v) { struct mcm_node *n = node(N_BOOL); if (n) n->v = v != 0; return n; }
struct mcm_node *
mcm_str(const char *s)
{
	struct mcm_node *n = node(N_STR);

	if (n && (n->s = malloc(slen(s) + 1)) != 0) { n->len = slen(s); scpy(n->s, n->len + 1, s); }
	return n;
}
struct mcm_node *
mcm_data(const void *p, unsigned long len)
{
	struct mcm_node *n = node(N_DATA);
	size_t i;

	if (n && (n->s = malloc(len + 1)) != 0) { for (i = 0; i < len; i++) n->s[i] = ((const char *)p)[i]; n->len = len; }
	return n;
}
void mcm_add(struct mcm_node *a, struct mcm_node *v) { push(a, v); }
void mcm_set(struct mcm_node *d, const char *key, struct mcm_node *v) { push(d, mcm_str(key)); push(d, v); }

void
mcm_free(struct mcm_node *n)
{
	size_t i;

	if (n == 0) return;
	for (i = 0; i < n->n; i++) mcm_free(n->kid[i]);
	free(n->kid); free(n->s); free(n);
}

struct buf { unsigned char *p; size_t n, cap; };

static int
put(struct buf *b, const void *d, size_t n)
{
	size_t i;

	if (b->n + n > b->cap) {
		size_t nc = (b->cap ? b->cap : 1024) * 2;
		unsigned char *np;

		while (nc < b->n + n) nc *= 2;
		if ((np = realloc(b->p, nc)) == 0) return 0;
		b->p = np; b->cap = nc;
	}
	for (i = 0; i < n; i++) b->p[b->n + i] = ((const unsigned char *)d)[i];
	b->n += n;
	return 1;
}

static void
putbe(struct buf *b, unsigned long v, int bytes)
{
	unsigned char t[8];
	int i;

	for (i = 0; i < bytes; i++) t[i] = (unsigned char)(v >> (8 * (bytes - 1 - i)));
	put(b, t, bytes);
}

/* the marker and the length of an object: low nibble is the length, 0xf = an int object follows */
static void
marker(struct buf *b, int type, size_t len)
{
	if (len < 15) { unsigned char m = (unsigned char)(type << 4 | len); put(b, &m, 1); return; }
	{
		unsigned char m = (unsigned char)(type << 4 | 0xf), im = len < 256 ? 0x10 : len < 65536 ? 0x11 : 0x12;

		put(b, &m, 1); put(b, &im, 1);
		putbe(b, len, len < 256 ? 1 : len < 65536 ? 2 : 4);
	}
}

static unsigned int
number(struct mcm_node *n, unsigned int next)
{
	size_t i;

	n->id = next++;
	for (i = 0; i < n->n; i++) next = number(n->kid[i], next);
	return next;
}

static void
emit(struct buf *b, struct mcm_node *n, unsigned long *off, int rs)
{
	size_t i;
	int ascii = 1;

	off[n->id] = b->n;
	switch (n->type) {
	case N_BOOL: { unsigned char m = n->v ? 0x09 : 0x08; put(b, &m, 1); break; }
	case N_INT:
		if (n->v >= 0 && n->v < 256) { unsigned char m = 0x10; put(b, &m, 1); putbe(b, (unsigned long)n->v, 1); }
		else if (n->v >= 0 && n->v < 65536) { unsigned char m = 0x11; put(b, &m, 1); putbe(b, (unsigned long)n->v, 2); }
		else if (n->v >= 0 && n->v < 0x100000000L) { unsigned char m = 0x12; put(b, &m, 1); putbe(b, (unsigned long)n->v, 4); }
		else { unsigned char m = 0x13; put(b, &m, 1); putbe(b, (unsigned long)n->v, 8); }	/* negative: 8 bytes, two's complement */
		break;
	case N_STR:
		for (i = 0; i < n->len; i++) if ((unsigned char)n->s[i] >= 0x80) ascii = 0;
		if (ascii) { marker(b, 5, n->len); put(b, n->s, n->len); }
		else {	/* UTF-16BE, from UTF-8 (BMP only) */
			size_t chars = 0, k;
			unsigned char *u = malloc(n->len * 2 + 2);

			for (k = 0; k < n->len; ) {
				unsigned char c = (unsigned char)n->s[k];
				unsigned int cp;

				if (c < 0x80) { cp = c; k++; }
				else if ((c & 0xe0) == 0xc0 && k + 1 < n->len) { cp = (c & 0x1f) << 6 | (n->s[k + 1] & 0x3f); k += 2; }
				else if ((c & 0xf0) == 0xe0 && k + 2 < n->len) { cp = (c & 0x0f) << 12 | (n->s[k + 1] & 0x3f) << 6 | (n->s[k + 2] & 0x3f); k += 3; }
				else { cp = '?'; k++; }
				u[chars * 2] = (unsigned char)(cp >> 8); u[chars * 2 + 1] = (unsigned char)cp; chars++;
			}
			marker(b, 6, chars); put(b, u, chars * 2); free(u);
		}
		break;
	case N_DATA: marker(b, 4, n->len); put(b, n->s, n->len); break;
	case N_ARRAY:
		marker(b, 0xa, n->n);
		for (i = 0; i < n->n; i++) putbe(b, n->kid[i]->id, rs);
		break;
	case N_DICT:
		marker(b, 0xd, n->n / 2);
		for (i = 0; i < n->n; i += 2) putbe(b, n->kid[i]->id, rs);	/* keys, then values */
		for (i = 1; i < n->n; i += 2) putbe(b, n->kid[i]->id, rs);
		break;
	}
	if (n->type == N_ARRAY || n->type == N_DICT) for (i = 0; i < n->n; i++) emit(b, n->kid[i], off, rs);
}

unsigned char *
mcm_bplist(struct mcm_node *root, unsigned long *len)
{
	struct buf b = { 0, 0, 0 };
	unsigned int count = number(root, 0), i;
	unsigned long *off = calloc(count, sizeof(unsigned long)), table;
	int rs = count < 256 ? 1 : 2, os;
	unsigned char trailer[32];

	if (off == 0 || !put(&b, "bplist00", 8)) { free(off); free(b.p); return 0; }
	emit(&b, root, off, rs);
	table = b.n;
	os = table < 256 ? 1 : table < 65536 ? 2 : 4;
	for (i = 0; i < count; i++) putbe(&b, off[i], os);
	for (i = 0; i < 32; i++) trailer[i] = 0;
	trailer[6] = (unsigned char)os; trailer[7] = (unsigned char)rs;
	for (i = 0; i < 8; i++) trailer[8 + i] = (unsigned char)((unsigned long)count >> (8 * (7 - i)));	/* object count */
	/* top object 0 (bytes 16-23 are zero); the offset table start: bytes 24-31 */
	for (i = 0; i < 8; i++) trailer[24 + i] = (unsigned char)(table >> (8 * (7 - i)));
	put(&b, trailer, 32);
	free(off);
	*len = b.n;
	return b.p;
}

/* ---- containers ---- */

static void
uuid_new(char *out)
{
	static const char hx[] = "0123456789ABCDEF";
	unsigned char r[16];
	int i, o = 0;

	arc4random_buf(r, 16);
	r[6] = (r[6] & 0x0f) | 0x40; r[8] = (r[8] & 0x3f) | 0x80;
	for (i = 0; i < 16; i++) {
		if (i == 4 || i == 6 || i == 8 || i == 10) out[o++] = '-';
		out[o++] = hx[r[i] >> 4]; out[o++] = hx[r[i] & 15];
	}
	out[o] = 0;
}

static int
mkd(const char *p)
{
	return mkdir(p, 0700);		/* the process umask is 022: the folders are rwx------ as Apple's */
}

static int
exists(const char *p)
{
	return access(p, 0) == 0;
}

/* a path of two parts and an optional third */
static int
pj(char *out, size_t n, const char *a, const char *b, const char *c)
{
	return snprintf(out, n, "%s%s%s%s%s", a, b ? "/" : "", b ? b : "", c ? "/" : "", c ? c : "") < (int)n;
}

static void
mklink(const char *dir, const char *name, const char *target)
{
	char p[1400];

	if (snprintf(p, sizeof(p), "%s/%s", dir, name) < (int)sizeof(p)) symlink(target, p);	/* EEXIST is fine */
}

static void
metadata(const struct mcm_user *u, const char *dir, int cls, int schema, const char *creator, const char *id, const char *uuid)
{
	char path[1400], tmp[1420], persona[64];
	struct mcm_node *d = mcm_dict(), *info = mcm_dict(), *ident = mcm_dict();
	unsigned char *bp;
	unsigned long n;
	int fd;

	snprintf(persona, sizeof(persona), "FEEDEEEE-DDDD-CCCC-BBBB-%012X", u->uid);
	mcm_set(d, "MCMMetadataActiveDPClass", mcm_int(-1));
	mcm_set(d, "MCMMetadataContentClass", mcm_int(cls));
	mcm_set(d, "MCMMetadataCreator", mcm_str(creator));
	mcm_set(d, "MCMMetadataIdentifier", mcm_str(id));
	mcm_set(info, "com.apple.MobileInstallation.ContentProtectionClass", mcm_int(-1));
	mcm_set(d, "MCMMetadataInfo", info);
	mcm_set(d, "MCMMetadataSchemaVersion", mcm_int(schema));
	mcm_set(ident, "personaUniqueString", mcm_str(persona));
	mcm_set(ident, "posixGID", mcm_int(u->gid));
	mcm_set(ident, "posixUID", mcm_int(u->uid));
	mcm_set(ident, "type", mcm_int(0));
	mcm_set(ident, "version", mcm_str("2"));
	mcm_set(d, "MCMMetadataUserIdentity", ident);
	mcm_set(d, "MCMMetadataUUID", mcm_str(uuid));
	mcm_set(d, "MCMMetadataVersion", mcm_int(8));
	bp = mcm_bplist(d, &n);
	mcm_free(d);
	if (bp == 0) return;
	snprintf(path, sizeof(path), "%s/.com.apple.containermanagerd.metadata.plist", dir);
	snprintf(tmp, sizeof(tmp), "%s.tmp", path);
	if ((fd = open(tmp, 0x0201 /* O_WRONLY|O_CREAT */ | 0x0400 /* O_TRUNC */, 0644)) >= 0) {
		write(fd, bp, n); close(fd);
		if (rename(tmp, path) != 0) unlink(tmp);
	}
	free(bp);
}

static void
xattrs(const char *dir, const char *id, const char *schema, const char *uuid)
{
	/* values are the strings without a NUL, as on the Mac (xattr -l prints them) */
	setxattr(dir, "com.apple.containermanager.identifier", id, slen(id), 0, 0);
	setxattr(dir, "com.apple.containermanager.schema-version", schema, slen(schema), 0, 0);
	setxattr(dir, "com.apple.containermanager.uuid", uuid, slen(uuid), 0, 0);
}

/* ~/Library/Application Scripts/<id> (a real folder, rwx------) */
static void
scripts_folder(const struct mcm_user *u, const char *id)
{
	char p[1400];

	if (pj(p, sizeof(p), u->home, "Library/Application Scripts", 0)) mkd(p);
	if (pj(p, sizeof(p), u->home, "Library/Application Scripts", id)) mkd(p);
}

int
mcm_data_container(const struct mcm_user *u, const char *id, char *root, unsigned long size)
{
	static const char *const up4[] = { "Audio", "Calendars", "ColorPickers", "Colors", "ColorSync", "Components", "Compositions", "Dictionaries", "Favorites", "Filters",
	    "FontCollections", "Fonts", "Input Methods", "KeyBindings", "Keyboard Layouts", "Keychains", "Mail", "PDF Services", "QuickLook", "Sounds", "Spelling", 0 };
	static const char *const home4[] = { ".CFUserTextEncoding", "Desktop", "Downloads", "Movies", "Music", "Pictures", 0 };
	static const char *const lib_dirs[] = { "Caches", "Logs", "Saved Application State", 0 };
	char c[1100], data[1200], lib[1300], p[1400], t[1500], uuid[40];
	int i, fresh;

	if (slen(id) == 0 || slen(id) > 200 || id[0] == '.' || id[0] == '/') return 22;
	for (i = 0; id[i]; i++) if (id[i] == '/') return 22;
	if (!pj(p, sizeof(p), u->home, "Library", 0) || !pj(c, sizeof(c), p, "Containers", 0)) return 36;
	mkd(p); mkd(c);
	if (!pj(c, sizeof(c), c, id, 0)) return 36;
	fresh = !exists(c);
	mkd(c);
	if (!pj(data, sizeof(data), c, "Data", 0) || !pj(lib, sizeof(lib), data, "Library", 0)) return 36;
	if (fresh) { uuid_new(uuid); xattrs(c, id, "44", uuid); }
	mkd(data); mkd(lib);
	mkd(pj(p, sizeof(p), data, "Documents", 0) ? p : data);
	mkd(pj(p, sizeof(p), data, "SystemData", 0) ? p : data);
	mkd(pj(p, sizeof(p), data, "tmp", 0) ? p : data);
	for (i = 0; home4[i]; i++) { snprintf(t, sizeof(t), "../../../../%s", home4[i]); mklink(data, home4[i], t); }
	for (i = 0; up4[i]; i++) { snprintf(t, sizeof(t), "../../../../%s", up4[i]); mklink(lib, up4[i], t); }
	for (i = 0; lib_dirs[i]; i++) mkd(pj(p, sizeof(p), lib, lib_dirs[i], 0) ? p : lib);
	/* Application Scripts, Application Support, Images, Preferences hold links to folders one level deeper into the home folder */
	scripts_folder(u, id);
	if (pj(p, sizeof(p), lib, "Application Scripts", 0)) { mkd(p); snprintf(t, sizeof(t), "../../../../../Application Scripts/%s", id); mklink(p, id, t); }
	if (pj(p, sizeof(p), lib, "Application Support", 0)) {
		mkd(p);
		mklink(p, "AddressBook", "../../../../../Application Support/AddressBook");
		mklink(p, "iCloud", "../../../../../Application Support/iCloud");
		mklink(p, "SyncServices", "../../../../../Application Support/SyncServices");
	}
	if (pj(p, sizeof(p), lib, "Images", 0)) { mkd(p); mklink(p, "People", "../../../../../Images/People"); }
	if (pj(p, sizeof(p), lib, "Preferences", 0)) {
		mkd(p);
		mklink(p, "com.apple.security_common.plist", "../../../../../Preferences/com.apple.security_common.plist");
		mklink(p, "com.apple.security.plist", "../../../../../Preferences/com.apple.security.plist");
	}
	if (fresh) metadata(u, c, 2, 44, id, id, uuid);
	if (size && !scpy(root, size, data)) return 36;
	return 0;
}

int
mcm_group_container(const struct mcm_user *u, const char *group, const char *creator, char *root, unsigned long size)
{
	char g[1100], lib[1200], p[1300], t[1400], uuid[40];
	int i, fresh;

	if (slen(group) == 0 || slen(group) > 200 || group[0] == '.' || group[0] == '/') return 22;
	for (i = 0; group[i]; i++) if (group[i] == '/') return 22;
	if (!pj(p, sizeof(p), u->home, "Library", 0) || !pj(g, sizeof(g), p, "Group Containers", 0)) return 36;
	mkd(p); mkd(g);
	if (!pj(g, sizeof(g), g, group, 0)) return 36;
	fresh = !exists(g);
	mkd(g);
	if (fresh) { uuid_new(uuid); xattrs(g, group, "2", uuid); }
	if (!pj(lib, sizeof(lib), g, "Library", 0)) return 36;
	mkd(lib);
	mkd(pj(p, sizeof(p), lib, "Application Support", 0) ? p : lib);
	mkd(pj(p, sizeof(p), lib, "Preferences", 0) ? p : lib);
	mkd(pj(p, sizeof(p), lib, "Caches", 0) ? p : lib);
	scripts_folder(u, group);
	if (pj(p, sizeof(p), lib, "Application Scripts", 0)) { mkd(p); snprintf(t, sizeof(t), "../../../../Application Scripts/%s", group); mklink(p, group, t); }
	if (fresh) metadata(u, g, 7, 2, creator, group, uuid);
	if (size && !scpy(root, size, g)) return 36;
	return 0;
}

int
mcm_container_uuid(const char *container, char *out)
{
	long n = getxattr(container, "com.apple.containermanager.uuid", out, 36, 0, 0);

	if (n != 36) return 0;
	out[36] = 0;
	return 1;
}

int
mcm_group_exists(const struct mcm_user *u, const char *group)
{
	char p[1400];

	return snprintf(p, sizeof(p), "%s/Library/Group Containers/%s", u->home, group) < (int)sizeof(p) && exists(p);
}
