/* The HAL object model of coreaudiod: the system object, the devices of sound(4) (one for what a card plays, one for what it records, as a Mac has its speakers and its microphone apart) with their
 * stream and controls, and the IO contexts.  Ids, classes, selectors and sizes follow what a Mac answers (CoreAudio/docs/REAL-HAL-PROPERTIES.md).  BSD-2-Clause. */
#include "objects.h"
#include "notify.h"
#include "io.h"
#include "oss.h"

#define ERR_WHO FOURCC('w', 'h', 'o', '?')	/* kAudioHardwareUnknownPropertyError */
#define ERR_OBJ FOURCC('!', 'o', 'b', 'j')	/* kAudioHardwareBadObjectError */
#define ERR_SIZE FOURCC('!', 's', 'i', 'z')
#define ERR_FORMAT FOURCC('!', 'd', 'a', 't')	/* kAudioDeviceUnsupportedFormatError */

#define SC_GLOBAL FOURCC('g', 'l', 'o', 'b')
#define SC_OUTPUT FOURCC('o', 'u', 't', 'p')
#define SC_INPUT FOURCC('i', 'n', 'p', 't')

struct device devices[MAX_DEVICES];
int default_output = -1, default_input = -1, default_system = -1;

static const u32 rates[] = { 44100, 48000, 88200, 96000 };
#define NRATES 4

static int
put(struct value *v, const void *p, u32 n)
{
	if (n > sizeof(v->data))
		return (ERR_SIZE);
	v->is_string = 0;
	v->len = n;
	memcpy(v->data, p, n);
	return (0);
}

static int put32(struct value *v, u32 x) { return (put(v, &x, 4)); }
static int putf32(struct value *v, float x) { return (put(v, &x, 4)); }
static int putf64(struct value *v, double x) { return (put(v, &x, 8)); }

static int
puts_(struct value *v, const char *s)
{
	int r = put(v, s, (u32)strlen(s));

	v->is_string = 1;
	return (r);
}

struct asbd { double rate; u32 format, flags, bytes_packet, frames_packet, bytes_frame, channels, bits, reserved; };
struct ranged_asbd { struct asbd f; double min, max; };
struct range { double min, max; };

static struct asbd
float_format(u32 rate)
{
	struct asbd f = { rate, FOURCC('l', 'p', 'c', 'm'), 1 | 8, 4 * CHANNELS, 1, 4 * CHANNELS, CHANNELS, 32, 0 };	/* float, packed, interleaved */

	return (f);
}

static const u32 *
scope_of(const struct device *d)
{
	static const u32 in = SC_INPUT, out = SC_OUTPUT;

	return (d->input ? &in : &out);
}

/* ---- the devices ---- */
void
devices_scan(int first)
{
	struct oss_unit u[16];
	int n = oss_units(u, 16), seen[MAX_DEVICES], i, k, side, changed = 0;
	int out_default = -1, in_default = -1;

	memset(seen, 0, sizeof(seen));
	for (k = 0; k < n; k++)
		for (side = 0; side < 2; side++) {
			struct device *d;
			int slot = -1;

			if (side == 0 ? !u[k].play : !u[k].record)
				continue;
			for (i = 0; i < MAX_DEVICES; i++)
				if (devices[i].used && devices[i].unit == u[k].unit && devices[i].input == side && !strcmp(devices[i].name, u[k].name))
					slot = i;
			if (slot < 0) {
				for (i = 0; i < MAX_DEVICES && devices[i].used; i++)
					;
				if (i == MAX_DEVICES)
					continue;
				slot = i;
				d = &devices[slot];
				memset(d, 0, sizeof(*d));
				d->used = 1;
				d->unit = u[k].unit;
				d->input = side;
				d->rate = 48000;
				d->frames = DEFAULT_FRAMES;
				memcpy(d->name, u[k].name, sizeof(d->name));
				if (u[k].is_default)
					snprintf(d->uid, sizeof(d->uid), side ? "BuiltInMicrophoneDevice" : "BuiltInSpeakerDevice");
				else
					snprintf(d->uid, sizeof(d->uid), "pcm%d:%s", d->unit, side ? "in" : "out");
				d->volume = oss_volume(d->unit, side);
				d->mute = oss_mute(d->unit, side);
				changed = 1;
			}
			seen[slot] = 1;
			if (u[k].is_default) {
				if (side)
					in_default = slot;
				else
					out_default = slot;
			}
		}
	for (i = 0; i < MAX_DEVICES; i++)
		if (devices[i].used && !seen[i]) {
			devices[i].used = 0;
			changed = 1;
		}
	for (i = 0; i < MAX_DEVICES; i++) {	/* without a marked card, the first one */
		if (!devices[i].used)
			continue;
		if (devices[i].input && in_default < 0)
			in_default = i;
		if (!devices[i].input && out_default < 0)
			out_default = i;
	}
	if (default_output < 0 || !devices[default_output].used)
		default_output = default_system = out_default;
	if (default_input < 0 || !devices[default_input].used)
		default_input = in_default;
	if (default_system < 0 || !devices[default_system].used)
		default_system = default_output;
	if (changed && !first) {
		static const u32 sel[] = { FOURCC('d', 'e', 'v', '#'), FOURCC('d', 'O', 'u', 't'), FOURCC('d', 'I', 'n', ' '), FOURCC('s', 'O', 'u', 't') };
		for (i = 0; i < 4; i++)
			notify_one(OBJ_SYSTEM, sel[i], SC_GLOBAL);
	}
}

