/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * The third service of opendirectoryd: com.apple.system.opendirectoryd.api, what OpenDirectory.framework talks to.  Only the calls of
 * pam_opendirectory (checkpw, authd) are served: node, record query, authentication allowed, verify password.  The wire was recorded
 * from Apple's framework on macOS 26.7.2 (docs development/AUTHD.md).  Also served: the read calls of pwpolicy (policies, expiry, node names)
 * and ODNodeSetCredentials.
 *   message  { node: uuid, request: binary plist { funcname ... }, reqtype: uint64, session: uuid, client_id: uint64 }
 *   answers  plain messages on the connection (not xpc replies) { data: binary plist, error: uint64 (ODError), client_id, complete: bool }
 * A call that is not served is answered with kODErrorPluginOperationNotSupported (10000), never left waiting.
 * Plists are made and read with CoreFoundation, loaded at the first message: libinfo and membership do not depend on it.
 * Part of opendirectoryd.c (included there).
 */

typedef const void *cf;
typedef long cfi;

extern void xpc_connection_send_message(xpc_object_t c, xpc_object_t m);
extern void xpc_dictionary_set_uint64(xpc_object_t d, const char *k, unsigned long long v);
extern unsigned long long xpc_dictionary_get_uint64(xpc_object_t d, const char *k);
extern void *dlopen(const char *path, int mode);
extern void *dlsym(void *h, const char *name);
extern void arc4random_buf(void *p, size_t n);
extern long time(long *t);
extern int crypt_sha256(const char *pw, const char *salt, char *buf);
extern int crypt_sha512(const char *pw, const char *salt, char *buf);

enum { OD_OK = 0, OD_NODE_UNKNOWN = 2000, OD_INVALID = 5000, OD_METHOD = 5100, OD_NOACCOUNT = 5300, OD_EXPIRED = 5302, OD_UNSUPPORTED = 10000 };

static struct {
	cf (*DataCreate)(cf, const void *, cfi);
	const unsigned char *(*DataGetBytePtr)(cf);
	cfi (*DataGetLength)(cf);
	cf (*PListCreateWithData)(cf, cf, unsigned long, cfi *, cf *);
	cf (*PListCreateData)(cf, cf, cfi, unsigned long, cf *);
	cf (*DictionaryCreateMutable)(cf, cfi, const void *, const void *);
	void (*DictionarySetValue)(cf, cf, cf);
	cf (*DictionaryGetValue)(cf, cf);
	cf (*ArrayCreateMutable)(cf, cfi, const void *);
	void (*ArrayAppendValue)(cf, cf);
	cfi (*ArrayGetCount)(cf);
	cf (*ArrayGetValueAtIndex)(cf, cfi);
	cf (*StringCreateWithCString)(cf, const char *, unsigned int);
	unsigned char (*StringGetCString)(cf, char *, cfi, unsigned int);
	unsigned long (*GetTypeID)(cf);
	unsigned long (*StringGetTypeID)(void), (*ArrayGetTypeID)(void), (*DictionaryGetTypeID)(void);
	void (*Release)(cf);
	const void *keycb, *valcb, *arraycb;
	cf yes, no;
	cf (*NumberCreate)(cf, cfi, const void *);
} C;

