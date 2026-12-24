/* coreaudiod of pearOS: serves com.apple.audio.audiohald with the MIG subsystem of the Mac's coreaudiod (ids 1010000.., the client side is HALC in CoreAudio.framework), over FreeBSD sound(4).
 * The protocol, message by message: CoreAudio/docs/HAL-PROTOCOL.md.  Every id and layout here was read from Apple's own binary.  COREAUDIOD_TRACE=1 logs each request.  BSD-2-Clause. */
#include "mach.h"
#include "objects.h"
#include "io.h"
#include "notify.h"
#include "cf.h"

#define SEND_MSG 1
#define RCV_MSG 2
#define MOVE_SEND_ONCE 18
#define COPY_SEND 19
#define MAKE_SEND 20
#define MIG_BAD_ID (-303)
#define MIG_BAD_ARGUMENTS (-304)

int log_requests;
static u32 service, hald, pset;

void
logf_(const char *fmt, ...)
{
	char b[512];
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vsnprintf(b, sizeof(b), fmt, ap);
	va_end(ap);
	if (n > 0)
		write(2, b, n < (int)sizeof(b) ? (unsigned long)n : sizeof(b) - 1);
}

/* ---- replies ---- */
static void
send_reply(u32 *m, u32 reply_port, u32 id, u32 size, int complex)
{
	int kr;

	if (!reply_port)		/* a message with no answer (the listeners are added one way) */
		return;
	m[0] = MOVE_SEND_ONCE | (complex ? 0x80000000u : 0);
	m[1] = size;
	m[2] = reply_port;
	m[3] = m[4] = 0;
	m[5] = id + 100;
	kr = mach_msg(m, SEND_MSG, size, 0, 0, 0, 0);
	if (kr)
		logf_("coreaudiod: reply to %u failed 0x%x\n", id, kr);
}

static void
ndr(u32 *w)
{
	w[0] = 0;
	w[1] = 1;	/* NDR_record: little endian */
}

/* a plain answer: the return code and, when it is 0, up to 8 bytes of value */
static void
reply_value(u32 rp, u32 id, int ret, const void *val, u32 len)
{
	u32 m[16];

	memset(m, 0, sizeof(m));
	ndr(m + 6);
	m[8] = (u32)ret;
	if (ret == 0 && len)
		memcpy(m + 9, val, len);
	send_reply(m, rp, id, 0x24 + (ret == 0 ? len : 0), 0);
}

static void reply(u32 rp, u32 id, int ret) { reply_value(rp, id, ret, 0, 0); }

/* an answer with one block of data out of line: the count is in elements (the client checks size == count * element) */
static void
reply_ool(u32 rp, u32 id, const void *data, u32 bytes, u32 count)
{
	u32 m[16];
	u64 p = (u64)data;

	memset(m, 0, sizeof(m));
	m[6] = 1;
	memcpy(m + 7, &p, 8);
	m[9] = 0x01000100;		/* virtual copy, not deallocated: type OOL (1) in the top byte, copy (1) in the second */
	m[10] = bytes;
	ndr(m + 11);
	m[13] = count;
	send_reply(m, rp, id, 0x38, 1);
}

static u32
port_descriptor(u32 *w, u32 name, u32 disposition)
{
	w[0] = name;
	w[1] = 0;
	w[2] = disposition << 16;	/* {u16 pad, u8 disposition, u8 type = port} */
	return (3);
}

/* ---- the properties ---- */
static void
log_prop(u32 id, u32 obj, struct address a, int ret, u32 len)
{
	if (log_requests)
		logf_("coreaudiod: %u obj %u '%c%c%c%c' '%c%c%c%c' el %u -> %s 0x%x len %u\n", id, obj,
		    a.selector >> 24, (a.selector >> 16) & 255, (a.selector >> 8) & 255, a.selector & 255,
		    a.scope >> 24, (a.scope >> 16) & 255, (a.scope >> 8) & 255, a.scope & 255,
		    a.element, ret ? "error" : "ok", ret, len);
}

