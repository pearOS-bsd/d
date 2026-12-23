/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * emptyshelld TABLE [-v]: the generic EMPTY SHELL of a service that talks to a cloud we do not have (iCloud, the Apple Account, push, Find My, Siri, telemetry ...).
 * One process serves every Mach service name of the table, so each name exists (a look-up succeeds, the check-in works, the connection stays valid) and the client gets the
 * answer of a signed-out or offline Mac instead of an error of "no such service".  It never invents data: a reply has only the keys that the table gives, and the default
 * reply is the empty dictionary.  Services whose wire needs more than a dictionary (NSXPC invocations, MIG) get their own program later; the table says which ones.
 *
 * TABLE: one line per name, fields separated by tabs or spaces; # starts a comment:
 *     NAME  MODE  [KEY=TYPE:VALUE ...]
 *   MODE   reply  every message that wants a reply gets one: an empty dictionary plus the keys that follow
 *          none   the connection is accepted and never answered (one-way and asynchronous services)
 *   TYPE   s (string)  i (int64)  b (bool 0/1)         e.g.  state=s:signed-out  count=i:0  signedIn=b:0
 * With -v every message is printed (libxpc's description) with the service name, to find out what a client really sends.
 * No SDK: libSystem only, libxpc through dlsym and hand-made blocks (as xpcstub.c).  Own code.
 */
extern long write(int, const void *, unsigned long);
extern void *dlsym(void *, const char *);
extern int strcmp(const char *, const char *);
extern unsigned sleep(unsigned);
#define ANY ((void *)-2)
#define MAXSVC 1024
#define MAXKV 8

struct blk { void *isa; int flags, reserved; void (*invoke)(void *, void *); void *desc; int idx; };
static struct { unsigned long reserved, size; } desc = { 0, sizeof(struct blk) };
struct kv { const char *key; char type; const char *sval; long long ival; };
struct svc { const char *name; int mode; int nkv; struct kv kv[MAXKV]; struct blk peer; struct blk lst; void *conn; };
static struct svc svcs[MAXSVC];
static int nsvc, verbose;
static char *(*descr)(void *);
static void (*free_)(void *);
static void (*seth)(void *, void *), (*resume)(void *), (*sendm)(void *, void *);
static void *(*mkreply)(void *), *(*remote)(void *);
static void (*sets)(void *, const char *, const char *), (*seti)(void *, const char *, long long), (*setb)(void *, const char *, int);
static char filebuf[1 << 20];

static unsigned long slen(const char *s) { unsigned long n = 0; while (s[n]) n++; return n; }
static void say(const char *a, const char *b, const char *c) { write(1, a, slen(a)); if (b) write(1, b, slen(b)); if (c) write(1, c, slen(c)); write(1, "\n", 1); }

static void
on_peer(void *b, void *obj)
{
	struct svc *s = &svcs[((struct blk *)b)->idx];
	void *r;
	int i;

	if (verbose && descr) {
		char *d = descr(obj);

		say(s->name, ": ", d);
		free_(d);
	}
	if (s->mode == 0)				/* none: never answers */
		return;
	r = mkreply(obj);				/* NULL for a message that wants no reply, and for the error objects */
	if (r == 0)
		return;
	for (i = 0; i < s->nkv; i++) {
		struct kv *k = &s->kv[i];

		if (k->type == 's') sets(r, k->key, k->sval);
		else if (k->type == 'i') seti(r, k->key, k->ival);
		else setb(r, k->key, (int)k->ival);
	}
	sendm(remote(obj), r);			/* the reply goes to the connection the message came from */
}

static void
on_listener(void *b, void *conn)
{
	struct svc *s = &svcs[((struct blk *)b)->idx];

	seth(conn, &s->peer);
	resume(conn);
}

/* parse the table in place (the buffer is ours): returns the number of services */
static int
parse(char *p, char *end)
{
	while (p < end && nsvc < MAXSVC) {
		char *eol = p, *w;
		struct svc *s = &svcs[nsvc];
		int field = 0;

		while (eol < end && *eol != '\n') eol++;
		*eol = 0;
		for (w = p; *w; ) {
			char *f;

			while (*w == ' ' || *w == '\t' || *w == '\r') w++;
			if (*w == 0 || *w == '#') break;
			f = w;
			while (*w && *w != ' ' && *w != '\t' && *w != '\r') w++;
			if (*w) *w++ = 0;
			if (field == 0) s->name = f;
			else if (field == 1) s->mode = strcmp(f, "none") != 0;
			else if (s->nkv < MAXKV) {			/* KEY=TYPE:VALUE */
				struct kv *k = &s->kv[s->nkv];
				char *e = f, *v;
				long long n = 0; int neg = 0;

				while (*e && *e != '=') e++;
				if (*e != '=' || (e[1] != 's' && e[1] != 'i' && e[1] != 'b') || e[2] != ':') { field++; continue; }	/* a malformed pair is skipped */
				*e = 0; k->key = f; k->type = e[1]; v = e + 3; k->sval = v;
				if (*v == '-') { neg = 1; v++; }
				while (*v >= '0' && *v <= '9') n = n * 10 + (*v++ - '0');
				k->ival = neg ? -n : n; s->nkv++;
			}
			field++;
		}
		if (field >= 1 && s->name) nsvc++;
		p = eol + 1;
	}
	return nsvc;
}

int
main(int argc, char **argv)
{
	void *(*create)(const char *, void *, unsigned long) = dlsym(ANY, "xpc_connection_create_mach_service");
	void *isa = dlsym(ANY, "_NSConcreteGlobalBlock");
	int (*open_)(const char *, int, ...) = dlsym(ANY, "open");
	long (*read_)(int, void *, unsigned long) = dlsym(ANY, "read");
	int (*close_)(int) = dlsym(ANY, "close");
	long n;
	int fd, i;

	descr = dlsym(ANY, "xpc_copy_description");
	free_ = dlsym(ANY, "free");
	seth = dlsym(ANY, "xpc_connection_set_event_handler");
	resume = dlsym(ANY, "xpc_connection_resume");
	mkreply = dlsym(ANY, "xpc_dictionary_create_reply");
	remote = dlsym(ANY, "xpc_dictionary_get_remote_connection");
	sendm = dlsym(ANY, "xpc_connection_send_message");
	sets = dlsym(ANY, "xpc_dictionary_set_string");
	seti = dlsym(ANY, "xpc_dictionary_set_int64");
	setb = dlsym(ANY, "xpc_dictionary_set_bool");
	if (argc < 2 || !create || !isa || !seth || !resume || !sendm || !mkreply || !remote || !sets || !seti || !setb || !open_ || !read_) {
		write(2, "usage: emptyshelld TABLE [-v]\n", 30);
		return (99);
	}
	for (i = 2; i < argc; i++)
		if (strcmp(argv[i], "-v") == 0)
			verbose = 1;
	fd = open_(argv[1], 0);
	if (fd < 0) { write(2, "emptyshelld: cannot open the table\n", 35); return (98); }
	n = read_(fd, filebuf, sizeof(filebuf) - 1);
	close_(fd);
	if (n <= 0) { write(2, "emptyshelld: empty table\n", 25); return (97); }
	filebuf[n] = '\n';
	parse(filebuf, filebuf + n + 1);
	for (i = 0; i < nsvc; i++) {
		struct svc *s = &svcs[i];

		s->peer.isa = isa; s->peer.flags = 1 << 28; s->peer.invoke = on_peer; s->peer.desc = &desc; s->peer.idx = i;
		s->lst.isa = isa; s->lst.flags = 1 << 28; s->lst.invoke = on_listener; s->lst.desc = &desc; s->lst.idx = i;
		s->conn = create(s->name, 0, 1 /* XPC_CONNECTION_MACH_SERVICE_LISTENER */);
		seth(s->conn, &s->lst);
		resume(s->conn);
		if (verbose) say("serving ", s->name, 0);
	}
	for (;;)
		sleep(1000);
}