static int
cf_load(void)
{
	static int done;
	void *h;
	cf *yes;
	int ok = 1;

	if (done) return (done > 0);
	done = -1;
	if ((h = dlopen("/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation", 1 /* RTLD_LAZY */)) == 0) return (0);
#define SYM(f, n) if ((*(void **)&C.f = dlsym(h, n)) == 0) ok = 0
	SYM(DataCreate, "CFDataCreate"); SYM(DataGetBytePtr, "CFDataGetBytePtr"); SYM(DataGetLength, "CFDataGetLength");
	SYM(PListCreateWithData, "CFPropertyListCreateWithData"); SYM(PListCreateData, "CFPropertyListCreateData");
	SYM(DictionaryCreateMutable, "CFDictionaryCreateMutable"); SYM(DictionarySetValue, "CFDictionarySetValue"); SYM(DictionaryGetValue, "CFDictionaryGetValue");
	SYM(ArrayCreateMutable, "CFArrayCreateMutable"); SYM(ArrayAppendValue, "CFArrayAppendValue"); SYM(ArrayGetCount, "CFArrayGetCount"); SYM(ArrayGetValueAtIndex, "CFArrayGetValueAtIndex");
	SYM(StringCreateWithCString, "CFStringCreateWithCString"); SYM(StringGetCString, "CFStringGetCString");
	SYM(GetTypeID, "CFGetTypeID"); SYM(StringGetTypeID, "CFStringGetTypeID"); SYM(ArrayGetTypeID, "CFArrayGetTypeID"); SYM(DictionaryGetTypeID, "CFDictionaryGetTypeID");
	SYM(Release, "CFRelease"); SYM(NumberCreate, "CFNumberCreate");
	SYM(keycb, "kCFTypeDictionaryKeyCallBacks"); SYM(valcb, "kCFTypeDictionaryValueCallBacks"); SYM(arraycb, "kCFTypeArrayCallBacks");
#undef SYM
	if ((yes = dlsym(h, "kCFBooleanTrue")) == 0) ok = 0; else C.yes = *yes;
	if ((yes = dlsym(h, "kCFBooleanFalse")) == 0) ok = 0; else C.no = *yes;
	if (ok) done = 1;
	return (ok);
}

/* ---- small CoreFoundation helpers ---- */

#define UTF8 0x08000100u

static cf str(const char *s) { cf r = C.StringCreateWithCString(0, s, UTF8); return (r ? r : C.StringCreateWithCString(0, "", UTF8)); }
static cf newdict(void) { return (C.DictionaryCreateMutable(0, 0, C.keycb, C.valcb)); }
static void set(cf d, const char *k, cf v) { cf ks = str(k); C.DictionarySetValue(d, ks, v); C.Release(ks); }
static void setstr(cf d, const char *k, const char *v) { cf s = str(v); set(d, k, s); C.Release(s); }
static cf get(cf d, const char *k) { cf ks = str(k), v = C.DictionaryGetValue(d, ks); C.Release(ks); return (v); }
static int
cstr(cf v, char *b, int n)
{
	b[0] = 0;
	return (v && C.GetTypeID(v) == C.StringGetTypeID() && C.StringGetCString(v, b, n, UTF8));
}
static int getstr(cf d, const char *k, char *b, int n) { return (cstr(get(d, k), b, n)); }
/* whether the array under k of d has the string s */
static int
has(cf d, const char *k, const char *s)
{
	cf a = get(d, k);
	char b[256];
	cfi i;

	if (a == 0 || C.GetTypeID(a) != C.ArrayGetTypeID()) return (0);
	for (i = 0; i < C.ArrayGetCount(a); i++)
		if (cstr(C.ArrayGetValueAtIndex(a, i), b, sizeof(b)) && streq(b, s)) return (1);
	return (0);
}

/* one answer of a call; takes the reference of body (0: no data) */
static void
answer(xpc_object_t peer, unsigned long long client, cf body, int error, int complete)
{
	xpc_object_t m = xpc_dictionary_create(0, 0, 0);
	cf data;

	if (body) {
		if ((data = C.PListCreateData(0, body, 200 /* kCFPropertyListBinaryFormat_v1_0 */, 0, 0)) != 0) {
			xpc_dictionary_set_data(m, "data", C.DataGetBytePtr(data), (size_t)C.DataGetLength(data));
			C.Release(data);
		}
		C.Release(body);
	}
	xpc_dictionary_set_uint64(m, "error", (unsigned long long)error);
	xpc_dictionary_set_uint64(m, "client_id", client);
	xpc_dictionary_set_bool(m, "complete", complete);
	xpc_connection_send_message(peer, m);
	xpc_release(m);
}
static cf body(const char *fn) { cf d = newdict(); setstr(d, "funcname", fn); return (d); }