static void
announce_volume(int i)
{
	struct address a[3], c[2];
	u32 scope = *scope_of(&devices[i]);

	a[0].selector = FOURCC('v', 'o', 'l', 'm'); a[1].selector = FOURCC('v', 'm', 'v', 'c'); a[2].selector = FOURCC('v', 'o', 'l', 'd');
	a[0].scope = a[1].scope = a[2].scope = scope;
	a[0].element = a[1].element = a[2].element = 0;
	notify(DEVICE_ID(i), a, 3);
	c[0].selector = FOURCC('l', 'c', 's', 'v'); c[1].selector = FOURCC('l', 'c', 'd', 'v');
	c[0].scope = c[1].scope = SC_GLOBAL;
	c[0].element = c[1].element = 0;
	notify(DEVICE_ID(i) + PART_VOLUME, c, 2);
}

static void
announce_mute(int i)
{
	notify_one(DEVICE_ID(i), FOURCC('m', 'u', 't', 'e'), *scope_of(&devices[i]));
	notify_one(DEVICE_ID(i) + PART_MUTE, FOURCC('b', 'c', 'v', 'l'), SC_GLOBAL);
}

void
devices_poll(void)
{
	int i;

	for (i = 0; i < MAX_DEVICES; i++) {
		struct device *d = &devices[i];
		float v;
		int m;

		if (!d->used)
			continue;
		v = oss_volume(d->unit, d->input);
		m = oss_mute(d->unit, d->input);
		if (v != d->volume) {
			d->volume = v;
			announce_volume(i);
		}
		if (m != d->mute) {
			d->mute = m;
			announce_mute(i);
		}
	}
}

void
device_set_running(int i, int running)
{
	if (devices[i].running == running)
		return;
	devices[i].running = running;
	notify_one(DEVICE_ID(i), FOURCC('g', 'o', 'i', 'n'), SC_GLOBAL);
	notify_one(DEVICE_ID(i), FOURCC('g', 'o', 'n', 'e'), SC_GLOBAL);
}

struct device *
device_of(u32 obj, int *part)
{
	u32 k = obj - OBJ_DEVICES;

	if (obj < OBJ_DEVICES || k >= MAX_DEVICES * DEVICE_IDS || !devices[k / DEVICE_IDS].used || k % DEVICE_IDS > PART_MUTE)
		return (0);
	*part = (int)(k % DEVICE_IDS);
	return (&devices[k / DEVICE_IDS]);
}

