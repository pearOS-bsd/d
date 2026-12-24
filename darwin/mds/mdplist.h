/* md03 plist encoder of mds (see mds.c); needs u8/u32/i64/NULL, malloc/calloc/realloc/free/memcpy/memset/strlen declared by the includer */
#ifndef MDPLIST_H
#define MDPLIST_H
/* ---------- md03 plist bytes ("432130dm" = "md031234" little endian), found by diffing Apple's encoder (_MDPlistBytesAppendPlist) on the Mac ----------
 * 16-byte header: magic (8), A = slots after the magic slot (u32), B = slots of the body = index of the table header - 2 (u32).  Everything is made of 8-byte slots:
 * record = tag u32 (type << 24 | slots of the record) + value u32 + payload slots.  Body, preorder: a container or string gets a MARKER (type 2, value = running id);
 * a string is then a record type 7 (value = bytes used in its last slot, 1..8, 0 when empty; bytes padded to a slot); scalars are inline records: bool (type 1, value 0/1), null (type 0, value 1),
 * and a run of equal numbers is ONE record (int64 type 0x84, double 0x85, date 0x86, uuid 0x0e; value = count).  After the body a table (type 0x88, value 0) of one
 * entry per marker: tag = kind << 24 | slot index of its marker, value = element count (array 0x0a, dict 0x0d: keys and values) or the same last-slot byte count (ascii string 0x0c, UTF-16 0x1c, data 0x0b). */