/* ---- passwords ---- */

/* the SHA-2 of FreeBSD's crypt (crypt-compat/sha256.h, sha512.h): CommonCrypto's */
int (*pear_SHA256_Init)(), (*pear_SHA256_Update)(), (*pear_SHA256_Final)(), (*pear_SHA512_Init)(), (*pear_SHA512_Update)(), (*pear_SHA512_Final)();

static int
sha_load(void)
{
	void *h = dlopen("/usr/lib/system/libcommonCrypto.dylib", 1);
	int ok = h != 0;

#define SYM(f) if (ok && (*(void **)&pear_##f = dlsym(h, "CC_" #f)) == 0) ok = 0
	SYM(SHA256_Init); SYM(SHA256_Update); SYM(SHA256_Final); SYM(SHA512_Init); SYM(SHA512_Update); SYM(SHA512_Final);
#undef SYM
	return (ok);
}

/* the hash and the expiry time of master.passwd; 0 when the account is not there */
static int
user_hash(const char *name, char *hash, int n, long *expire)
{
	struct file f;
	char *fl[10];
	int nf, found = 0;

	hash[0] = 0; *expire = 0;
	if (!file_load(&f, master_path)) return (0);
	while ((nf = file_line(&f, fl)) > 0)
		if (nf >= 2 && streq(fl[0], name)) {
			copy(hash, fl[1], n);
			if (nf > 6) *expire = num(fl[6]);
			found = 1;
			break;
		}
	file_free(&f);
	return (found);
}

/* kODErrorSuccess, or why the password does not verify.  A locked account ("*...") is what root is on a Mac: method not supported. */
static int
verify_password(const char *name, const char *pw)
{
	struct user u;
	char hash[256], out[256];
	long expire;
	unsigned diff = 0;
	int i, r = -1;

	if (!user_find(0, name, 0, &u) || !user_hash(name, hash, sizeof(hash), &expire)) return (OD_NOACCOUNT);
	if (expire > 0 && expire <= time(0)) return (OD_EXPIRED);
	if (hash[0] == 0) return (pw[0] == 0 ? OD_OK : OD_INVALID);
	if (hash[0] == '*' || hash[0] == '!') return (OD_METHOD);
	if (slen(pw) > 1024) return (OD_INVALID);		/* crypt_sha* put copies of the password on the stack */
	out[0] = 0;
	if (!sha_load()) return (OD_METHOD);
	if (prefix(hash, "$6$")) r = crypt_sha512(pw, hash, out);
	else if (prefix(hash, "$5$")) r = crypt_sha256(pw, hash, out);
	else return (OD_METHOD);				/* a format we do not check: never accepted */
	if (r != 0 || slen(out) != slen(hash)) return (OD_INVALID);
	for (i = 0; hash[i]; i++) diff |= (unsigned char)(hash[i] ^ out[i]);
	return (diff ? OD_INVALID : OD_OK);
}

/* ---- the calls ---- */

