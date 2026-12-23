/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * mediaremoted for pearOS: the Now Playing server com.apple.mediaremoted.xpc of macOS 26.7.2
 * (/System/Library/PrivateFrameworks/MediaRemote.framework/Support/mediaremoted).  Its client is MediaRemote.framework
 * (MRMediaRemoteGetNowPlayingInfo, MRMediaRemoteSendCommand, MPNowPlayingInfoCenter, Control Center's Now Playing tile).
 *
 * The wire was observed on the Mac VM (docs/development/MEDIAREMOTE-OBSERVED.md): every message is an XPC dictionary
 * with MRXPC_MESSAGE_ID_KEY = (category << 56) | index; payload objects are protobuf NSData, dictionaries are binary plists.
 * What is implemented is what was seen (see the table in message()); an id it does not know cancels the connection (what Apple's
 * daemon does), a request it cannot serve (no player, unknown path) answers {MRXPC_ERROR_CODE_KEY 3}.  The entitlement checks of Apple's daemon (com.apple.mediaremote.*)
 * cannot be done (pearOS has no code-signing entitlements): every caller is treated as entitled.
 *
 *   mediaremoted [-v] [name=NAME]      (name=NAME serves another name, for tests next to Apple's daemon)
 * Our own code (BSD-2-Clause).
 */
typedef void *xpc_object_t;
typedef void *dq;
typedef unsigned long size_t;
typedef unsigned long long u64;

extern void xpc_connection_set_event_handler(xpc_object_t c, void (^h)(xpc_object_t));
extern xpc_object_t xpc_connection_create_mach_service(const char *name, dq q, unsigned long flags);
extern void xpc_connection_set_target_queue(xpc_object_t c, dq q);
extern void xpc_connection_resume(xpc_object_t c);
extern void xpc_connection_cancel(xpc_object_t c);
extern void xpc_connection_send_message(xpc_object_t c, xpc_object_t m);
extern void xpc_connection_send_message_with_reply(xpc_object_t c, xpc_object_t m, dq q, void (^h)(xpc_object_t));
extern int xpc_connection_get_pid(xpc_object_t c);
extern unsigned xpc_connection_get_euid(xpc_object_t c);
extern xpc_object_t xpc_dictionary_create_reply(xpc_object_t m);
extern xpc_object_t xpc_dictionary_create(const char *const *k, const xpc_object_t *v, size_t n);
extern const void *xpc_dictionary_get_data(xpc_object_t d, const char *k, size_t *len);
extern void xpc_dictionary_set_data(xpc_object_t d, const char *k, const void *b, size_t n);
extern u64 xpc_dictionary_get_uint64(xpc_object_t d, const char *k);
extern void xpc_dictionary_set_uint64(xpc_object_t d, const char *k, u64 v);
extern double xpc_dictionary_get_double(xpc_object_t d, const char *k);
extern void xpc_dictionary_set_string(xpc_object_t d, const char *k, const char *v);
extern void xpc_dictionary_set_bool(xpc_object_t d, const char *k, _Bool v);
extern _Bool xpc_dictionary_get_bool(xpc_object_t d, const char *k);
extern xpc_object_t xpc_dictionary_get_value(xpc_object_t d, const char *k);
extern xpc_object_t xpc_retain(xpc_object_t o);
extern void xpc_release(xpc_object_t o);
extern void *xpc_get_type(xpc_object_t o);
extern char _xpc_type_dictionary;
extern char _xpc_type_connection;
extern char _xpc_type_error;
extern dq dispatch_queue_create(const char *label, void *attr);
extern void dispatch_main(void);
extern int dprintf(int fd, const char *fmt, ...);
extern int gettimeofday(void *tv, void *tz);
extern void *memcpy(void *d, const void *s, size_t n);
extern size_t strlen(const char *s);
extern int strcmp(const char *a, const char *b);

#define XPC_CONNECTION_MACH_SERVICE_LISTENER 1
#define K_ID "MRXPC_MESSAGE_ID_KEY"
#define K_PATH "MRXPC_NOWPLAYING_PLAYER_PATH_DATA_KEY"
#define K_ERR "MRXPC_ERROR_CODE_KEY"

static int verbose;
static dq q;

/* ---- protobuf (just enough: varint and length-delimited fields) ---- */

static size_t
pb_varint(unsigned char *o, u64 v)
{
	size_t n = 0;

	while (v >= 0x80) { o[n++] = (unsigned char)(v | 0x80); v >>= 7; }
	o[n++] = (unsigned char)v;
	return n;
}

static size_t
pb_get_varint(const unsigned char *b, size_t len, u64 *v)
{
	size_t n = 0;
	int s = 0;

	*v = 0;
	while (n < len) {
		unsigned char c = b[n++];

		*v |= (u64)(c & 0x7f) << s;
		s += 7;
		if (!(c & 0x80)) return n;
		if (s > 63) break;
	}
	return 0;
}

/* The bytes of field `f` (length-delimited) of message b; 0 when absent. */
static const unsigned char *
pb_field(const unsigned char *b, size_t len, unsigned f, size_t *flen)
{
	size_t i = 0;

	while (i < len) {
		u64 k, l;
		size_t n = pb_get_varint(b + i, len - i, &k);

		if (!n) return 0;
		i += n;
		switch (k & 7) {
		case 0: n = pb_get_varint(b + i, len - i, &l); if (!n) return 0; i += n; break;
		case 1: i += 8; break;
		case 5: i += 4; break;
		case 2:
			n = pb_get_varint(b + i, len - i, &l);
			if (!n || l > len - i - n) return 0;
			i += n;
			if ((k >> 3) == f) { *flen = (size_t)l; return b + i; }
			i += (size_t)l;
			break;
		default: return 0;
		}
	}
	return 0;
}

static size_t
pb_put_ld(unsigned char *o, unsigned f, const void *p, size_t n)
{
	size_t k = 0;

	k += pb_varint(o + k, (u64)f << 3 | 2);
	k += pb_varint(o + k, n);
	if (n) memcpy(o + k, p, n);
	return k + n;
}

static size_t
pb_put_var(unsigned char *o, unsigned f, u64 v)
{
	size_t k = pb_varint(o, (u64)f << 3);

	return k + pb_varint(o + k, v);
}

/* ---- the origin: this Mac ({2 "Mac", 3 'LOCL', 5 1}, observed) ---- */

#define ORIGIN_LOCL 0x4C4F434CULL

static size_t
origin_message(unsigned char *o)
{
	size_t k = 0;

	k += pb_put_ld(o + k, 2, "Mac", 3);
	k += pb_put_var(o + k, 3, ORIGIN_LOCL);
	k += pb_put_var(o + k, 5, 1);
	return k;
}

/* ---- players ---- */

struct player {
	int used;
	xpc_object_t conn;
	int pid;
	unsigned uid;
	char client[96];		/* the client's bundle identifier as the registrant sent it (or the fallback) */
	unsigned char player[160];	/* the player message (field 3 of the path) */
	size_t playerlen;
	unsigned char *queue; size_t queuelen;
	unsigned char *cmds[40]; size_t cmdslen[40]; int ncmds;
	int canbenp;
	int state;			/* MRXPC_PLAYBACK_STATE_KEY: 0 unknown/stopped, 1 playing, 2 paused (observed 1 and 2) */
	int ever_playing;
};
#define MAXP 32
static struct player players[MAXP];
static struct player *active;
#define MAXC 64
static xpc_object_t conns[MAXC];

static void
put_str(char *d, size_t dn, const unsigned char *s, size_t n)
{
	if (n >= dn) n = dn - 1;
	memcpy(d, s, n);
	d[n] = 0;
}

/* The path of a player: origin, the client the daemon made of the connection, the player. */
static size_t
player_path(const struct player *p, unsigned char *o, int with_client)
{
	unsigned char t[256], cl[160];
	size_t k = 0, n, c = 0;

	if (!p) with_client = 0;
	n = origin_message(t);
	k += pb_put_ld(o + k, 1, t, n);
	if (with_client) {
		c += pb_put_var(cl + c, 1, (u64)p->pid);
		c += pb_put_ld(cl + c, 2, p->client, strlen(p->client));
		c += pb_put_var(cl + c, 4, p->uid);
		k += pb_put_ld(o + k, 2, cl, c);
		k += pb_put_ld(o + k, 3, p->player, p->playerlen);
	}
	return k;
}

static struct player *
find_player(xpc_object_t conn, const unsigned char *pl, size_t pn)
{
	int i;

	for (i = 0; i < MAXP; i++)
		if (players[i].used && players[i].conn == conn && players[i].playerlen == pn && !__builtin_memcmp(players[i].player, pl, pn))
			return &players[i];
	return 0;
}

/* ---- binary plist writer: a dictionary of string keys to string / data / integer / real / boolean ---- */

struct pv { const char *key; int type; const void *p; size_t n; long long i; double d; };	/* type: 's' string, 'd' data, 'i' int, 'r' real, 'b' bool */

static size_t
bp_len(unsigned char *o, int marker, size_t n)
{
	if (n < 15) { o[0] = (unsigned char)(marker | n); return 1; }
	o[0] = (unsigned char)(marker | 0xf);
	if (n < 256) { o[1] = 0x10; o[2] = (unsigned char)n; return 3; }
	o[1] = 0x11; o[2] = (unsigned char)(n >> 8); o[3] = (unsigned char)n;
	return 4;
}

/* Layout as Apple's writer: the dictionary, then the keys, then the values; one-byte references (fewer than 256 objects), 1 or 2 byte offsets. */
static size_t
bplist_dict(unsigned char *o, const struct pv *v, int n)
{
	size_t off[64], k = 0, t;
	int i, nobj = 1 + 2 * n, osz;

	memcpy(o, "bplist00", 8);
	k = 8;
	off[0] = k;
	k += bp_len(o + k, 0xd0, (size_t)n);
	for (i = 0; i < n; i++) o[k++] = (unsigned char)(1 + i);
	for (i = 0; i < n; i++) o[k++] = (unsigned char)(1 + n + i);
	for (i = 0; i < n; i++) {
		size_t kl = strlen(v[i].key);

		off[1 + i] = k;
		k += bp_len(o + k, 0x50, kl);
		memcpy(o + k, v[i].key, kl);
		k += kl;
	}
	for (i = 0; i < n; i++) {
		off[1 + n + i] = k;
		switch (v[i].type) {
		case 's': k += bp_len(o + k, 0x50, v[i].n); memcpy(o + k, v[i].p, v[i].n); k += v[i].n; break;
		case 'd': k += bp_len(o + k, 0x40, v[i].n); memcpy(o + k, v[i].p, v[i].n); k += v[i].n; break;
		case 'b': o[k++] = v[i].i ? 0x09 : 0x08; break;
		case 'i':
			if (v[i].i >= 0 && v[i].i < 256) { o[k++] = 0x10; o[k++] = (unsigned char)v[i].i; }
			else { o[k++] = 0x13; o[k++] = (unsigned char)(v[i].i >> 24); o[k++] = (unsigned char)(v[i].i >> 16); o[k++] = (unsigned char)(v[i].i >> 8); o[k++] = (unsigned char)v[i].i; }
			break;
		case 'r': {
			union { double d; u64 u; } x;
			int b;

			x.d = v[i].d;
			o[k++] = 0x23;
			for (b = 7; b >= 0; b--) o[k++] = (unsigned char)(x.u >> (b * 8));
			break;
		}
		}
	}
	t = k;
	osz = t < 256 ? 1 : 2;
	for (i = 0; i < nobj; i++) {
		if (osz == 2) o[k++] = (unsigned char)(off[i] >> 8);
		o[k++] = (unsigned char)off[i];
	}
	for (i = 0; i < 6; i++) o[k++] = 0;		/* 5 unused bytes and the sort version */
	o[k++] = (unsigned char)osz;
	o[k++] = 1;				/* object reference size */
	for (i = 7; i >= 0; i--) o[k++] = (unsigned char)((u64)nobj >> (i * 8));
	for (i = 0; i < 8; i++) o[k++] = 0;	/* the top object is the dictionary, number 0 */
	for (i = 7; i >= 0; i--) o[k++] = (unsigned char)((u64)t >> (i * 8));
	return k;
}

/* ---- notifications: events pushed to every connection (message id 0x0700000000000001) ---- */

static void
broadcast(xpc_object_t m)
{
	int i;

	for (i = 0; i < MAXC; i++)
		if (conns[i]) xpc_connection_send_message(conns[i], m);
}

static void
notify(const char *name, const struct player *p, int extra_kind, long long extra_i, double extra_d)
{
	unsigned char full[512], orig[256], plist[2048];
	size_t fn, on, pn;
	struct pv v[8];
	int n = 0;
	xpc_object_t m = xpc_dictionary_create(0, 0, 0);

	on = player_path(active, orig, active && active->ever_playing);
	if (p) fn = player_path(p, full, 1); else fn = on;
	if (extra_kind == 'a' || extra_kind == 'p') on = fn;	/* these two carry the full path in the active keys */
	if (extra_kind == 'p') fn = player_path(p, full, 0);	/* and, for the second, the origin alone as the player's path */
	v[n++] = (struct pv){ "kMRActiveNowPlayingPlayerPathDataUserInfoKey", 'd', orig, on, 0, 0 };
	v[n++] = (struct pv){ "kMROriginActiveNowPlayingPlayerPathDataUserInfoKey", 'd', orig, on, 0, 0 };
	v[n++] = (struct pv){ "_MROriginatingNotification", 's', name, strlen(name), 0, 0 };
	v[n++] = (struct pv){ "kMRNowPlayingPlayerPathDataUserInfoKey", 'd', full, fn, 0, 0 };
	switch (extra_kind) {
	case 'S': case 'a': v[n++] = (struct pv){ "kMRMediaRemotePlaybackStateUserInfoKey", 'i', 0, 0, extra_i, 0 }; break;
	case 'Q': v[n++] = (struct pv){ "_MRPlayerPlaybackQueueNowPlayingItemDidChangeUserInfoKey", 'b', 0, 0, 1, 0 }; break;
	case 'P':
		v[n++] = (struct pv){ "_MRMediaRemoteOriginLastPlayingTimestampUserInfoKey", 'r', 0, 0, 0, extra_d };
		v[n++] = (struct pv){ "kMRMediaRemoteNowPlayingApplicationIsPlayingUserInfoKey", 'i', 0, 0, extra_i, 0 };
		break;
	}
	pn = bplist_dict(plist, v, n);
	xpc_dictionary_set_uint64(m, K_ID, 0x0700000000000001ULL);
	xpc_dictionary_set_string(m, "MRXPC_NOTIFICATION_NAME_KEY", name);
	xpc_dictionary_set_data(m, "MRXPC_NOTIFICATION_USERINFO_DATA_KEY", plist, pn);
	broadcast(m);
	xpc_release(m);
}

/* Seconds since 2001-01-01 (Core Foundation's absolute time), the timestamp of the playing notification. */
static double
cf_now(void)
{
	struct { long long s; long long us; } tv;

	gettimeofday(&tv, 0);
	return (double)(tv.s - 978307200LL) + (double)tv.us / 1e6;
}

/* ---- the messages ---- */

static void
reply_err(xpc_object_t m, xpc_object_t c, u64 code)
{
	xpc_object_t r = xpc_dictionary_create_reply(m);

	if (!r) return;
	xpc_dictionary_set_uint64(r, K_ERR, code);
	xpc_connection_send_message(c, r);
	xpc_release(r);
}

/* Asks the active player's own connection (an event with id `id`) and relays its answer to the caller of m. */
static void
forward(xpc_object_t c, xpc_object_t m, u64 id, const char *datakey)
{
	struct player *p = active;
	xpc_object_t e, caller;
	unsigned char path[512];
	size_t pn, dn;
	const void *d;

	if (!p) { reply_err(m, c, 3); return; }
	e = xpc_dictionary_create(0, 0, 0);
	xpc_dictionary_set_uint64(e, K_ID, id);
	pn = player_path(p, path, 1);
	xpc_dictionary_set_data(e, K_PATH, path, pn);
	if (datakey && (d = xpc_dictionary_get_data(m, datakey, &dn)) != 0) xpc_dictionary_set_data(e, datakey, d, dn);
	if (id == 0x0800000000000001ULL) {
		xpc_dictionary_set_uint64(e, "MRXPC_COMMAND_KEY", xpc_dictionary_get_uint64(m, "MRXPC_COMMAND_KEY"));
		if ((d = xpc_dictionary_get_data(m, "MRXPC_COMMAND_OPTIONS_KEY", &dn)) != 0) xpc_dictionary_set_data(e, "MRXPC_COMMAND_OPTIONS_KEY", d, dn);
	}
	caller = xpc_retain(m);
	xpc_retain(c);
	xpc_connection_send_message_with_reply(p->conn, e, q, ^(xpc_object_t r) {
		xpc_object_t out = xpc_dictionary_create_reply(caller);
		size_t n;
		const void *b;

		if (out) {
			if (xpc_get_type(r) == &_xpc_type_dictionary) {
				if ((b = xpc_dictionary_get_data(r, "MRXPC_NOWPLAYING_PLAYBACK_QUEUE_KEY", &n)) != 0) xpc_dictionary_set_data(out, "MRXPC_NOWPLAYING_PLAYBACK_QUEUE_KEY", b, n);
				if ((b = xpc_dictionary_get_data(r, "MRXPC_COMMAND_RESULT_DATA_KEY", &n)) != 0) xpc_dictionary_set_data(out, "MRXPC_COMMAND_RESULT_DATA_KEY", b, n);
			} else xpc_dictionary_set_uint64(out, K_ERR, 3);
			xpc_connection_send_message(c, out);
			xpc_release(out);
		}
		xpc_release(caller);
		xpc_release(c);
	});
	xpc_release(e);
}

static void
message(xpc_object_t c, xpc_object_t m)
{
	u64 id = xpc_dictionary_get_uint64(m, K_ID);
	size_t pn = 0;
	const unsigned char *path = xpc_dictionary_get_data(m, K_PATH, &pn), *pl = 0;
	size_t pll = 0;
	struct player *p = 0;
	xpc_object_t r;
	int i;

	if (path && pn) {
		pl = pb_field(path, pn, 3, &pll);
		if (pl) p = find_player(c, pl, pll);
	}
	if (verbose) dprintf(2, "mediaremoted: pid %d id %llx path %zu\n", xpc_connection_get_pid(c), id, pn);

	switch (id) {
	case 0x0200000000000018ULL: {		/* the active player's path (the origin alone while nobody plays) */
		unsigned char o[512];
		size_t k = active && active->canbenp ? player_path(active, o, 1) : player_path(active, o, 0);

		if ((r = xpc_dictionary_create_reply(m)) == 0) return;
		xpc_dictionary_set_data(r, K_PATH, o, k);
		xpc_connection_send_message(c, r);
		xpc_release(r);
		return;
	}
	case 0x0200000000000024ULL: {		/* a player registers: {path}; answered {ERROR_CODE 0} */
		const unsigned char *cl;
		size_t cll = 0, j, ns = 0;

		if (!pl) { reply_err(m, c, 3); return; }
		for (i = 0; i < MAXP && players[i].used; i++) ;
		if (i == MAXP) { reply_err(m, c, 3); return; }
		p = &players[i];
		__builtin_memset(p, 0, sizeof *p);
		p->used = 1;
		p->conn = c;
		p->pid = xpc_connection_get_pid(c);
		p->uid = xpc_connection_get_euid(c);
		p->playerlen = pll < sizeof p->player ? pll : sizeof p->player;
		memcpy(p->player, pl, p->playerlen);
		cl = pb_field(path, pn, 2, &cll);
		if (cl && pb_field(cl, cll, 2, &ns) != 0) {
			const unsigned char *s = pb_field(cl, cll, 2, &ns);

			/* A real bundle identifier is kept; a bare process name is replaced the way Apple's daemon does ("FallbackIdentifier-<pid>"). */
			for (j = 0; j < ns && s[j] != '.'; j++) ;
			if (j < ns) put_str(p->client, sizeof p->client, s, ns);
		}
		if (!p->client[0]) {
			char *d = p->client;
			const char *f = "FallbackIdentifier-";
			char dig[12];
			int nd = 0, v = p->pid;

			while (*f) *d++ = *f++;
			do { dig[nd++] = (char)('0' + v % 10); v /= 10; } while (v);
			while (nd) *d++ = dig[--nd];
			*d = 0;
		}
		if (!active) active = p;
		if ((r = xpc_dictionary_create_reply(m)) != 0) { xpc_dictionary_set_uint64(r, K_ERR, 0); xpc_connection_send_message(c, r); xpc_release(r); }
		notify("_MRMediaRemoteNowPlayingApplicationDidRegister", p, 0, 0, 0);
		notify("_MRMediaRemoteNowPlayingPlayerDidRegister", p, 0, 0, 0);
		notify("_MRMediaRemoteActivePlayerDidChange", p, 'S', 0, 0);
		return;
	}
	case 0x0200000000000032ULL: {		/* supported commands: {path, COMMAND_INFO_ARRAY_DATA}: an array of binary plists */
		if (!p) { reply_err(m, c, 3); return; }
		/* the array is an XPC array of data in Apple's client; it is only echoed back through the notification, nothing reads it here */
		reply_err(m, c, 0);
		notify("_MRMediaRemotePlayerSupportedCommandsDidChangeNotification", p, 0, 0, 0);
		return;
	}
	case 0x0200000000000039ULL:		/* can be now playing: {path, TIMESTAMP, NOWPLAYING_APP_ENABLED}; a one-way message, no reply (observed) */
		if (!p) return;
		p->canbenp = xpc_dictionary_get_bool(m, "MRXPC_NOWPLAYING_APP_ENABLED_KEY");
		notify("kMRMediaRemoteNowPlayingPlayerDidRegisterCanBeNowPlaying", p, 0, 0, 0);
		notify("kMRMediaRemoteNowPlayingApplicationDidRegisterCanBeNowPlaying", p, 0, 0, 0);
		return;
	case 0x0200000000000008ULL: {		/* the playback queue: {path, QUEUE (protobuf)} */
		const void *qd;
		size_t qn;

		if (!p) { reply_err(m, c, 3); return; }
		qd = xpc_dictionary_get_data(m, "MRXPC_NOWPLAYING_PLAYBACK_QUEUE_KEY", &qn);
		(void)qd; (void)qn;
		reply_err(m, c, 0);
		active = p;
		notify("_kMRNowPlayingPlaybackQueueChangedNotification", p, 'Q', 0, 0);
		return;
	}
	case 0x0200000000000013ULL:		/* the playback state: {path, TIMESTAMP, PLAYBACK_STATE} */
		if (!p) { reply_err(m, c, 3); return; }
		p->state = (int)xpc_dictionary_get_uint64(m, "MRXPC_PLAYBACK_STATE_KEY");
		reply_err(m, c, 0);
		notify("_MRMediaRemotePlayerPlaybackStateDidChangeNotification", p, 'S', p->state, 0);
		if (p->state == 1) { p->ever_playing = 1; active = p; }
		notify("_MRMediaRemotePlayerIsPlayingDidChangeNotification", p, 'P', p->state == 1, cf_now());
		notify("_MRMediaRemoteOriginNowPlayingApplicationDidChangeNotification", p, 'a', p->state, 0);
		notify("kMRMediaRemoteActivePlayerPathsDidChange", p, 'p', 0, 0);
		return;
	case 0x0200000000000012ULL:		/* get the playback state of the active player: {ERROR_CODE 0, PLAYBACK_STATE} */
		if ((r = xpc_dictionary_create_reply(m)) == 0) return;
		xpc_dictionary_set_uint64(r, K_ERR, 0);
		xpc_dictionary_set_uint64(r, "MRXPC_PLAYBACK_STATE_KEY", active ? (u64)active->state : 0);
		xpc_connection_send_message(c, r);
		xpc_release(r);
		return;
	case 0x0200000000000007ULL:		/* the playback queue of the active player: asked from its own client */
		forward(c, m, 0x0700000000000002ULL, "MRXPC_NOWPLAYING_PLAYBACK_QUEUE_REQUEST_KEY");
		return;
	case 0x0400000000000001ULL:		/* send a command: {path, COMMAND, COMMAND_OPTIONS}: the active player's client does it */
		forward(c, m, 0x0800000000000001ULL, 0);
		return;
	default:
		/* an id Apple's daemon does not know: it drops the connection (the caller sees "Connection interrupted"; observed with id 0x0200000000000999) */
		(void)i;
		if (verbose) dprintf(2, "mediaremoted: id %llx unknown, connection cancelled\n", id);
		xpc_connection_cancel(c);
	}
}

static void
drop(xpc_object_t c)
{
	int i;

	for (i = 0; i < MAXP; i++)
		if (players[i].used && players[i].conn == c) {
			if (active == &players[i]) active = 0;
			players[i].used = 0;
		}
	for (i = 0; i < MAXP && !active; i++)
		if (players[i].used) active = &players[i];
	for (i = 0; i < MAXC; i++)
		if (conns[i] == c) { conns[i] = 0; xpc_release(c); }
}

int
main(int argc, char **argv)
{
	const char *name = "com.apple.mediaremoted.xpc";
	xpc_object_t l;
	int i;

	q = dispatch_queue_create("com.apple.mediaremoted", 0);
	for (i = 1; i < argc; i++) {
		const char *a = argv[i];

		if (a[0] == '-' && a[1] == 'v') verbose = 1;
		else if (a[0] == 'n' && a[1] == 'a' && a[2] == 'm' && a[3] == 'e' && a[4] == '=') name = a + 5;
	}
	l = xpc_connection_create_mach_service(name, q, XPC_CONNECTION_MACH_SERVICE_LISTENER);
	xpc_connection_set_event_handler(l, ^(xpc_object_t c) {
		int j;

		if (xpc_get_type(c) != &_xpc_type_connection) return;
		xpc_connection_set_target_queue(c, q);
		for (j = 0; j < MAXC && conns[j]; j++) ;
		if (j < MAXC) conns[j] = xpc_retain(c);
		xpc_connection_set_event_handler(c, ^(xpc_object_t m) {
			if (xpc_get_type(m) == &_xpc_type_dictionary) message(c, m);
			else if (xpc_get_type(m) == &_xpc_type_error) drop(c);
		});
		xpc_connection_resume(c);
	});
	xpc_connection_resume(l);
	if (verbose) dprintf(2, "mediaremoted: serving %s\n", name);
	dispatch_main();
	return 0;
}