int
obj_class(u32 obj, u32 *cls, u32 *base)
{
	int part;

	*base = FOURCC('a', 'o', 'b', 'j');
	if (obj == OBJ_SYSTEM) {
		*cls = FOURCC('a', 's', 'y', 's');
		return (1);
	}
	if (device_of(obj, &part)) {
		switch (part) {
		case PART_DEVICE: *cls = FOURCC('a', 'd', 'e', 'v'); break;
		case PART_STREAM: *cls = FOURCC('a', 's', 't', 'r'); break;	/* kAudioStreamClassID: the client keeps no other stream */
		case PART_VOLUME: *cls = FOURCC('v', 'l', 'm', 'e'); *base = FOURCC('l', 'e', 'v', 'l'); break;
		default: *cls = FOURCC('m', 'u', 't', 'e'); *base = FOURCC('t', 'o', 'g', 'l'); break;
		}
		return (1);
	}
	if (obj >= OBJ_IOCONTEXT && io_device(obj) >= 0) {
		*cls = FOURCC('i', 'o', 'c', 't');
		return (1);
	}
	return (0);
}

/* the device with this UID (sent as UTF-16) */
static u32
device_with_uid(const u16 *uid, u32 units)
{
	int i;
	u32 k;

	for (i = 0; i < MAX_DEVICES; i++) {
		if (!devices[i].used)
			continue;
		for (k = 0; k < units && devices[i].uid[k] && uid[k] == (u8)devices[i].uid[k]; k++)
			;
		if (k == units && !devices[i].uid[k])
			return (DEVICE_ID(i));
	}
	return (0);
}

static int
system_get(struct address a, const void *qual, u32 qlen, struct value *v)
{
	u32 ids[MAX_DEVICES], n = 0;
	int i;

	switch (a.selector) {
	case FOURCC('d', 'e', 'v', '#'):
	case FOURCC('o', 'w', 'n', 'd'):
		for (i = 0; i < MAX_DEVICES; i++)
			if (devices[i].used)
				ids[n++] = DEVICE_ID(i);
		return (put(v, ids, n * 4));
	case FOURCC('d', 'O', 'u', 't'): return (put32(v, default_output < 0 ? 0 : DEVICE_ID(default_output)));
	case FOURCC('s', 'O', 'u', 't'): return (put32(v, default_system < 0 ? 0 : DEVICE_ID(default_system)));
	case FOURCC('d', 'I', 'n', ' '): return (put32(v, default_input < 0 ? 0 : DEVICE_ID(default_input)));
	case FOURCC('s', 't', 'd', 'v'): return (put32(v, 0));
	case FOURCC('v', 'e', 'r', 's'): return (put32(v, 1));	/* the client asks the server for the default devices only when the server has a version */
	case FOURCC('m', 'l', 'k', 'f'): return (put32(v, 0));
	case FOURCC('p', 'l', 'g', '#'):
	case FOURCC('b', 'o', 'x', '#'):
	case FOURCC('t', 'm', 'g', '#'):
	case FOURCC('c', 'l', 'k', '#'):
	case FOURCC('t', 'r', 'n', '#'):
	case FOURCC('p', 'r', 's', '#'):
	case FOURCC('t', 'p', 's', '#'): return (put(v, 0, 0));
	case FOURCC('h', 'w', 'p', 'o'):
	case FOURCC('s', 'e', 'r', 'v'):
	case FOURCC('s', 'l', 'e', 'p'):
	case FOURCC('u', 'n', 'l', 'd'):
	case FOURCC('p', 'o', 'w', 'h'):
	case FOURCC('p', 'm', 'u', 't'): return (put32(v, 0));
	case FOURCC('u', 'i', 'd', 'd'): return (put32(v, qual && qlen >= 2 ? device_with_uid(qual, qlen / 2) : 0));
	}
	return (ERR_WHO);
}

