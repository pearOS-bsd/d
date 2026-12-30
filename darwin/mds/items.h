/* mds: item level answers (included by mds.c after the attribute table).
 *   - FetchItems: path -> oid, in the store that holds it or in the file-system-only store of the volume (token | FS_TOKEN)
 *   - FetchAttributeNames: the attribute names the Mac lists for an item (what `mdls PATH` prints are the values of these names)
 *   - the file-system-only store: the 15 kMDItemFS* attributes computed from the file system (items the index does not hold)
 *   - attributes that Apple's importers write for images, audio, PDF and applications, read here from the file itself
 * Everything below was measured on macOS 26.7.2 with Apple's mdls under lldb (docs/development/MDS.md 3.6). */

/* the order of the names is the one of the Mac's store: the list for each kind of item was captured and is kept as it is; a name is listed only when the item has a value (or when the Mac lists
 * it with a null, as the FS tail does) */
static const char *const NM_FS[15] = { "kMDItemFSName", "kMDItemFSSize", "kMDItemFSCreationDate", "kMDItemFSContentChangeDate", "kMDItemFSOwnerUserID", "kMDItemFSOwnerGroupID", "kMDItemFSNodeCount", "kMDItemFSInvisible", "kMDItemFSTypeCode", "kMDItemFSCreatorCode", "kMDItemFSFinderFlags", "kMDItemFSHasCustomIcon", "kMDItemFSIsExtensionHidden", "kMDItemFSIsStationery", "kMDItemFSLabel" };
#define H_FILE "kMDItemContentTypeTree", "kMDItemContentType", "kMDItemPhysicalSize", "kMDItemDisplayName", "_kMDItemDisplayNameWithExtensions", "kMDItemKind", "kMDItemDateAdded_Ranking", "kMDItemDocumentIdentifier", "kMDItemContentCreationDate", "kMDItemContentModificationDate_Ranking", "kMDItemDateAdded", "kMDItemContentCreationDate_Ranking", "kMDItemContentModificationDate", "kMDItemLogicalSize", "kMDItemInterestingDate_Ranking"
static const char *const NM_FILE[] = { H_FILE, NULL };
static const char *const NM_DIR[] = { "kMDItemContentTypeTree", "kMDItemContentType", "kMDItemDisplayName", "_kMDItemDisplayNameWithExtensions", "kMDItemKind", "kMDItemDateAdded_Ranking", "kMDItemDocumentIdentifier", "kMDItemContentCreationDate", "kMDItemContentModificationDate_Ranking", "kMDItemDateAdded", "kMDItemContentCreationDate_Ranking", "kMDItemContentModificationDate", "kMDItemInterestingDate_Ranking", NULL };
static const char *const NM_IMAGE[] = { H_FILE, "kMDItemProfileName", "kMDItemBitsPerSample", "kMDItemHasAlphaChannel", "kMDItemColorSpace", "kMDItemOrientation", "kMDItemPixelWidth", "kMDItemPixelHeight", "kMDItemPixelCount", "kMDItemResolutionWidthDPI", "kMDItemResolutionHeightDPI", NULL };
static const char *const NM_AUDIO[] = { H_FILE, "kMDItemBitsPerSample", "kMDItemMediaTypes", "kMDItemAudioSampleRate", "kMDItemAudioChannelCount", "kMDItemTotalBitRate", "kMDItemAudioBitRate", "kMDItemDurationSeconds", NULL };
static const char *const NM_PDF[] = { "kMDItemContentTypeTree", "kMDItemContentType", "kMDItemPhysicalSize", "kMDItemKind", "kMDItemDateAdded_Ranking", "kMDItemDocumentIdentifier", "kMDItemContentCreationDate", "kMDItemContentModificationDate_Ranking", "kMDItemDateAdded", "kMDItemContentCreationDate_Ranking", "kMDItemContentModificationDate", "kMDItemLogicalSize", "kMDItemInterestingDate_Ranking", "kMDItemVersion", "kMDItemDisplayName", "kMDItemSecurityMethod", "kMDItemNumberOfPages", "kMDItemEncodingApplications", NULL };
static const char *const NM_APP[] = { "kMDItemContentTypeTree", "kMDItemContentType", "kMDItemPhysicalSize", "kMDItemKeywords", "kMDItemKind", "kMDItemDateAdded_Ranking", "kMDItemDocumentIdentifier", "kMDItemContentCreationDate", "kMDItemContentModificationDate_Ranking", "kMDItemDateAdded", "kMDItemContentCreationDate_Ranking", "kMDItemContentModificationDate", "kMDItemLogicalSize", "kMDItemInterestingDate_Ranking", "kMDItemDisplayName", "_kMDItemDisplayNameWithExtensions", "kMDItemAlternateNames", "kMDItemCFBundleIdentifier", "kMDItemExecutableArchitectures", "kMDItemCopyright", "kMDItemDescription", "kMDItemVersion", NULL };