/* whether the query asked for the attribute; without "returnattribs" it asked for every one */
static int
wanted(cf q, const char *name)
{
	cf a = get(q, "returnattribs");

	if (a == 0 || C.GetTypeID(a) != C.ArrayGetTypeID()) return (1);
	return (has(q, "returnattribs", name) || has(q, "returnattribs", "dsAttributesAll") || has(q, "returnattribs", "dsAttributesStandardAll"));
}
/* one attribute of the record, when the query asked for it */
static void
attr(cf res, cf q, const char *name, const char *value)
{
	cf a, s;

	if (!wanted(q, name)) return;
	a = C.ArrayCreateMutable(0, 0, C.arraycb);
	s = str(value);
	C.ArrayAppendValue(a, s);
	set(res, name, a);
	C.Release(s); C.Release(a);
}
static void
uuid_string(const unsigned char *pre, long id, char t[40])
{
	static const char hex[] = "0123456789ABCDEF";
	unsigned char uu[16];
	int i, j = 0;

	uuid_make(uu, pre, id);
	for (i = 0; i < 16; i++) {
		if (i == 4 || i == 6 || i == 8 || i == 10) t[j++] = '-';
		t[j++] = hex[uu[i] >> 4]; t[j++] = hex[uu[i] & 15];
	}
	t[j] = 0;
}
/* the id of a UUID string that has the prefix (upper case, as given above); 0 when it is another one */
static int
uuid_parse(const char *t, const unsigned char *pre, long *id)
{
	char want[40];
	long v = 0;
	int i;

	uuid_string(pre, 0, want);
	for (i = 0; i < 28; i++) if (t[i] != want[i]) return (0);
	for (i = 28; i < 36; i++) {
		int d = t[i] >= '0' && t[i] <= '9' ? t[i] - '0' : t[i] >= 'A' && t[i] <= 'F' ? t[i] - 'A' + 10 : -1;
		if (d < 0) return (0);
		v = v * 16 + d;
	}
	*id = (long)(int)v;
	return (t[36] == 0);
}
static void
user_record(cf res, cf q, struct user *u)
{
	char t[40], n[24];

	uuid_string(user_prefix, u->uid, t);
	attr(res, q, "dsAttrTypeStandard:RecordName", u->name);
	attr(res, q, "dsAttrTypeStandard:GeneratedUID", t);
	numstr(u->uid, n); attr(res, q, "dsAttrTypeStandard:UniqueID", n);
	numstr(u->gid, n); attr(res, q, "dsAttrTypeStandard:PrimaryGroupID", n);
	attr(res, q, "dsAttrTypeStandard:RealName", u->gecos);
	attr(res, q, "dsAttrTypeStandard:NFSHomeDirectory", u->dir);
	attr(res, q, "dsAttrTypeStandard:UserShell", u->shell);
	attr(res, q, "dsAttrTypeStandard:Password", u->haspw ? "********" : "*");
	attr(res, q, "dsAttrTypeStandard:RecordType", "dsRecTypeStandard:Users");
	attr(res, q, "dsAttrTypeStandard:AppleMetaNodeLocation", "/Local/Default");
	if (u->haspw) attr(res, q, "dsAttrTypeStandard:AuthenticationAuthority", ";ShadowHash;");
}
static void
group_record(cf res, cf q, struct group *g)
{
	char t[40], n[24], *p = g->mem, *e;

	uuid_string(group_prefix, g->gid, t);
	attr(res, q, "dsAttrTypeStandard:RecordName", g->name);
	attr(res, q, "dsAttrTypeStandard:GeneratedUID", t);
	numstr(g->gid, n); attr(res, q, "dsAttrTypeStandard:PrimaryGroupID", n);
	attr(res, q, "dsAttrTypeStandard:Password", "*");
	attr(res, q, "dsAttrTypeStandard:RecordType", "dsRecTypeStandard:Groups");
	attr(res, q, "dsAttrTypeStandard:AppleMetaNodeLocation", "/Local/Default");
	if (*p && wanted(q, "dsAttrTypeStandard:GroupMembership")) {
		cf a = C.ArrayCreateMutable(0, 0, C.arraycb);

		while (*p) {
			char c;

			for (e = p; *e && *e != ','; e++) ;
			c = *e; *e = 0;
			if (*p) { cf s = str(p); C.ArrayAppendValue(a, s); C.Release(s); }
			*e = c;
			p = c ? e + 1 : e;
		}
		set(res, "dsAttrTypeStandard:GroupMembership", a);
		C.Release(a);
	}
}

/* ODQueryCreateWithNode: the query is acknowledged, then one ODQueryResponse per record and one without a result, which ends it.
 * Users and groups by record name, numeric id or GeneratedUID, equal; anything else finds nothing. */