static int
device_get(int i, struct address a, struct value *v)
{
	struct device *d = &devices[i];
	u32 stream = DEVICE_ID(i) + PART_STREAM, controls[] = { DEVICE_ID(i) + PART_VOLUME, DEVICE_ID(i) + PART_MUTE }, owned[] = { stream, controls[0], controls[1] };
	static const u32 chans[] = { 1, 2 };
	u32 scope = *scope_of(d);
	int mine = a.scope == SC_GLOBAL || a.scope == scope || a.scope == FOURCC('*', '*', '*', '*');
	int sided = mine && a.scope != SC_GLOBAL;	/* volume, mute: on the device's own side only, as a Mac's */

	switch (a.selector) {
	case FOURCC('l', 'n', 'a', 'm'):
	case FOURCC('n', 'a', 'm', 'e'): return (puts_(v, d->name));
	case FOURCC('l', 'm', 'a', 'k'): return (puts_(v, "pearOS"));
	case FOURCC('u', 'i', 'd', ' '): return (puts_(v, d->uid));
	case FOURCC('m', 'u', 'i', 'd'): return (puts_(v, d->input ? "Microphone" : "Speaker"));
	case FOURCC('t', 'r', 'a', 'n'): return (put32(v, FOURCC('p', 'c', 'i', ' ')));	/* not 'built-in': the Mac's libraries then expect Apple's speakers, their acoustic ID and tunings */
	case FOURCC('s', 't', 'd', 'v'): return (put32(v, OBJ_SYSTEM));
	case FOURCC('a', 'k', 'i', 'n'): { u32 self = DEVICE_ID(i); return (put(v, &self, 4)); }
	case FOURCC('c', 'l', 'k', 'd'): return (put32(v, 0));
	case FOURCC('l', 'i', 'v', 'n'): return (put32(v, 1));
	case FOURCC('g', 'o', 'i', 'n'):
	case FOURCC('g', 'o', 'n', 'e'): return (put32(v, (u32)d->running));
	case FOURCC('d', 'f', 'l', 't'): return (put32(v, mine && i == (d->input ? default_input : default_output)));
	case FOURCC('s', 'f', 'l', 't'): return (put32(v, mine && !d->input && i == default_system));
	case FOURCC('o', 'i', 'n', 'k'): return (put32(v, 0xffffffffu));	/* hog mode: pid -1 */
	case FOURCC('l', 't', 'n', 'c'):
	case FOURCC('s', 'a', 'f', 't'):
	case FOURCC('h', 'i', 'd', 'n'):
	case FOURCC('s', 'p', 's', 'i'): return (put32(v, 0));
	case FOURCC('s', 't', 'm', '#'): return (put(v, &stream, mine ? 4 : 0));
	case FOURCC('c', 't', 'r', 'l'): return (put(v, controls, mine ? sizeof(controls) : 0));
	case FOURCC('o', 'w', 'n', 'd'): return (put(v, owned, sizeof(owned)));
	case FOURCC('n', 's', 'r', 't'): return (putf64(v, d->rate));
	case FOURCC('n', 's', 'r', '#'): {
		struct range r[NRATES];
		int k;

		for (k = 0; k < NRATES; k++)
			r[k].min = r[k].max = rates[k];
		return (put(v, r, sizeof(r)));
	}
	case FOURCC('f', 's', 'i', 'z'): return (put32(v, d->frames));
	case FOURCC('b', 's', 'i', 'z'): return (put32(v, d->frames * 4 * CHANNELS));
	case FOURCC('f', 's', 'z', '#'): { struct range r = { MIN_FRAMES, MAX_FRAMES }; return (put(v, &r, sizeof(r))); }
	case FOURCC('b', 's', 'z', '#'): { struct range r = { MIN_FRAMES * 4 * CHANNELS, MAX_FRAMES * 4 * CHANNELS }; return (put(v, &r, sizeof(r))); }
	case FOURCC('d', 'c', 'h', '2'): return (put(v, chans, sizeof(chans)));
	case FOURCC('s', 'r', 'n', 'd'): {	/* the preferred channel layout: an AudioChannelLayout with a left and a right channel described */
		struct { u32 tag, bitmap, count; struct { u32 label, flags; float at[3]; } c[2]; } l = { 0, 0, 2, { { 1, 0, { 0, 0, 0 } }, { 2, 0, { 0, 0, 0 } } } };

		if (!mine)
			break;
		return (put(v, &l, sizeof(l)));
	}
	case FOURCC('i', 'o', 'c', 't'):	/* the description of the IO context of this device: the client edits it and sends it back with CreateIOContext */
		v->len = (u32)snprintf((char *)v->data, sizeof(v->data),
		    "<?xml version=\"1.0\" encoding=\"UTF-8\"?><plist version=\"1.0\"><dict><key>uid</key><string>%s</string><key>master</key><string>%s</string>"
		    "<key>subdevices</key><array><dict><key>uid</key><string>%s</string></dict></array><key>device id</key><integer>%u</integer></dict></plist>",
		    d->uid, d->uid, d->uid, DEVICE_ID(i));
		return (0);
	case FOURCC('s', 'l', 'a', 'y'): {	/* AudioBufferList: the number of buffers and, for each, channels, bytes, a null pointer */
		struct { u32 count, pad, channels, bytes; u64 data; } l = { 1, 0, CHANNELS, 0, 0 };

		l.bytes = d->frames * 4 * CHANNELS;

		if (a.scope == SC_GLOBAL)
			break;
		if (!mine) {		/* the other side: a list with no buffers */
			u32 none[2] = { 0, 0 };

			return (put(v, none, sizeof(none)));
		}
		return (put(v, &l, sizeof(l)));
	}
	case FOURCC('d', 'u', 'c', 'k'): {	/* the Mac's client asks whether the device has it before it ducks: 16 bytes, settable */
		u32 none[4] = { 0, 0, 0, 0 };

		if (a.scope != FOURCC('o', 'u', 't', 'p') || !sided)
			break;
		return (put(v, none, sizeof(none)));
	}
	case FOURCC('v', 'o', 'l', 'm'):
	case FOURCC('v', 'm', 'v', 'c'):
		if (!sided || a.element)		/* the main volume only, on the scope of the device */
			break;
		return (putf32(v, oss_volume(d->unit, d->input)));
	case FOURCC('v', 'o', 'l', 'd'):
		if (!sided || a.element)
			break;
		return (putf32(v, (oss_volume(d->unit, d->input) - 1.0f) * 64.0f));
	case FOURCC('v', 'd', 'b', '#'):
		if (!sided || a.element)
			break;
		{ struct range r = { -64.0, 0.0 }; return (put(v, &r, sizeof(r))); }
	case FOURCC('m', 'u', 't', 'e'):
		if (!sided || a.element)
			break;
		return (put32(v, (u32)oss_mute(d->unit, d->input)));
	}
	return (ERR_WHO);
}