enum { N_STR = 1, N_INT, N_BOOL, N_UUID, N_ARR, N_DICT, N_NULL, N_DATA, N_DATE, N_DBL };
typedef struct node { int type; double dbl; i64 num; const char *s; u32 dlen; u8 uuid[16]; struct node **kid; int nkid, ckid; } node;
#ifndef MD_ALLOC	/* mds defines both: nodes and their strings are request memory there */
#define MD_ALLOC(n) calloc(1, n)
#define MD_REALLOC(old, oldn, newn) realloc(old, newn)
#endif
static node *nn(int type) { node *n = MD_ALLOC(sizeof *n); n->type = type; return n; }
static node *n_str(const char *s) { node *n = nn(N_STR); n->s = s; return n; }
static node *n_int(i64 v) { node *n = nn(N_INT); n->num = v; return n; }
static node *n_bool(int v) { node *n = nn(N_BOOL); n->num = v; return n; }
static node *n_uuid(const u8 *u) { node *n = nn(N_UUID); memcpy(n->uuid, u, 16); return n; }
static node *n_data(const void *p, u32 len) { node *n = nn(N_DATA); n->s = p; n->dlen = len; return n; }
static node *n_date(double cf) { node *n = nn(N_DATE); n->dbl = cf; return n; }
static node *n_dbl(double v) { node *n = nn(N_DBL); n->dbl = v; return n; }
static node *n_null(void) { return nn(N_NULL); }
static node *n_arr(void) { return nn(N_ARR); }
static node *n_dict(void) { return nn(N_DICT); }
static void add(node *p, node *c) { if (p->nkid == p->ckid) { p->ckid = p->ckid ? p->ckid * 2 : 8; p->kid = MD_REALLOC(p->kid, p->nkid * sizeof *p->kid, p->ckid * sizeof *p->kid); } p->kid[p->nkid++] = c; }
static void put(node *d, const char *k, node *v) { add(d, n_str(k)); add(d, v); }
typedef struct { u8 *b; u32 len, cap; u32 marker; u32 ntoc, ctoc; u32 *toc; int lastrun; u32 runoff; } enc_t;
static u32 *slot(enc_t *e, u32 nslots) { u32 need = e->len + nslots * 8; if (need > e->cap) { e->cap = need * 2; e->b = realloc(e->b, e->cap); } u32 *p = (u32 *)(e->b + e->len); memset(p, 0, nslots * 8); e->len = need; return p; }
static void toc(enc_t *e, u32 kind, u32 sl, u32 val) { if (e->ntoc * 2 == e->ctoc) { e->ctoc = e->ctoc ? e->ctoc * 2 : 64; e->toc = realloc(e->toc, e->ctoc * 4); } e->toc[e->ntoc * 2] = kind << 24 | sl; e->toc[e->ntoc * 2 + 1] = val; e->ntoc++; }
static u32 mark(enc_t *e, u32 kind, u32 val) { u32 sl = e->len / 8; u32 *m = slot(e, 1); m[0] = 0x02000001; m[1] = ++e->marker; toc(e, kind, sl, val); return sl; }
static int has_nonascii(const char *s) { for (; *s; s++) if ((u8)*s >= 0x80) return 1; return 0; }
static void enc_node(enc_t *e, node *n) {
	u32 i, *r;
	if (n->type != N_INT && n->type != N_UUID && n->type != N_NULL && n->type != N_DATE && n->type != N_DBL) e->lastrun = 0;
	switch (n->type) {
	case N_ARR: case N_DICT: mark(e, n->type == N_ARR ? 0x0a : 0x0d, n->nkid); for (i = 0; i < (u32)n->nkid; i++) enc_node(e, n->kid[i]); break;
	case N_STR: {
		u32 len = strlen(n->s), k = 0; u8 *tmp = NULL; const u8 *d = (const u8 *)n->s; int wide = has_nonascii(n->s);
		if (wide) { u32 cp; tmp = malloc(len * 2 + 4); tmp[k++] = 0xff; tmp[k++] = 0xfe;	/* UTF-16LE with a BOM (the encoder of Apple's does this for any non-ASCII text) */
			for (i = 0; i < len;) { u8 c = d[i]; if (c < 0x80) { cp = c; i += 1; } else if (c < 0xe0) { cp = (c & 31) << 6 | (d[i + 1] & 63); i += 2; } else if (c < 0xf0) { cp = (c & 15) << 12 | (d[i + 1] & 63) << 6 | (d[i + 2] & 63); i += 3; } else { cp = (c & 7) << 18 | (d[i + 1] & 63) << 12 | (d[i + 2] & 63) << 6 | (d[i + 3] & 63); i += 4; }
				if (cp >= 0x10000) { cp -= 0x10000; u32 hi = 0xd800 + (cp >> 10), lo = 0xdc00 + (cp & 0x3ff); tmp[k++] = hi; tmp[k++] = hi >> 8; tmp[k++] = lo; tmp[k++] = lo >> 8; } else { tmp[k++] = cp; tmp[k++] = cp >> 8; } }
			d = tmp; len = k; }
		u32 ns = (len + 7) / 8, lastb = len ? ((len - 1) & 7) + 1 : 0;	/* the value is the number of bytes used in the last slot (the length follows from the record size) */
		mark(e, wide ? 0x1c : 0x0c, lastb); r = slot(e, 1 + ns); r[0] = 0x07000000 | (1 + ns); r[1] = lastb; memcpy(r + 2, d, len); free(tmp); break; }
	case N_DATA: { u32 len = n->dlen, ns = (len + 7) / 8, lastb = len ? ((len - 1) & 7) + 1 : 0; mark(e, 0x0b, lastb); r = slot(e, 1 + ns); r[0] = 0x07000000 | (1 + ns); r[1] = lastb; memcpy(r + 2, n->s, len); break; }
	case N_NULL: if (e->lastrun == 0x100) { ((u32 *)(e->b + e->runoff))[1]++; break; } e->runoff = e->len; r = slot(e, 1); r[0] = 0x00000001; r[1] = 1; e->lastrun = 0x100; break;	/* adjacent nulls are one record: value = count */
	case N_BOOL: r = slot(e, 1); r[0] = 0x01000001; r[1] = n->num ? 1 : 0; break;
	case N_INT: case N_UUID: case N_DATE: case N_DBL: {
		u32 type = n->type == N_INT ? 0x84 : n->type == N_DATE ? 0x86 : n->type == N_DBL ? 0x85 : 0x0e, per = n->type == N_UUID ? 2 : 1; u32 *hd;
		if (e->lastrun == (int)type) { hd = (u32 *)(e->b + e->runoff); hd[1]++; hd[0] = type << 24 | (1 + hd[1] * per); r = slot(e, per); }
		else { e->runoff = e->len; hd = slot(e, 1 + per); hd[0] = type << 24 | (1 + per); hd[1] = 1; r = hd + 2; e->lastrun = type; }
		/* slot() may have moved the buffer: recompute is not needed, r points into the new block of the same call */
		if (n->type == N_INT) memcpy(r, &n->num, 8); else if (n->type == N_DATE || n->type == N_DBL) memcpy(r, &n->dbl, 8); else memcpy(r, n->uuid, 16); break; }
	}
}
/* encode one plist: returns a malloc'd md03 blob */
static u8 *plist_bytes(node *root, u32 *len) {
	enc_t e; u32 i, *p, *t; memset(&e, 0, sizeof e); slot(&e, 2); enc_node(&e, root);
	u32 bodyslots = e.len / 8 - 1; t = slot(&e, 1 + e.ntoc); t[0] = 0x88000000 | (1 + e.ntoc);
	for (i = 0; i < e.ntoc; i++) { t[2 + i * 2] = e.toc[i * 2]; t[3 + i * 2] = e.toc[i * 2 + 1]; }
	p = (u32 *)e.b; memcpy(p, "432130dm", 8); p[2] = e.len / 8 - 1; p[3] = bodyslots; free(e.toc); *len = e.len; return e.b;
}