static void
query(xpc_object_t peer, unsigned long long client, cf q)
{
	unsigned char id[16];
	char attrib[128], v[256];
	cf values = get(q, "querylist"), d, qid;
	cfi i, n = 0;
	int byname, byid, byuuid, users, groups;

	arc4random_buf(id, sizeof(id));
	qid = C.DataCreate(0, id, sizeof(id));
	d = body("ODQueryCreateWithNode"); set(d, "query", qid);
	answer(peer, client, d, OD_OK, 0);

	getstr(q, "attribute", attrib, sizeof(attrib));
	users = has(q, "recordlist", "dsRecTypeStandard:Users");
	groups = has(q, "recordlist", "dsRecTypeStandard:Groups");
	byname = streq(attrib, "dsAttrTypeStandard:RecordName");
	byid = streq(attrib, users ? "dsAttrTypeStandard:UniqueID" : "dsAttrTypeStandard:PrimaryGroupID");
	byuuid = streq(attrib, "dsAttrTypeStandard:GeneratedUID");
	/* matchtype: the framework sends kODMatchEqualTo (0x2001) for ODNodeCopyRecord; no other one is served */
	if ((byname || byid || byuuid) && (users || groups) && values && C.GetTypeID(values) == C.ArrayGetTypeID())
		n = C.ArrayGetCount(values);
	for (i = 0; i < n && i < 64; i++) {
		struct user u;
		struct group g;
		long num_ = 0;
		cf res;

		if (!cstr(C.ArrayGetValueAtIndex(values, i), v, sizeof(v)) || v[0] == 0) continue;
		if (byid) num_ = num(v);
		if (byuuid && !uuid_parse(v, users ? user_prefix : group_prefix, &num_)) continue;
		if (users) {
			if (!user_find(!byname, v, num_, &u)) continue;
			res = newdict();
			user_record(res, q, &u);
		} else {
			if (!group_find(!byname, v, num_, &g)) continue;
			res = newdict();
			group_record(res, q, &g);
			group_done(&g);
		}
		d = body("ODQueryResponse"); set(d, "query", qid); set(d, "result", res);
		C.Release(res);
		answer(peer, client, d, OD_OK, 0);
	}
	d = body("ODQueryResponse"); set(d, "query", qid);
	C.Release(qid);
	answer(peer, client, d, OD_OK, 1);
}