static int
stream_get(int i, struct address a, struct value *v)
{
	struct device *d = &devices[i];
	struct asbd f = float_format(d->rate);
	struct ranged_asbd r[NRATES];
	int k;

	switch (a.selector) {
	case FOURCC('s', 't', 'd', 'v'): return (put32(v, DEVICE_ID(i)));
	case FOURCC('s', 'a', 'c', 't'): return (put32(v, 1));
	case FOURCC('s', 'd', 'i', 'r'): return (put32(v, (u32)d->input));
	case FOURCC('t', 'e', 'r', 'm'): return (put32(v, d->input ? FOURCC('m', 'i', 'c', 'r') : FOURCC('s', 'p', 'k', 'r')));
	case FOURCC('s', 'c', 'h', 'n'): return (put32(v, 1));
	case FOURCC('l', 't', 'n', 'c'): return (put32(v, 0));
	case FOURCC('l', 'n', 'a', 'm'): return (puts_(v, d->input ? "Input" : "Output"));
	case FOURCC('s', 'f', 'm', 't'):
	case FOURCC('p', 'f', 't', ' '): return (put(v, &f, sizeof(f)));
	case FOURCC('s', 'f', 'm', 'a'):
	case FOURCC('p', 'f', 't', 'a'):
		for (k = 0; k < NRATES; k++) {
			r[k].f = float_format(rates[k]);
			r[k].min = r[k].max = rates[k];
		}
		return (put(v, r, sizeof(r)));
	case FOURCC('o', 'w', 'n', 'd'): return (put(v, 0, 0));
	}
	return (ERR_WHO);
}