/* which routine asked decides how the bytes go back (the client chooses the routine from the type of the property) */
static void
get_property(u32 rp, u32 id, u32 obj, struct address a, const void *qual, u32 qlen)
{
	static struct value v;
	static u16 wide[2048];
	int ret = obj_get(obj, a, qual, qlen, &v);
	u32 i;

	log_prop(id, obj, a, ret, v.len);
	switch (id) {
	case 1010016: case 1010017: case 1010018: case 1010023: case 1010024:	/* one 32 bit number */
		reply_value(rp, id, ret, v.data, 4);
		return;
	case 1010025:								/* one double */
		reply_value(rp, id, ret, v.data, 8);
		return;
	}
	if (ret) {
		reply(rp, id, ret);
		return;
	}
	switch (id) {
	case 1010019: case 1010020:
		reply_ool(rp, id, v.data, v.len, v.len / 4);
		return;
	case 1010026: case 1010055: case 1010056:
		reply_ool(rp, id, v.data, v.len, v.len / 8);
		return;
	case 1010021: case 1010022: case 1010028: case 1010040: case 1010041: case 1010042:	/* a CFString: UTF-16 */
		for (i = 0; i < v.len && i < 2048; i++)
			wide[i] = v.data[i];
		reply_ool(rp, id, wide, i * 2, i);
		return;
	default:								/* the generic routine and the property lists: the bytes */
		reply_ool(rp, id, v.data, v.len, v.len);
		return;
	}
}

/* ---- one request ---- */
/* the device a description of an IO context names: its "device id", or its "uid" */
static int
description_device(const u8 *data, u32 len)
{
	CFDataRef d = CFDataCreate(0, data, (long)len);
	CFTypeRef p = d ? CFPropertyListCreateWithData(0, d, 0, 0, 0) : 0;
	int device = -1, part, n = 0, i;

	if (p && CFGetTypeID(p) == CFDictionaryGetTypeID()) {
		CFStringRef key = CFStringCreateWithCString(0, "device id", kCFStringEncodingUTF8), uid_key = CFStringCreateWithCString(0, "uid", kCFStringEncodingUTF8);
		CFTypeRef v = CFDictionaryGetValue(p, key);
		struct device *dev = 0;

		if (v && CFGetTypeID(v) == CFNumberGetTypeID() && CFNumberGetValue(v, 3 /* SInt32 */, &n))
			dev = device_of((u32)n, &part);
		if (dev && part == PART_DEVICE)
			device = (int)(dev - devices);
		else if ((v = CFDictionaryGetValue(p, uid_key)) && CFGetTypeID(v) == CFStringGetTypeID()) {
			char uid[64];

			if (CFStringGetCString(v, uid, sizeof(uid), kCFStringEncodingUTF8))
				for (i = 0; i < MAX_DEVICES; i++)
					if (devices[i].used && !strcmp(devices[i].uid, uid))
						device = i;
		}
		CFRelease(key);
		CFRelease(uid_key);
	}
	if (p)
		CFRelease(p);
	if (d)
		CFRelease(d);
	return (device);
}

static const u32 *request_token;	/* the audit token of the sender of the request in hand */