/* ---------- reading the file ---------- */
static u32 be32(const u8 *p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static u32 be16(const u8 *p) { return (u32)p[0] << 8 | p[1]; }
static u32 le32(const u8 *p) { return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }
static u32 le16(const u8 *p) { return (u32)p[0] | (u32)p[1] << 8; }
static long head_of(const char *path, u8 *buf, unsigned long cap) { int fd = open(path, 0, 0); long n; if (fd < 0) return -1; n = read(fd, buf, cap); close(fd); return n; }
static int conforms(const ent_t *e, const char *uti) {	/* the content type of the item conforms to uti (the tree of kMDItemContentTypeTree) */
	int ki, u = uti_index(e, &ki), t[40], n = 0, i; if (u < 0) return 0; ut_tree(u, t, &n, 40); for (i = 0; i < n; i++) if (!strcmp(ut_name[t[i]], uti)) return 1; return 0;
}

/* ---------- images: PNG, JPEG, GIF (what ImageIO's importer writes) ---------- */
typedef struct { int ok; u32 w, h, bits; const char *space; int alpha; i64 dpix, dpiy; char profile[96]; int orient; } img_t;
static void icc_name(const u8 *p, unsigned long n, char *out, unsigned long cap) {	/* the "desc" tag of an ICC profile: the name shown by mdls */
	u32 tags, i; if (n < 132) return; tags = be32(p + 128);
	for (i = 0; i < tags && 132 + (unsigned long)i * 12 + 12 <= n; i++) { const u8 *t = p + 132 + i * 12; if (!memcmp(t, "desc", 4)) { u32 off = be32(t + 4), sz = be32(t + 8); if ((unsigned long)off + sz > n) return;
			if (sz >= 12 && !memcmp(p + off, "desc", 4)) { u32 l = be32(p + off + 8); if (l && l < cap && off + 12 + l <= n) { memcpy(out, p + off + 12, l); out[l - 1] = 0; } }	/* v2: ASCII count + text */
			else if (sz >= 12 && !memcmp(p + off, "mluc", 4) && sz >= 28) { u32 l = be32(p + off + 20), o = be32(p + off + 24), k; if (o + l <= sz && l / 2 < cap) { for (k = 0; k < l / 2; k++) out[k] = (char)p[off + o + k * 2 + 1]; out[l / 2] = 0; } }
			return; } }
}
static int img_read(const ent_t *e, img_t *im) {
	static u8 b[1 << 17]; long n; memset(im, 0, sizeof *im); n = head_of(e->path, b, sizeof b); if (n < 24) return 0;
	if (!memcmp(b, "\x89PNG\r\n\x1a\n", 8) && !memcmp(b + 12, "IHDR", 4)) {
		u32 depth = b[24], ct = b[25], ch = ct == 0 ? 1 : ct == 2 ? 3 : ct == 3 ? 1 : ct == 4 ? 2 : 4; long o = 8; im->w = be32(b + 16); im->h = be32(b + 20);
		im->bits = ct == 3 ? 8 : depth * ch; im->space = (ct == 0 || ct == 4) ? "Gray" : "RGB"; im->alpha = ct == 4 || ct == 6;
		while (o + 12 <= n) { u32 l = be32(b + o); const u8 *c = b + o + 8; if (!memcmp(b + o + 4, "pHYs", 4) && l == 9 && b[o + 16] == 1) { im->dpix = (i64)(be32(c) * 0.0254 + 0.5); im->dpiy = (i64)(be32(c + 4) * 0.0254 + 0.5); }
			if (!memcmp(b + o + 4, "IDAT", 4)) break; o += 12 + (long)l; }
		im->ok = 1; return 1;
	}
	if (b[0] == 0xff && b[1] == 0xd8) {
		long o = 2; static u8 icc[1 << 16]; unsigned long ic = 0;
		while (o + 4 <= n && b[o] == 0xff) { u32 m = b[o + 1], l = be16(b + o + 2); const u8 *c = b + o + 4;
			if (m == 0xe0 && l >= 16 && !memcmp(c, "JFIF", 4) && c[7] == 1) { im->dpix = (i64)be16(c + 8); im->dpiy = (i64)be16(c + 10); }
			if (m == 0xe2 && l > 16 && !memcmp(c, "ICC_PROFILE", 11) && ic + l - 16 < sizeof icc) { memcpy(icc + ic, c + 14, l - 16); ic += l - 16; }
			if (m == 0xe1 && l > 20 && !memcmp(c, "Exif", 4)) { const u8 *t = c + 6; int le = t[0] == 'I'; u32 ifd = le ? le32(t + 4) : be32(t + 4); if (ifd + 2 < l) { u32 cnt = le ? le16(t + ifd) : be16(t + ifd), k; for (k = 0; k < cnt && ifd + 2 + k * 12 + 12 < l - 6; k++) { const u8 *en = t + ifd + 2 + k * 12; if ((le ? le16(en) : be16(en)) == 0x112) im->orient = (int)(le ? le16(en + 8) : be16(en + 8)); } } }
			if ((m >= 0xc0 && m <= 0xc3) || (m >= 0xc5 && m <= 0xc7) || (m >= 0xc9 && m <= 0xcb)) { u32 comps = c[5]; im->h = be16(c + 1); im->w = be16(c + 3); im->bits = c[0] * comps; im->space = comps == 1 ? "Gray" : comps == 4 ? "CMYK" : "RGB"; im->ok = 1; break; }
			o += 2 + l; }
		if (ic) icc_name(icc, ic, im->profile, sizeof im->profile);
		return im->ok;
	}
	if (!memcmp(b, "GIF8", 4) && (b[4] == '7' || b[4] == '9') && b[5] == 'a') { im->w = le16(b + 6); im->h = le16(b + 8); im->bits = 24; im->space = "RGB"; im->alpha = 0; strlcpy(im->profile, "sRGB IEC61966-2.1", sizeof im->profile); im->ok = 1; return 1; }
	return 0;
}
static node *image_value(const ent_t *e, const char *a) {
	static img_t im; static char last[1024]; static i64 lastm; if (strcmp(last, e->path) || lastm != e->mtime_ns + e->mtime) { img_read(e, &im); strlcpy(last, e->path, sizeof last); lastm = e->mtime_ns + e->mtime; }
	if (!im.ok) return NULL;
	if (!strcmp(a, "kMDItemPixelWidth")) return n_int(im.w); if (!strcmp(a, "kMDItemPixelHeight")) return n_int(im.h); if (!strcmp(a, "kMDItemPixelCount")) return n_int((i64)im.w * im.h);
	if (!strcmp(a, "kMDItemBitsPerSample")) return n_int(im.bits); if (!strcmp(a, "kMDItemColorSpace")) return n_str(im.space); if (!strcmp(a, "kMDItemHasAlphaChannel")) return n_int(im.alpha);
	if (!strcmp(a, "kMDItemOrientation")) return n_int(im.orient);
	if (!strcmp(a, "kMDItemResolutionWidthDPI")) return im.dpix ? n_int(im.dpix) : NULL; if (!strcmp(a, "kMDItemResolutionHeightDPI")) return im.dpiy ? n_int(im.dpiy) : NULL;
	if (!strcmp(a, "kMDItemProfileName")) return im.profile[0] ? n_str(adup(im.profile)) : NULL;
	return NULL;
}

/* ---------- audio: AIFF and WAVE headers ---------- */
typedef struct { int ok; u32 rate, ch, bits; double secs; } aud_t;
static double ext80(const u8 *p) { int ex = (int)(be16(p) & 0x7fff) - 16383; double m = ((double)be32(p + 2) * 4294967296.0 + be32(p + 6)); int i; for (i = 0; i < 63 - ex; i++) m /= 2; return m; }
static int aud_read(const ent_t *e, aud_t *a) {
	static u8 b[4096]; long n; memset(a, 0, sizeof *a); n = head_of(e->path, b, sizeof b); if (n < 44) return 0;
	if (!memcmp(b, "FORM", 4) && (!memcmp(b + 8, "AIFF", 4) || !memcmp(b + 8, "AIFC", 4))) { long o = 12;
		while (o + 8 <= n) { u32 l = be32(b + o + 4); if (!memcmp(b + o, "COMM", 4) && o + 8 + 18 <= n) { u32 frames = be32(b + o + 10); a->ch = be16(b + o + 8); a->bits = be16(b + o + 14); a->rate = (u32)ext80(b + o + 16); a->secs = a->rate ? (double)frames / a->rate : 0; a->ok = a->rate != 0; return a->ok; } o += 8 + l + (l & 1); } return 0; }
	if (!memcmp(b, "RIFF", 4) && !memcmp(b + 8, "WAVE", 4)) { long o = 12; u32 byterate = 0;
		while (o + 8 <= n) { u32 l = le32(b + o + 4); if (!memcmp(b + o, "fmt ", 4) && o + 8 + 16 <= n) { a->ch = le16(b + o + 10); a->rate = le32(b + o + 12); byterate = le32(b + o + 16); a->bits = le16(b + o + 22); }
			if (!memcmp(b + o, "data", 4)) { a->secs = byterate ? (double)l / byterate : 0; a->ok = a->rate != 0; return a->ok; } o += 8 + l + (l & 1); } }
	return 0;
}
static node *audio_value(const ent_t *e, const char *a) {
	aud_t au; if (!aud_read(e, &au)) return NULL;
	if (!strcmp(a, "kMDItemAudioSampleRate")) return n_int(au.rate); if (!strcmp(a, "kMDItemAudioChannelCount")) return n_int(au.ch); if (!strcmp(a, "kMDItemBitsPerSample")) return n_int(au.bits);
	if (!strcmp(a, "kMDItemTotalBitRate") || !strcmp(a, "kMDItemAudioBitRate")) return n_int((i64)au.rate * au.ch * au.bits); if (!strcmp(a, "kMDItemDurationSeconds")) return n_dbl(au.secs);
	if (!strcmp(a, "kMDItemMediaTypes")) { node *r = n_arr(); add(r, n_str("Sound")); return r; }
	return NULL;
}

/* ---------- PDF: header version, page count, security ---------- */
static node *pdf_value(const ent_t *e, const char *a) {
	static u8 b[1 << 20]; long n = head_of(e->path, b, sizeof b - 1), i, pages = 0; char ver[8]; if (n < 8 || memcmp(b, "%PDF-", 5)) return NULL; b[n] = 0;
	if (!strcmp(a, "kMDItemVersion")) { memcpy(ver, b + 5, 3); ver[3] = 0; return n_str(adup(ver)); }
	if (!strcmp(a, "kMDItemSecurityMethod")) return n_str(strstr((char *)b, "/Encrypt") ? "Password Encrypted" : "None");
	if (!strcmp(a, "kMDItemNumberOfPages")) { for (i = 0; i + 6 < n; i++) if (!memcmp(b + i, "/Count ", 7)) { long v = 0, k = i + 7; while (b[k] >= '0' && b[k] <= '9') v = v * 10 + (b[k++] - '0'); if (v > pages) pages = v; }	/* the page tree root has the largest /Count */
		if (!pages) for (i = 0; i + 6 < n; i++) if (!memcmp(b + i, "/Type/Page", 10) || !memcmp(b + i, "/Type /Page", 11)) { if (b[i + (b[i + 5] == ' ' ? 11 : 10)] != 's') pages++; }
		return pages ? n_int(pages) : NULL; }
	return NULL;
}

/* ---------- applications: Info.plist and the architectures of the executable ---------- */
extern void *CFDataCreate(void *, const u8 *, long); extern void *CFPropertyListCreateWithData(void *, void *, u64, void *, void *); extern const void *CFDictionaryGetValue(void *, const void *);
extern unsigned long CFGetTypeID(const void *); extern unsigned long CFStringGetTypeID(void); extern unsigned long CFDictionaryGetTypeID(void); extern unsigned char CFStringGetCString(const void *, char *, long, u32); extern void CFRelease(const void *);
static int plist_str(void *d, const char *key, char *out, unsigned long cap) {
	void *k = CFStringCreateWithCString(NULL, key, 0x08000100); const void *v = d ? CFDictionaryGetValue(d, k) : NULL; int ok = 0; CFRelease(k);
	if (v && CFGetTypeID(v) == CFStringGetTypeID()) ok = CFStringGetCString(v, out, (long)cap, 0x08000100); return ok;
}
static void *app_plist(const ent_t *e) {
	static u8 b[1 << 20]; char p[2200]; long n; void *dt, *pl; snprintf(p, sizeof p, "%s/Contents/Info.plist", e->path); n = head_of(p, b, sizeof b); if (n <= 0) return NULL;
	dt = CFDataCreate(NULL, b, n); pl = CFPropertyListCreateWithData(NULL, dt, 0, NULL, NULL); CFRelease(dt); if (pl && CFGetTypeID(pl) != CFDictionaryGetTypeID()) { CFRelease(pl); pl = NULL; } return pl;
}
static node *app_value(const ent_t *e, const char *a) {
	void *pl = app_plist(e); char v[300]; node *r = NULL; if (!pl) return NULL;
	if (!strcmp(a, "kMDItemCFBundleIdentifier")) { if (plist_str(pl, "CFBundleIdentifier", v, sizeof v)) r = n_str(adup(v)); }
	else if (!strcmp(a, "kMDItemVersion")) { if (plist_str(pl, "CFBundleShortVersionString", v, sizeof v) || plist_str(pl, "CFBundleVersion", v, sizeof v)) r = n_str(adup(v)); }
	else if (!strcmp(a, "kMDItemCopyright")) r = n_str(plist_str(pl, "NSHumanReadableCopyright", v, sizeof v) ? adup(v) : "");
	else if (!strcmp(a, "kMDItemDescription")) r = n_str(plist_str(pl, "CFBundleGetInfoString", v, sizeof v) ? adup(v) : "");
	else if (!strcmp(a, "kMDItemKeywords")) r = n_str("");
		else if (!strcmp(a, "kMDItemExecutableArchitectures")) {
		char x[300], f[2400]; static u8 h[512]; long n; u32 cnt, i, ncpu = 0; u32 cpu[8]; if (!plist_str(pl, "CFBundleExecutable", x, sizeof x)) goto done;
		snprintf(f, sizeof f, "%s/Contents/MacOS/%s", e->path, x); n = head_of(f, h, sizeof h); if (n < 32) goto done;
		if (be32(h) == 0xcafebabe) { cnt = be32(h + 4); for (i = 0; i < cnt && i < 8 && 8 + i * 20 + 8 <= (u32)n; i++) cpu[ncpu++] = be32(h + 8 + i * 20); }
		else if (le32(h) == 0xfeedfacf || le32(h) == 0xfeedface) cpu[ncpu++] = le32(h + 4);
		if (ncpu) { r = n_arr(); for (i = 0; i < ncpu; i++) if (cpu[i] == 0x0100000c) add(r, n_str("arm64")); for (i = 0; i < ncpu; i++) if (cpu[i] != 0x0100000c) add(r, n_str(cpu[i] == 0x01000007 ? "x86_64" : cpu[i] == 0x0100000c ? "arm64" : cpu[i] == 7 ? "i386" : cpu[i] == 12 ? "arm" : "unknown")); }
	}
done:	CFRelease(pl); return r;
}
static node *extra_value(const ent_t *e, const char *a) {	/* attributes of importers: read from the file by the kind of the item */
	if (e->imp) return NULL;	/* an importer read this file: what it did not set, the item does not have */
	if (ent_isdir(e)) return !strncmp(a, "kMDIt", 5) && ext_hidden(e) ? app_value(e, a) : NULL;
	if (!strncmp(a, "kMDItem", 7)) { if (conforms(e, "public.image")) { node *r = image_value(e, a); if (r) return r; } if (conforms(e, "public.audio")) { node *r = audio_value(e, a); if (r) return r; } if (conforms(e, "com.adobe.pdf")) return pdf_value(e, a); }
	return NULL;
}

/* ---------- the file-system-only store (what FetchAttributes answers for an item the index does not hold) ---------- */
static node *fs_value(const ent_t *e, const char *a) {	/* values the Mac computes from the file system: no nulls, bools for the flags, the size and the node count both give the size (a folder: its entries, hidden ones too) */
	int isdir = ent_isdir(e);
	if (!strcmp(a, "kMDItemFSName")) return n_str(e->name);
	if (!strcmp(a, "kMDItemFSSize") || !strcmp(a, "kMDItemFSNodeCount")) return n_int(isdir ? node_count(e) : e->size);
	if (!strcmp(a, "kMDItemFSCreationDate")) return n_date(cfdate(e->btime, e->btime_ns)); if (!strcmp(a, "kMDItemFSContentChangeDate")) return n_date(cfdate(e->mtime, e->mtime_ns));
	if (!strcmp(a, "kMDItemFSOwnerUserID")) return n_int(e->uid); if (!strcmp(a, "kMDItemFSOwnerGroupID")) return n_int(e->gid);
	if (!strcmp(a, "kMDItemFSInvisible")) return n_bool(e->name[0] == '.');
	if (!strcmp(a, "kMDItemFSTypeCode") || !strcmp(a, "kMDItemFSCreatorCode") || !strcmp(a, "kMDItemFSFinderFlags") || !strcmp(a, "kMDItemFSLabel")) return n_int(0);
	if (!strcmp(a, "kMDItemFSHasCustomIcon") || !strcmp(a, "kMDItemFSIsExtensionHidden") || !strcmp(a, "kMDItemFSIsStationery")) return n_bool(0);
	return NULL;
}
/* items outside the index are kept for a while so that the attribute calls that follow FetchItems can find them again (the Mac asks the file system with fsgetpath) */
#define NFSC 64
static ent_t fsc[NFSC]; static u32 fsc_tok[NFSC], fsc_n;
static ent_t *fsc_find(u32 tok, u64 oid) { u32 i; for (i = 0; i < NFSC; i++) if (fsc[i].path && fsc_tok[i] == tok && fsc[i].oid == oid) return &fsc[i]; return NULL; }
static ent_t *fsc_put(u32 tok, const char *path, const u8 *st) {
	u32 k = fsc_n++ % NFSC; ent_t *e = &fsc[k]; u16 mode = *(u16 *)(st + 4); free(e->path); free(e->imp); memset(e, 0, sizeof *e);
	e->oid = *(u64 *)(st + 8); e->path = strdup_(path); e->name = strrchr(e->path, '/'); e->name = e->name ? e->name + 1 : e->path; if (!e->name[0]) e->name = e->path; e->mode = mode; e->dev = *(u32 *)st; e->size = *(i64 *)(st + 96);
	e->mtime = *(i64 *)(st + 48); e->mtime_ns = *(i64 *)(st + 56); e->btime = *(i64 *)(st + 80); e->btime_ns = *(i64 *)(st + 88); e->ctime = *(i64 *)(st + 64); e->uid = *(u32 *)(st + 16); e->gid = *(u32 *)(st + 20); e->blocks = *(i64 *)(st + 104);
	fsc_tok[k] = tok; return e;
}

/* ---------- FetchItems / FetchAttributeNames ---------- */
static ent_t *ix_find_ino(u32 dev, u64 ino) { int i; for (i = hoid[hnum(ino)]; i; i = ix[i - 1].onext) if (ix[i - 1].path && ix[i - 1].oid == ino && ix[i - 1].dev == dev) return &ix[i - 1]; return NULL; }
static const char *kind_class(const ent_t *e) { if (ent_isdir(e)) return ext_hidden(e) ? "app" : conforms(e, "com.apple.package") ? "file" : "dir"; if (conforms(e, "public.image")) return "image"; if (conforms(e, "public.audio")) return "audio"; if (conforms(e, "com.adobe.pdf")) return "pdf"; return "file"; }
static void xattr_names(const ent_t *e, node *r);
static node *names_for(const ent_t *e, int fsonly) {
	node *r = n_arr(); const char *const *t = NULL; int i;
	if (!fsonly) { const char *c = kind_class(e); t = !strcmp(c, "dir") ? NM_DIR : !strcmp(c, "image") ? NM_IMAGE : !strcmp(c, "audio") ? NM_AUDIO : !strcmp(c, "pdf") ? NM_PDF : !strcmp(c, "app") ? NM_APP : NM_FILE;
		for (i = 0; t[i]; i++) { node *v = attr_value(e, t[i]); if (v) add(r, n_str(t[i])); }
		{ int has = 0; for (i = 0; t[i]; i++) if (!strcmp(t[i], "kMDItemAlternateNames")) has = 1; if (!has && attr_value(e, "kMDItemAlternateNames")) add(r, n_str("kMDItemAlternateNames")); } }
	if (!fsonly && e->imp) { node *d = plist_decode(e->imp, e->implen, NULL); int k, j; if (d && d->type == N_DICT) for (k = 0; k + 1 < d->nkid; k += 2) { const char *nm = d->kid[k]->s; if (!nm || !strcmp(nm, "kMDItemTextContent")) continue;	/* what the importer set; mdls does not list the text */
		for (j = 0; j < r->nkid && strcmp(r->kid[j]->s, nm); j++) {}
		if (j == r->nkid) add(r, n_str(nm)); } }
	if (!fsonly) xattr_names(e, r);
	for (i = 0; i < 15; i++) add(r, n_str(NM_FS[i])); return r;
}
/* {message: FetchItems, fetchParams (md03 [path]), timeout}: reply {status, oids}; one sequence per path: store << 32 | 0xadd << 16 | 1, then the file id (the inode); a path without an item is answered with store 0 and oid 0 */
static void items_reply(xpc_object_t m, xpc_object_t r) {
	unsigned long fl = 0; const void *fp = xpc_dictionary_get_data(m, "fetchParams", &fl); node *paths = fp ? plist_decode(fp, fl, NULL) : NULL; u64 w[64]; u32 nw = 0, k; xpc_dictionary_set_int64(r, "status", 0);
	ixlock();
	for (k = 0; paths && k < (u32)paths->nkid && nw + 2 <= 64; k++) {
		const char *p = paths->kid[k]->s; u8 st[144]; ent_t *e; int v; u32 tok; char alt[2048]; if (!p) continue;
		if (!lstat_(p, st) && (*(u16 *)(st + 4) & 0xf000) == 0xa000) goto none;	/* a symbolic link itself: not found, as on the Mac */
		if (stat_(p, st)) { if (!strncmp(p, "/System/Volumes/Data/", 21) && !stat_(p + 20, st)) p += 20; else goto none; }
		e = ix_find_ino(*(u32 *)st, *(u64 *)(st + 8)); v = e ? (int)e->vol : vol_prefix(!strncmp(p, "/System/Volumes/Data/", 21) ? p + 20 : p); (void)alt;
		if (v < 0) { u32 i; for (i = 0; i < (u32)nvols; i++) if (vols[i].dev == *(u32 *)st) { v = (int)i; break; } } if (v < 0) v = 0;
		if (e) tok = store_token(v); else { tok = store_token(v) | FS_TOKEN; fsc_put(tok, p, st); }
		w[nw++] = (u64)tok << 32 | 0xaddUL << 16 | 1; w[nw++] = *(u64 *)(st + 8); continue;
	none:	/* not found keeps its place: store 0, one oid, 0 */
		w[nw++] = 0xaddUL << 16 | 1; w[nw++] = 0;
	}
	ixunlock(); if (nw) xpc_dictionary_set_data(r, "oids", w, nw * 8UL);
}
/* an item by the oid sequences of a request: *fsonly says which store held it */
static ent_t *item_by_oid(const u64 *o, u32 nw, u32 *at, int *fsonly) {
	u32 cnt, store; ent_t *e; if (*at >= nw) return NULL; cnt = o[*at] & 0xffff; store = o[*at] >> 32; if (*at + 1 >= nw) return NULL;
	e = (store & FS_TOKEN) ? fsc_find(store, o[*at + 1]) : by_oid(o[*at + 1], store); *fsonly = (store & FS_TOKEN) != 0; (void)cnt; return e;
}
static void names_reply(xpc_object_t m, xpc_object_t r) {
	unsigned long n = 0; const u64 *o = xpc_dictionary_get_data(m, "oids", &n); u32 at = 0, l; int fsonly = 0; ent_t *e; ixlock(); e = o ? item_by_oid(o, (u32)(n / 8), &at, &fsonly) : NULL; if (e && !fsonly) import_entry(e);
	{ node *a = e ? names_for(e, fsonly) : n_arr(); u8 *b = plist_bytes(a, &l); ixunlock(); xpc_dictionary_set_int64(r, "status", 0); xpc_dictionary_set_data(r, "plistBytes", b, l); free(b); }
}