/* what the client asks about its IO context: its streams (56 bytes each: the stream, the direction, the starting channel, the latency and the format), and what the device would answer */
static int
context_get(u32 obj, struct address a, struct value *v)
{
	int i = io_device(obj);
	struct { u32 stream, is_input, channel, latency; struct asbd format; } info;

	if (i < 0)
		return (ERR_OBJ);
	info.stream = DEVICE_ID(i) + PART_STREAM;
	info.is_input = (u32)devices[i].input;
	info.channel = 1;
	info.latency = 0;
	info.format = float_format(devices[i].rate);
	switch (a.selector) {
	case FOURCC('g', 'r', 'i', 'd'): return (put(v, &info, a.scope == *scope_of(&devices[i]) ? sizeof(info) : 0));
	case FOURCC('f', 's', 'i', 'z'): return (put32(v, io_frames(obj)));
	case FOURCC('b', 's', 'i', 'z'): return (put32(v, io_frames(obj) * 4 * CHANNELS));
	}
	return (device_get(i, a, v));
}

static int
control_get(int i, int part, struct address a, struct value *v)
{
	struct device *d = &devices[i];

	switch (a.selector) {
	case FOURCC('s', 't', 'd', 'v'): return (put32(v, DEVICE_ID(i)));
	case FOURCC('c', 's', 'c', 'p'): return (put32(v, *scope_of(d)));
	case FOURCC('c', 'e', 'l', 'm'): return (put32(v, 0));
	case FOURCC('o', 'w', 'n', 'd'): return (put(v, 0, 0));
	case FOURCC('l', 'c', 's', 'v'): if (part == PART_VOLUME) return (putf32(v, oss_volume(d->unit, d->input))); break;
	case FOURCC('l', 'c', 'd', 'v'): if (part == PART_VOLUME) return (putf32(v, (oss_volume(d->unit, d->input) - 1.0f) * 64.0f)); break;
	case FOURCC('l', 'c', 'd', 'r'): if (part == PART_VOLUME) { struct range r = { -64.0, 0.0 }; return (put(v, &r, sizeof(r))); } break;
	case FOURCC('b', 'c', 'v', 'l'): if (part == PART_MUTE) return (put32(v, (u32)oss_mute(d->unit, d->input))); break;
	}
	return (ERR_WHO);
}

int
obj_get(u32 obj, struct address a, const void *qual, u32 qlen, struct value *v)
{
	u32 cls, base;
	int part;
	struct device *d;

	if (!obj_class(obj, &cls, &base))
		return (ERR_OBJ);
	v->is_string = 0;
	v->len = 0;
	switch (a.selector) {
	case FOURCC('c', 'l', 'a', 's'): return (put32(v, cls));
	case FOURCC('b', 'c', 'l', 's'): return (put32(v, base));
	}
	if (obj == OBJ_SYSTEM)
		return (system_get(a, qual, qlen, v));
	if ((d = device_of(obj, &part))) {
		int i = (int)(d - devices);

		return (part == PART_DEVICE ? device_get(i, a, v) : part == PART_STREAM ? stream_get(i, a, v) : control_get(i, part, a, v));
	}
	if (obj >= OBJ_IOCONTEXT)
		return (context_get(obj, a, v));
	return (ERR_WHO);
}

int
obj_settable(u32 obj, struct address a)
{
	if (obj == OBJ_SYSTEM)
		switch (a.selector) {
		case FOURCC('d', 'O', 'u', 't'): case FOURCC('d', 'I', 'n', ' '): case FOURCC('s', 'O', 'u', 't'):
			return (1);
		}
	switch (a.selector) {
	case FOURCC('v', 'o', 'l', 'm'): case FOURCC('v', 'm', 'v', 'c'): case FOURCC('v', 'o', 'l', 'd'): case FOURCC('m', 'u', 't', 'e'):
	case FOURCC('l', 'c', 's', 'v'): case FOURCC('l', 'c', 'd', 'v'): case FOURCC('b', 'c', 'v', 'l'):
	case FOURCC('n', 's', 'r', 't'): case FOURCC('f', 's', 'i', 'z'): case FOURCC('s', 'f', 'm', 't'): case FOURCC('p', 'f', 't', ' '):
	case FOURCC('d', 'u', 'c', 'k'):
		return (obj != OBJ_SYSTEM);
	}
	return (0);
}

