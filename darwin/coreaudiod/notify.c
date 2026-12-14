/* The clients of coreaudiod and their property listeners.  The client gives a port in System_Open and adds listeners with a one-way message (usually one wildcard listener for each object it knows); when a
 * property changes, each client that listens to the object gets the message 1010500: the addresses out of line, the object and their number (CoreAudio/docs/HAL-PROTOCOL.md).  BSD-2-Clause. */
#include "notify.h"

#define CLIENTS 64
#define LISTENERS 256
#define ANY FOURCC('*', '*', '*', '*')

struct listener { u32 obj; struct address a; };
struct client {
	u32 pid, port;
	int count;
	struct listener l[LISTENERS];
};

static struct client clients[CLIENTS];
static pthread_mutex_t lock;

void notify_init(void) { pthread_mutex_init(&lock, 0); }

static struct client *
find(u32 pid)
{
	int i;

	for (i = 0; i < CLIENTS; i++)
		if (clients[i].port && clients[i].pid == pid)
			return (&clients[i]);
	return (0);
}

static void
drop(struct client *c)
{
	mach_port_deallocate(mach_task_self_, c->port);
	c->port = 0;
	c->count = 0;
}

void
client_open(u32 pid, u32 port)
{
	struct client *c;
	u32 type = 0;
	int i;

	pthread_mutex_lock(&lock);
	for (i = 0; i < CLIENTS; i++)		/* the clients that exited */
		if (clients[i].port && (mach_port_type(mach_task_self_, clients[i].port, &type) != 0 || (type & 0x100000)))
			drop(&clients[i]);
	if ((c = find(pid)))
		drop(c);
	for (i = 0; i < CLIENTS; i++)
		if (!clients[i].port) {
			clients[i].pid = pid;
			clients[i].port = port;
			clients[i].count = 0;
			break;
		}
	if (i == CLIENTS)
		logf_("coreaudiod: too many clients, %u hears of no change\n", pid);
	pthread_mutex_unlock(&lock);
}

void
client_close(u32 pid)
{
	struct client *c;

	pthread_mutex_lock(&lock);
	if ((c = find(pid)))
		drop(c);
	pthread_mutex_unlock(&lock);
}

void
listener_add(u32 pid, u32 obj, struct address a)
{
	struct client *c;

	pthread_mutex_lock(&lock);
	if ((c = find(pid)) && c->count < LISTENERS) {
		c->l[c->count].obj = obj;
		c->l[c->count].a = a;
		c->count++;
	}
	pthread_mutex_unlock(&lock);
}

void
listener_remove(u32 pid, u32 obj, struct address a)
{
	struct client *c;
	int i;

	pthread_mutex_lock(&lock);
	if ((c = find(pid)))
		for (i = 0; i < c->count; i++)
			if (c->l[i].obj == obj && c->l[i].a.selector == a.selector && c->l[i].a.scope == a.scope && c->l[i].a.element == a.element) {
				c->l[i] = c->l[--c->count];
				break;
			}
	pthread_mutex_unlock(&lock);
}

static int
matches(const struct listener *l, u32 obj, const struct address *a)
{
	return (l->obj == obj && (l->a.selector == ANY || l->a.selector == a->selector) && (l->a.scope == ANY || l->a.scope == a->scope) &&
	    (l->a.element == 0xffffffffu || l->a.element == a->element));
}

struct notification {
	u32 bits, size, remote, local, voucher, id;
	u32 descriptors;
	u32 address_lo, address_hi, flags, bytes;	/* the OOL descriptor */
	u32 ndr[2], object, count;
};

void
notify(u32 obj, const struct address *changed, u32 count)
{
	struct address out[16];
	int i, k;
	u32 n, j;

	pthread_mutex_lock(&lock);
	for (i = 0; i < CLIENTS; i++) {
		struct client *c = &clients[i];
		struct notification m;
		u64 p = (u64)out;
		int kr;

		if (!c->port)
			continue;
		for (n = 0, j = 0; j < count && n < 16; j++)
			for (k = 0; k < c->count; k++)
				if (matches(&c->l[k], obj, &changed[j])) {
					out[n++] = changed[j];
					break;
				}
		if (!n)
			continue;
		memset(&m, 0, sizeof(m));
		m.bits = 19 /* copy the send right */ | 0x80000000u;
		m.size = sizeof(m);
		m.remote = c->port;
		m.id = 1010500;
		m.descriptors = 1;
		m.address_lo = (u32)p;
		m.address_hi = (u32)(p >> 32);
		m.flags = 0x01000100;		/* virtual copy, out of line */
		m.bytes = n * sizeof(struct address);
		m.ndr[1] = 1;
		m.object = obj;
		m.count = n;
		kr = mach_msg(&m, 1 | 0x10 /* send, with a timeout */, sizeof(m), 0, 0, 20, 0);
		if (log_requests)
			logf_("coreaudiod: notify %u of object %u ('%c%c%c%c' ...): 0x%x\n", c->pid, obj, out[0].selector >> 24, (out[0].selector >> 16) & 255, (out[0].selector >> 8) & 255, out[0].selector & 255, kr);
		if (kr == 0x10000003)		/* the port is dead: the client exited */
			drop(c);
	}
	pthread_mutex_unlock(&lock);
}

void
notify_one(u32 obj, u32 selector, u32 scope)
{
	struct address a = { selector, scope, 0 };

	notify(obj, &a, 1);
}