static void
api(xpc_object_t peer, xpc_object_t m)
{
	unsigned long long client = xpc_dictionary_get_uint64(m, "client_id");
	size_t len = 0;
	const void *p = xpc_dictionary_get_data(m, "request", &len);
	cf data = 0, q = 0, d;
	char fn[64] = "", name[256] = "", type[64] = "", pw[1100];
	unsigned char id[16];
	int i, e;

	if (cf_load() && p && len && len < (1 << 20) && (data = C.DataCreate(0, p, (cfi)len)) != 0) {
		q = C.PListCreateWithData(0, data, 0, 0, 0);
		C.Release(data);
	}
	if (q && C.GetTypeID(q) == C.DictionaryGetTypeID()) getstr(q, "funcname", fn, sizeof(fn));
	if (verbose) { out("opendirectoryd: pid "); outn(xpc_connection_get_pid(peer)); out(" api "); out(fn[0] ? fn : "(no funcname)"); out("\n"); }
	if (fn[0] == 0) {
		answer(peer, client, 0, OD_UNSUPPORTED, 1);
	} else if (streq(fn, "ODNodeCreateWithNameAndOptions")) {
		getstr(q, "node name", name, sizeof(name));
		e = streq(name, "/Search") || streq(name, "/Local/Default") ? OD_OK : OD_NODE_UNKNOWN;
		for (i = 0; i < 16; i++) id[i] = 0;
		if (e == OD_OK) arc4random_buf(id, sizeof(id));
		d = body(fn); data = C.DataCreate(0, id, sizeof(id)); set(d, "node", data); C.Release(data);
		answer(peer, client, d, e, 1);
	} else if (streq(fn, "ODNodeCopyUnreachableSubnodeNames")) {
		answer(peer, client, body(fn), OD_OK, 1);
	} else if (streq(fn, "ODNodeRelease")) {
		answer(peer, client, 0, OD_OK, 1);
	} else if (streq(fn, "ODQueryCreateWithNode")) {
		query(peer, client, q);
	} else if (streq(fn, "ODSessionCopyNodeNames")) {
		cf a = C.ArrayCreateMutable(0, 0, C.arraycb), v1 = str("/Local/Default"), v2 = str("/Search");

		C.ArrayAppendValue(a, v1); C.ArrayAppendValue(a, v2);
		d = body(fn); set(d, "array", a);
		C.Release(v1); C.Release(v2); C.Release(a);
		answer(peer, client, d, OD_OK, 1);
	} else if (streq(fn, "ODNodeCopyPolicies") || streq(fn, "ODNodeCopyAccountPolicies") || streq(fn, "ODRecordCopyPolicies")) {
		/* there is no password policy: empty */
		cf p_ = newdict();

		d = body(fn); set(d, "policies", p_); C.Release(p_);
		answer(peer, client, d, OD_OK, 1);
	} else if (streq(fn, "ODRecordCopyAccountPolicies")) {
		answer(peer, client, body(fn), OD_OK, 1);	/* no "policies": the Mac's answer for a record without any */
	} else if (streq(fn, "ODRecordCopyEffectivePolicies")) {
		cf p_ = newdict();

		set(p_, "isDisabled", C.no); set(p_, "newPasswordRequired", C.no);
		d = body(fn); set(d, "policies", p_); C.Release(p_);
		answer(peer, client, d, OD_OK, 1);
	} else if (streq(fn, "ODRecordSecondsUntilPasswordExpires") || streq(fn, "ODRecordSecondsUntilAuthenticationsExpire")) {
		long long never = -1;
		cf x = C.NumberCreate(0, 4 /* kCFNumberSInt64Type */, &never);

		d = body(fn); set(d, "expires_in", x); C.Release(x);
		answer(peer, client, d, OD_OK, 1);
	} else if (streq(fn, "ODRecordWillPasswordExpire") || streq(fn, "ODRecordWillAuthenticationsExpire")) {
		d = body(fn); set(d, "boolean", C.no);
		answer(peer, client, d, OD_OK, 1);
	} else if (streq(fn, "ODRecordAuthenticationAllowed") || streq(fn, "ODRecordVerifyPassword") || streq(fn, "ODNodeSetCredentials")) {
		struct user u;
		long expire = 0;
		char hash[256];

		getstr(q, "recordname", name, sizeof(name));
		getstr(q, "recordtype", type, sizeof(type));
		d = body(fn);
		if (!streq(type, "dsRecTypeStandard:Users") || !user_find(0, name, 0, &u)) e = OD_NOACCOUNT;
		else if (fn[8] == 'A') {		/* ...AuthenticationAllowed: only an expired account is refused (there is no password policy) */
			e = user_hash(name, hash, sizeof(hash), &expire) && expire > 0 && expire <= time(0) ? OD_EXPIRED : OD_OK;
			if (e == OD_OK) set(d, "boolean", C.yes);
		} else if (!cstr(get(q, "password"), pw, sizeof(pw))) e = OD_INVALID;
		else { e = verify_password(name, pw); if (e == OD_OK && fn[2] == 'N') set(d, "boolean", C.yes); }
		for (i = 0; i < (int)sizeof(pw); i++) ((volatile char *)pw)[i] = 0;
		answer(peer, client, d, e, 1);
	} else {
		answer(peer, client, body(fn), OD_UNSUPPORTED, 1);
	}
	if (q) C.Release(q);
}