static void
request(u32 *m, u32 pid)
{
	u32 id = m[5], rp = m[2];
	int complex = (m[0] & 0x80000000u) != 0;
	struct address a;
	u32 cls, base, r[16];

	switch (id) {
	case 1010000: case 1010037: case 1010053: case 1010060: case 1010061: case 1010062: case 1010066: case 1010071:	/* System_Open and its later forms */
		if (log_requests)
			logf_("coreaudiod: open %u by %u\n", id, pid);
		if (complex)		/* the port the client hears of changes on */
			client_open(pid, m[7]);
		reply(rp, id, 0);
		return;
	case 1010001:
		client_close(pid);
		reply(rp, id, 0);
		return;
	case 1010002: {			/* System_GetObjectInfo: the object's port, class and base class */
		u32 obj = m[8];

		if (!obj_class(obj, &cls, &base)) {
			logf_("coreaudiod: object info of %u: no such object\n", obj);
			reply(rp, id, FOURCC('!', 'o', 'b', 'j'));
			return;
		}
		memset(r, 0, sizeof(r));
		r[6] = 1;
		port_descriptor(r + 7, service, MAKE_SEND);
		ndr(r + 10);
		r[12] = cls;
		r[13] = base;

		send_reply(r, rp, id, 0x38, 1);
		return;
	}
	case 1010003: {			/* System_CreateIOContext: a property list that describes it */
		u32 ctx = 0;
		int ret = FOURCC('!', 'd', 'a', 't');

		if (complex) {
			u64 p;

			memcpy(&p, m + 7, 8);
			ret = io_context_create(description_device((const u8 *)p, m[10]), &ctx);
			if (log_requests)
				logf_("coreaudiod: create IO context (%u bytes of description) -> %u, 0x%x\n", m[10], ctx, ret);
			vm_deallocate(mach_task_self_, p, m[10]);
		}
		reply_value(rp, id, ret, &ctx, 4);
		return;
	}
	case 1010004:
		io_context_destroy(m[8]);
		reply(rp, id, 0);
		return;
	case 1010059: {			/* IOContext_Fetch_Workgroup_Port: the port of the work interval that the IO thread joins; the kernel of pearOS schedules no deadlines, so any port of ours does (it answers no flags: a default workgroup) */
		static u32 workgroup;

		if (!workgroup && !mach_port_allocate(mach_task_self_, 1, &workgroup))
			mach_port_insert_right(mach_task_self_, workgroup, workgroup, MAKE_SEND);
		memset(r, 0, sizeof(r));
		r[6] = 1;
		port_descriptor(r + 7, workgroup, COPY_SEND);
		send_reply(r, rp, id, 0x28, 1);
		return;
	}
	case 1010010:			/* IOContext_SetClientControlPort */
		io_set_control_port(m[12], m[7]);
		reply(rp, id, 0);
		return;
	case 1010012:			/* IOContext_Stop */
		if (log_requests)
			logf_("coreaudiod: stop %u\n", m[8]);
		reply(rp, id, io_stop(m[8]));
		return;
	case 1010063: case 1010069: {	/* IOContext_Start_Shmem (the client's port: it asks for each cycle with a message) and ..._With_Shmem_SemaphoreTimeout (its port and two semaphores); we answer our port, the shared memory and its size */
		int semaphores = id == 1010069;
		u32 ctx = semaphores ? m[18] : m[12], server_port, memory, size;
		int ret = io_start(ctx, request_token, m[7], semaphores ? m[10] : 0, semaphores ? m[13] : 0, &server_port, &memory, &size);

		if (log_requests)
			logf_("coreaudiod: start %u (%s) -> 0x%x, %u bytes of memory\n", ctx, semaphores ? "semaphores" : "messages", ret, size);
		if (ret) {
			reply(rp, id, ret);
			return;
		}
		memset(r, 0, sizeof(r));
		r[6] = 2;
		port_descriptor(r + 7, server_port, MAKE_SEND);
		port_descriptor(r + 10, memory, COPY_SEND);
		ndr(r + 13);
		r[15] = size;
		send_reply(r, rp, id, 0x40, 1);
		return;
	}
	case 1010013: case 1010014: {	/* Object_HasProperty, Object_IsPropertySettable */
		struct value v;
		u32 yes;
		int ret;

		a.selector = m[9]; a.scope = m[10]; a.element = m[11];
		ret = obj_get(m[8], a, 0, 0, &v);
		yes = id == 1010013 ? ret == 0 : (u32)obj_settable(m[8], a);
		log_prop(id, m[8], a, ret, yes);
		reply_value(rp, id, id == 1010014 ? ret : 0, &yes, 4);
		return;
	}
	case 1010016: case 1010017: case 1010019: case 1010021: case 1010022: case 1010023: case 1010024: case 1010025: case 1010026: case 1010027: case 1010028: case 1010055:
		a.selector = m[9]; a.scope = m[10]; a.element = m[11];
		get_property(rp, id, m[8], a, m + 12, m[1] > 0x30 ? m[1] - 0x30 : 0);
		return;
	case 1010015: case 1010018: case 1010020: case 1010040: case 1010041: case 1010042: case 1010043: case 1010044: case 1010045: case 1010056: {	/* with a qualifier out of line */
		u64 p;

		if (!complex) {		/* DI32_QCFString and friends without a block */
			a.selector = m[9]; a.scope = m[10]; a.element = m[11];
			get_property(rp, id, m[8], a, 0, 0);
			return;
		}
		memcpy(&p, m + 7, 8);
		a.selector = m[14]; a.scope = m[15]; a.element = m[16];
		get_property(rp, id, m[13], a, (const void *)p, m[10]);
		if (p)
			vm_deallocate(mach_task_self_, p, m[10]);
		return;
	}
	case 1010046: case 1010033: case 1010034: case 1010047: case 1010048: case 1010049: case 1010050: case 1010051: case 1010052: case 1010057:	/* settings with blocks that change nothing here (the streams an IO proc uses) */
		reply(rp, id, 0);
		return;
	case 1010030: case 1010031: case 1010032:	/* SetPropertyData of a number */
		a.selector = m[9]; a.scope = m[10]; a.element = m[11];
		log_prop(id, m[8], a, 0, 4);
		reply(rp, id, obj_set(m[8], a, m + 12, id == 1010032 ? 8 : 4));
		return;
	case 1010029: {			/* the generic SetPropertyData: the qualifier and the data out of line */
		u64 qual, data;

		memcpy(&qual, m + 7, 8);
		memcpy(&data, m + 11, 8);
		a.selector = m[18]; a.scope = m[19]; a.element = m[20];
		log_prop(id, m[17], a, 0, m[14]);
		reply(rp, id, obj_set(m[17], a, (const void *)data, m[14]));
		if (qual)
			vm_deallocate(mach_task_self_, qual, m[10]);
		if (data)
			vm_deallocate(mach_task_self_, data, m[14]);
		return;
	}
	case 1010035: case 1010036:	/* Object_AddPropertyListener, RemovePropertyListener: one-way messages */
		a.selector = m[9]; a.scope = m[10]; a.element = m[11];
		if (id == 1010035)
			listener_add(pid, m[8], a);
		else
			listener_remove(pid, m[8], a);
		reply(rp, id, 0);
		return;
	}
	logf_("coreaudiod: unhandled request %u size %u%s\n", id, m[1], complex ? " (complex)" : "");
	if (rp)
		reply(rp, id, MIG_BAD_ID);
}

