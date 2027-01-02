// SPDX-License-Identifier: BSD-2-Clause
// What logd knows about one process: ids, images, subsystems (from the metadata stream of libsystem_trace and dyld).
#include "logd.h"
#include <libproc.h>

void buf_add(struct buf *b, const void *p, size_t n)
{
	if (b->len + n > b->cap) {
		b->cap = (b->len + n) * 2 + 256;
		b->p = realloc(b->p, b->cap);
		if (!b->p) abort();
	}
	memcpy(b->p + b->len, p, n);
	b->len += n;
}
void buf_zero(struct buf *b, size_t n) { static const uint8_t z[64]; while (n) { size_t k = n < sizeof z ? n : sizeof z; buf_add(b, z, k); n -= k; } }

// The 0x800 bytes libtrace keeps at the end of the buffer header: +0x18 shared cache uuid, +0x29 path of the executable (macOS 26.7.2).
struct proc *proc_create(firehose_client_t fc)
{
	struct proc *p = calloc(1, sizeof *p);
	if (!p) return NULL;
	pid_t pid = 0;
	p->refs = 1;
	p->uniqueid = firehose_client_get_unique_pid(fc, &pid);
	p->pid = pid;
	p->pidversion = firehose_client_get_pid_version(fc);
	p->euid = firehose_client_get_euid(fc);
	if (!pid) return p;	// the kernel's buffer
	size_t n = 0;
	const uint8_t *m = firehose_client_get_metadata_buffer(fc, &n);
	if (n >= 0x429) {
		memcpy(p->dsc_uuid, m + 0x18, 16);
		char path[1024];
		strlcpy(path, (const char *)m + 0x29, sizeof path);
		if (path[0] == '/' && !macho_uuid(path, p->main_uuid)) uuidtext_write(path, p->main_uuid);
		dsc_write_later(p->dsc_uuid);
	}
	return p;
}

void proc_release(struct proc *p)
{
	if (--p->refs) return;
	for (size_t i = 0; i < p->nsubs; i++) free(p->subs[i].names);
	free(p->subs);
	free(p->images);
	free(p);
}

static void add_image(struct proc *p, const uint8_t *d, size_t len)
{
	// uuid, load address, size of __TEXT, path
	if (len < 33 || d[len - 1]) return;
	struct image im;
	memcpy(im.uuid, d, 16);
	memcpy(&im.load, d + 16, 8);
	memcpy(&im.size, d + 24, 8);
	for (size_t i = 0; i < p->nimages; i++) if (p->images[i].load == im.load && !memcmp(p->images[i].uuid, im.uuid, 16)) return;
	struct image *v = realloc(p->images, (p->nimages + 1) * sizeof im);
	if (!v) return;
	p->images = v;
	p->images[p->nimages++] = im;
	uuidtext_write((const char *)d + 32, im.uuid);
}

static void add_subsystem(struct proc *p, const uint8_t *d, size_t len)
{
	// u16 id, u8 length of the subsystem, u8 of the category (both with the NUL), the two strings
	if (len < 4) return;
	uint16_t id; memcpy(&id, d, 2);
	uint8_t sl = d[2], cl = d[3];
	if (!sl || !cl || 4u + sl + cl > len || d[3 + sl] || d[3 + sl + cl]) return;
	for (size_t i = 0; i < p->nsubs; i++) if (p->subs[i].id == id) return;
	struct subsystem *v = realloc(p->subs, (p->nsubs + 1) * sizeof *v);
	char *names = malloc(sl + cl);
	if (v) p->subs = v;
	if (!v || !names) { free(names); return; }
	memcpy(names, d + 4, sl + cl);
	p->subs[p->nsubs++] = (struct subsystem){ id, names, sl, cl };
}

// libtrace appends a record for each os_log_create to the metadata buffer, after the path: {u16 at +2: first record, u16 at +4: end}, both
// from +0x29; each record is {id u16, lengths u8 u8, "subsystem\0category\0"}, padded to an even size (macOS 26.7.2, _os_log_create).
// A record that does not fit there comes as a metadata tracepoint.
void proc_subsystems(struct proc *p, firehose_client_t fc)
{
	size_t n = 0;
	if (!p->pid) return;
	const uint8_t *m = firehose_client_get_metadata_buffer(fc, &n);
	uint16_t at, end;
	memcpy(&at, m + 2, 2);
	memcpy(&end, m + 4, 2);
	if (n < 0x29 || end > n - 0x29) return;
	while (at + 4u <= end) {
		const uint8_t *r = m + 0x29 + at;
		size_t len = 4u + r[2] + r[3];
		if (at + len > end) break;
		add_subsystem(p, r, len);
		at += (len + 1) & ~(size_t)1;
	}
}

// tracepoints: u64 id (namespace, type, flags, code), u64 thread, u64 time delta:48 | length:16, data, padded to 8
void proc_metadata(struct proc *p, const uint8_t *data, size_t len)
{
	for (size_t off = 0; off + 24 <= len;) {
		uint16_t n; memcpy(&n, data + off + 22, 2);
		uint8_t ns = data[off], type = data[off + 1];
		if (!data[off] || off + 24 + n > len) break;
		if (ns == 5 /* metadata */ && type == 1) add_image(p, data + off + 24, n);
		else if (ns == 5 && type == 2) add_subsystem(p, data + off + 24, n);
		off += (24 + (size_t)n + 7) & ~(size_t)7;
	}
}