static int
set_rate(int i, double rate)
{
	int k;

	for (k = 0; k < NRATES; k++)
		if (rate == (double)rates[k])
			break;
	if (k == NRATES)
		return (ERR_FORMAT);
	if (devices[i].rate == rates[k])
		return (0);
	devices[i].rate = rates[k];
	notify_one(DEVICE_ID(i), FOURCC('n', 's', 'r', 't'), SC_GLOBAL);
	notify_one(DEVICE_ID(i) + PART_STREAM, FOURCC('s', 'f', 'm', 't'), SC_GLOBAL);
	notify_one(DEVICE_ID(i) + PART_STREAM, FOURCC('p', 'f', 't', ' '), SC_GLOBAL);
	return (0);
}

static int
set_default(u32 selector, u32 obj)
{
	int part, *which, i;
	struct device *d = device_of(obj, &part);

	which = selector == FOURCC('d', 'O', 'u', 't') ? &default_output : selector == FOURCC('d', 'I', 'n', ' ') ? &default_input : &default_system;
	if (!d || part != PART_DEVICE || d->input != (which == &default_input))
		return (ERR_OBJ);
	i = (int)(d - devices);
	if (*which != i) {
		*which = i;
		notify_one(OBJ_SYSTEM, selector, SC_GLOBAL);
		notify_one(DEVICE_ID(i), selector == FOURCC('s', 'O', 'u', 't') ? FOURCC('s', 'f', 'l', 't') : FOURCC('d', 'f', 'l', 't'), *scope_of(d));
	}
	return (0);
}

int
obj_set(u32 obj, struct address a, const void *data, u32 len)
{
	int part = PART_DEVICE, i = -1;
	struct device *d = device_of(obj, &part);
	static struct value probe;

	/* a property the object does not have cannot be set, as on a Mac */
	if (obj_get(obj, a, 0, 0, &probe) == ERR_WHO)
		return (ERR_WHO);

	if (obj == OBJ_SYSTEM)
		return (obj_settable(obj, a) && len >= 4 ? set_default(a.selector, *(const u32 *)data) : 0);
	if (d)
		i = (int)(d - devices);
	else if (obj >= OBJ_IOCONTEXT && (i = io_device(obj)) >= 0)
		d = &devices[i];
	if (!d || !obj_settable(obj, a) || len < 4)
		return (0);	/* accepted and ignored, as for the settings that change nothing here */
	switch (a.selector) {
	case FOURCC('m', 'u', 't', 'e'):
	case FOURCC('b', 'c', 'v', 'l'):
		d->mute = *(const u32 *)data != 0;
		oss_set_mute(d->unit, d->input, d->mute);
		announce_mute(i);
		break;
	case FOURCC('v', 'o', 'l', 'm'):
	case FOURCC('v', 'm', 'v', 'c'):
	case FOURCC('l', 'c', 's', 'v'):
		oss_set_volume(d->unit, d->input, *(const float *)data);
		d->volume = oss_volume(d->unit, d->input);
		announce_volume(i);
		break;
	case FOURCC('v', 'o', 'l', 'd'):
	case FOURCC('l', 'c', 'd', 'v'):
		oss_set_volume(d->unit, d->input, *(const float *)data / 64.0f + 1.0f);
		d->volume = oss_volume(d->unit, d->input);
		announce_volume(i);
		break;
	case FOURCC('f', 's', 'i', 'z'): {
		u32 f = *(const u32 *)data;

		f = f < MIN_FRAMES ? MIN_FRAMES : f > MAX_FRAMES ? MAX_FRAMES : f;
		if (obj >= OBJ_IOCONTEXT)
			io_set_frames(obj, f);
		else
			d->frames = f;
		notify_one(obj, FOURCC('f', 's', 'i', 'z'), SC_GLOBAL);
		break;
	}
	case FOURCC('n', 's', 'r', 't'):
		return (len >= 8 ? set_rate(i, *(const double *)data) : ERR_SIZE);
	case FOURCC('s', 'f', 'm', 't'):
	case FOURCC('p', 'f', 't', ' '):
		return (len >= sizeof(struct asbd) ? set_rate(i, ((const struct asbd *)data)->rate) : ERR_SIZE);
	}
	return (0);
}