int
main(int argc, char **argv)
{
	static u32 buf[16384];
	u64 polled = 0;
	int kr;

	(void)argc; (void)argv;
	log_requests = getenv("COREAUDIOD_TRACE") != 0;
	kr = bootstrap_check_in(bootstrap_port, "com.apple.audio.audiohald", &hald);
	logf_("coreaudiod: check-in audiohald 0x%x port 0x%x\n", kr, hald);
	if (kr)
		return (1);
	bootstrap_check_in(bootstrap_port, "com.apple.audio.coreaudiod", &service);
	mach_port_allocate(mach_task_self_, 3 /* PORT_SET */, &pset);
	mach_port_insert_member(mach_task_self_, hald, pset);
	if (service)
		mach_port_insert_member(mach_task_self_, service, pset);
	service = hald;		/* the objects answer on the port the client found */
	io_init();
	notify_init();
	devices_scan(1);
	for (;;) {
		/* receive, with the sender's audit token (the clients are told apart by their process), and a timeout: the mixer and the cards are looked at twice a second */
		kr = mach_msg(buf, RCV_MSG | 0x100 | (3 << 24), 0, sizeof(buf), pset, 500, 0);
		if (mach_absolute_time() - polled > 400000000ul) {
			polled = mach_absolute_time();
			devices_scan(0);
			devices_poll();
		}
		if (kr == 0x10004003)		/* MACH_RCV_TIMED_OUT */
			continue;
		if (kr) {
			logf_("coreaudiod: receive 0x%x\n", kr);
			continue;
		}
		/* the trailer follows the message: type, size, sequence number, security token (2 words), audit token (8 words: the 6th is the process) */
		request_token = buf + (buf[1] + 3) / 4 + 5;
		request(buf, buf[(buf[1] + 3) / 4 + 10]);
	}
}