/* decoder (the inverse of plist_bytes; double and date records are skipped): the first plist of a blob, strings and data copied; *used = bytes consumed, so the next plist of the blob can follow */
typedef struct { node *root; node *st[64]; u32 rem[64]; int sp; } dec_t;
static void dec_emit(dec_t *d, node *n, u32 count) {
	if (!d->root) d->root = n; else if (d->sp) { add(d->st[d->sp - 1], n); d->rem[d->sp - 1]--; while (d->sp && d->rem[d->sp - 1] == 0) d->sp--; }
	if ((n->type == N_ARR || n->type == N_DICT) && count && d->sp < 64) { d->st[d->sp] = n; d->rem[d->sp++] = count; }
}
static node *plist_decode(const u8 *in, u32 len, u32 *used) {
	const u32 *w = (const u32 *)in; u32 A, B, tocslot, nent, ent = 0, pos = 2; dec_t d; memset(&d, 0, sizeof d);
	if (len < 16 || memcmp(in, "432130dm", 8)) return NULL;
	A = w[2]; B = w[3]; if ((u64)(A + 1) * 8 > len || B + 1 >= A + 1) return NULL; if (used) *used = (A + 1) * 8;
	tocslot = B + 1; nent = (w[tocslot * 2] & 0xffffff) - 1;
	while (pos < tocslot) {
		u32 tag = w[pos * 2], val = w[pos * 2 + 1], type = tag >> 24, ns = tag & 0xffffff, k; if (!ns) break;
		if (type == 2) {
			u32 e, kind, v; if (ent >= nent) break; e = tocslot + 1 + ent++; kind = w[e * 2] >> 24; v = w[e * 2 + 1];
			if (kind == 0x0a || kind == 0x0d) { dec_emit(&d, nn(kind == 0x0a ? N_ARR : N_DICT), v); pos += 1; }
			else { u32 ns2 = w[(pos + 1) * 2] & 0xffffff, lastb = w[(pos + 1) * 2 + 1], dl = ns2 > 1 ? (ns2 - 2) * 8 + lastb : 0; u8 *buf = MD_ALLOC(dl + 2); node *n;
				memcpy(buf, &w[(pos + 2) * 2], dl); buf[dl] = 0; buf[dl + 1] = 0;
				if (kind == 0x0b) n = n_data(buf, dl); else if (kind == 0x0c) n = n_str((char *)buf);
				else { char *o = MD_ALLOC(dl * 2 + 4); u32 j, q = 0; for (j = 2; j + 1 < dl; j += 2) { u32 cp = buf[j] | buf[j + 1] << 8; if (cp >= 0xd800 && cp < 0xdc00 && j + 3 < dl) { cp = 0x10000 + ((cp - 0xd800) << 10) + ((buf[j + 2] | buf[j + 3] << 8) - 0xdc00); j += 2; }
					if (cp < 0x80) o[q++] = cp; else if (cp < 0x800) { o[q++] = 0xc0 | cp >> 6; o[q++] = 0x80 | (cp & 63); } else if (cp < 0x10000) { o[q++] = 0xe0 | cp >> 12; o[q++] = 0x80 | ((cp >> 6) & 63); o[q++] = 0x80 | (cp & 63); } else { o[q++] = 0xf0 | cp >> 18; o[q++] = 0x80 | ((cp >> 12) & 63); o[q++] = 0x80 | ((cp >> 6) & 63); o[q++] = 0x80 | (cp & 63); } } o[q] = 0; n = n_str(o); }
				dec_emit(&d, n, 0); pos += 1 + ns2; }
			continue;
		}
		if (type == 1) dec_emit(&d, n_bool(val), 0);
		else if (type == 0) for (k = 0; k < val; k++) dec_emit(&d, n_null(), 0);
		else if (type == 0x84) for (k = 0; k < val; k++) { i64 x; memcpy(&x, &w[(pos + 1 + k) * 2], 8); dec_emit(&d, n_int(x), 0); }
		else if (type == 0x85 || type == 0x86) for (k = 0; k < val; k++) { double x; memcpy(&x, &w[(pos + 1 + k) * 2], 8); dec_emit(&d, type == 0x86 ? n_date(x) : n_dbl(x), 0); }
		else if (type == 0x0e) for (k = 0; k < val; k++) dec_emit(&d, n_uuid((const u8 *)&w[(pos + 1 + k * 2) * 2]), 0);
		pos += ns;
	}
	return d.root;
}
#endif
