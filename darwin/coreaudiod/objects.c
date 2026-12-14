/* The HAL object model of coreaudiod: the system object, one output device with its stream and controls, and the IO contexts.  The ids, classes, selectors and sizes follow what a Mac answers
 * (CoreAudio/docs/REAL-HAL-PROPERTIES.md).  BSD-2-Clause. */
#include "objects.h"
#include "oss.h"

#define ERR_WHO FOURCC('w', 'h', 'o', '?')	/* kAudioHardwareUnknownPropertyError */
#define ERR_OBJ FOURCC('!', 'o', 'b', 'j')	/* kAudioHardwareBadObjectError */

#define DEVICE_UID "BuiltInSpeakerDevice"
#define SC_OUTPUT FOURCC('o', 'u', 't', 'p')
#define SC_INPUT FOURCC('i', 'n', 'p', 't')

static int
put(struct value *v, const void *p, u32 n)
{
	if (n > sizeof(v->data))
		return (FOURCC('!', 's', 'i', 'z'));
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

static struct asbd
float_format(void)
{
	struct asbd f = { RATE, FOURCC('l', 'p', 'c', 'm'), 1 | 8, 4 * CHANNELS, 1, 4 * CHANNELS, CHANNELS, 32, 0 };	/* float, packed, interleaved */

	return (f);
}

int
obj_class(u32 obj, u32 *cls, u32 *base)
{
	*base = FOURCC('a', 'o', 'b', 'j');
	switch (obj) {
	case OBJ_SYSTEM: *cls = FOURCC('a', 's', 'y', 's'); return (1);
	case OBJ_DEVICE: *cls = FOURCC('a', 'd', 'e', 'v'); return (1);
	case OBJ_STREAM: *cls = FOURCC('a', 's', 't', 'r'); return (1);	/* kAudioStreamClassID: the client keeps no other stream */
	case OBJ_VOLUME: *cls = FOURCC('v', 'l', 'm', 'e'); *base = FOURCC('l', 'e', 'v', 'l'); return (1);
	case OBJ_MUTE: *cls = FOURCC('m', 'u', 't', 'e'); *base = FOURCC('t', 'o', 'g', 'l'); return (1);
	}
	if (obj >= OBJ_IOCONTEXT) {
		*cls = FOURCC('i', 'o', 'c', 't');
		return (1);
	}
	return (0);
}

static int
system_get(struct address a, const void *qual, u32 qlen, struct value *v)
{
	static const u32 devices[] = { OBJ_DEVICE };

	switch (a.selector) {
	case FOURCC('d', 'e', 'v', '#'): return (put(v, devices, sizeof(devices)));
	case FOURCC('o', 'w', 'n', 'd'): return (put(v, devices, sizeof(devices)));
	case FOURCC('d', 'O', 'u', 't'):
	case FOURCC('s', 'O', 'u', 't'): return (put32(v, OBJ_DEVICE));
	case FOURCC('d', 'I', 'n', ' '): return (put32(v, 0));
	case FOURCC('s', 't', 'd', 'v'): return (put32(v, 0));
	case FOURCC('v', 'e', 'r', 's'): return (put32(v, 1));	/* the client asks the server for the default devices only when the server has a version */
	case FOURCC('m', 'l', 'k', 'f'): return (put32(v, 0));
	case FOURCC('l', 'm', 'a', 'k'): return (puts_(v, "pearOS"));
	case FOURCC('l', 'n', 'a', 'm'): return (puts_(v, ""));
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
	case FOURCC('a', 'm', 's', 't'):
	case FOURCC('p', 'm', 'u', 't'): return (put32(v, 0));
	case FOURCC('u', 'i', 'd', 'd'): {	/* the device of a UID (a CFString qualifier, sent as UTF-16) */
		return (put32(v, OBJ_DEVICE));
	}
	}
	(void)qual; (void)qlen;
	return (ERR_WHO);
}

static int
device_get(struct address a, struct value *v)
{
	static const u32 streams[] = { OBJ_STREAM }, controls[] = { OBJ_VOLUME, OBJ_MUTE }, owned[] = { OBJ_STREAM, OBJ_VOLUME, OBJ_MUTE };
	static const double rates[] = { RATE, RATE };
	static const u32 chans[] = { 1, 2 };

	switch (a.selector) {
	case FOURCC('l', 'n', 'a', 'm'):
	case FOURCC('n', 'a', 'm', 'e'): return (puts_(v, oss_device_name()));
	case FOURCC('l', 'm', 'a', 'k'): return (puts_(v, "pearOS"));
	case FOURCC('u', 'i', 'd', ' '): return (puts_(v, DEVICE_UID));
	case FOURCC('m', 'u', 'i', 'd'): return (puts_(v, "Speaker"));
	case FOURCC('t', 'r', 'a', 'n'): return (put32(v, FOURCC('n', 'i', 't', 'l')));
	case FOURCC('s', 't', 'd', 'v'): return (put32(v, OBJ_SYSTEM));
	case FOURCC('a', 'k', 'i', 'n'): { u32 self = OBJ_DEVICE; return (put(v, &self, 4)); }
	case FOURCC('c', 'l', 'k', 'd'): return (put32(v, 0));
	case FOURCC('l', 'i', 'v', 'n'): return (put32(v, 1));
	case FOURCC('g', 'o', 'i', 'n'):
	case FOURCC('g', 'o', 'n', 'e'): return (put32(v, 0));
	case FOURCC('d', 'f', 'l', 't'):
	case FOURCC('s', 'f', 'l', 't'): return (put32(v, a.scope == SC_INPUT ? 0 : 1));
	case FOURCC('o', 'i', 'n', 'k'): return (put32(v, 0xffffffffu));	/* hog mode: pid -1 */
	case FOURCC('l', 't', 'n', 'c'):
	case FOURCC('s', 'a', 'f', 't'): return (put32(v, 0));
	case FOURCC('h', 'i', 'd', 'n'): return (put32(v, 0));
	case FOURCC('s', 't', 'm', '#'): return (put(v, streams, a.scope == SC_INPUT ? 0 : sizeof(streams)));
	case FOURCC('c', 't', 'r', 'l'): return (put(v, controls, a.scope == SC_INPUT ? 0 : sizeof(controls)));
	case FOURCC('o', 'w', 'n', 'd'): return (put(v, owned, sizeof(owned)));
	case FOURCC('n', 's', 'r', 't'): return (putf64(v, RATE));
	case FOURCC('n', 's', 'r', '#'): return (put(v, rates, sizeof(rates)));
	case FOURCC('f', 's', 'i', 'z'): return (put32(v, BUFFER_FRAMES));
	case FOURCC('b', 's', 'i', 'z'): return (put32(v, BUFFER_FRAMES * 4 * CHANNELS));
	case FOURCC('f', 's', 'z', '#'): { static const double r[] = { BUFFER_FRAMES, BUFFER_FRAMES }; return (put(v, r, sizeof(r))); }
	case FOURCC('b', 's', 'z', '#'): { static const double r[] = { BUFFER_FRAMES * 4 * CHANNELS, BUFFER_FRAMES * 4 * CHANNELS }; return (put(v, r, sizeof(r))); }
	case FOURCC('d', 'c', 'h', '2'): return (put(v, chans, sizeof(chans)));
	case FOURCC('i', 'o', 'c', 't'):	/* the description of the IO context of this device: the client edits it and sends it back with CreateIOContext */
		v->len = (u32)snprintf((char *)v->data, sizeof(v->data),
		    "<?xml version=\"1.0\" encoding=\"UTF-8\"?><plist version=\"1.0\"><dict>"
		    "<key>uid</key><string>" DEVICE_UID "</string>"
		    "<key>master</key><string>" DEVICE_UID "</string>"
		    "<key>subdevices</key><array><dict><key>uid</key><string>" DEVICE_UID "</string></dict></array>"
		    "<key>device id</key><integer>%u</integer></dict></plist>", OBJ_DEVICE);
		return (0);
	case FOURCC('s', 'l', 'a', 'y'): {	/* AudioBufferList: the number of buffers and, for each, channels, bytes, a null pointer */
		struct { u32 count, pad, channels, bytes; u64 data; } l = { 1, 0, CHANNELS, 0, 0 };

		if (a.scope == SC_INPUT)
			return (put32(v, 0));
		return (put(v, &l, sizeof(l)));
	}
	}
	return (ERR_WHO);
}

static int
stream_get(struct address a, struct value *v)
{
	struct asbd f = float_format();
	struct ranged_asbd r;

	switch (a.selector) {
	case FOURCC('s', 't', 'd', 'v'): return (put32(v, OBJ_DEVICE));
	case FOURCC('s', 'a', 'c', 't'): return (put32(v, 1));
	case FOURCC('s', 'd', 'i', 'r'): return (put32(v, 0));	/* output */
	case FOURCC('t', 'e', 'r', 'm'): return (put32(v, FOURCC('s', 'p', 'k', 'r')));
	case FOURCC('s', 'c', 'h', 'n'): return (put32(v, 1));
	case FOURCC('l', 't', 'n', 'c'): return (put32(v, 0));
	case FOURCC('l', 'n', 'a', 'm'): return (puts_(v, "Output"));
	case FOURCC('s', 'f', 'm', 't'):
	case FOURCC('p', 'f', 't', ' '): return (put(v, &f, sizeof(f)));
	case FOURCC('s', 'f', 'm', 'a'):
	case FOURCC('p', 'f', 't', 'a'):
		r.f = f;
		r.min = r.max = RATE;
		return (put(v, &r, sizeof(r)));
	case FOURCC('o', 'w', 'n', 'd'): return (put(v, 0, 0));
	}
	return (ERR_WHO);
}

/* what the client asks about its IO context: its streams (56 bytes each: the stream, the direction, the starting channel, the latency and the format), and what the device would answer */
static int
context_get(struct address a, struct value *v)
{
	struct { u32 stream, is_input, channel, latency; struct asbd format; } info = { OBJ_STREAM, 0, 1, 0, float_format() };

	switch (a.selector) {
	case FOURCC('g', 'r', 'i', 'd'): return (put(v, &info, a.scope == SC_INPUT ? 0 : sizeof(info)));
	}
	return (device_get(a, v));
}

static int
control_get(u32 obj, struct address a, struct value *v)
{
	switch (a.selector) {
	case FOURCC('s', 't', 'd', 'v'): return (put32(v, OBJ_DEVICE));
	case FOURCC('c', 's', 'c', 'p'): return (put32(v, SC_OUTPUT));
	case FOURCC('c', 'e', 'l', 'm'): return (put32(v, 0));
	case FOURCC('o', 'w', 'n', 'd'): return (put(v, 0, 0));
	case FOURCC('l', 'c', 's', 'v'): if (obj == OBJ_VOLUME) return (putf32(v, oss_volume())); break;
	case FOURCC('l', 'c', 'd', 'v'): if (obj == OBJ_VOLUME) return (putf32(v, (oss_volume() - 1.0f) * 64.0f)); break;
	case FOURCC('l', 'c', 'd', 'r'): if (obj == OBJ_VOLUME) { static const double r[] = { -64.0, 0.0 }; return (put(v, r, sizeof(r))); } break;
	case FOURCC('b', 'c', 'v', 'l'): if (obj == OBJ_MUTE) return (put32(v, (u32)oss_mute())); break;
	}
	return (ERR_WHO);
}

/* the properties of the device that stand for its main controls */
static int
device_control_get(struct address a, struct value *v)
{
	if (a.scope == SC_INPUT)
		return (ERR_WHO);
	switch (a.selector) {
	case FOURCC('v', 'o', 'l', 'm'):
	case FOURCC('v', 'm', 'v', 'c'): return (putf32(v, oss_volume()));
	case FOURCC('v', 'o', 'l', 'd'): return (putf32(v, (oss_volume() - 1.0f) * 64.0f));
	case FOURCC('m', 'u', 't', 'e'): return (put32(v, (u32)oss_mute()));
	}
	return (ERR_WHO);
}

int
obj_get(u32 obj, struct address a, const void *qual, u32 qlen, struct value *v)
{
	u32 cls, base;

	if (!obj_class(obj, &cls, &base))
		return (ERR_OBJ);
	v->is_string = 0;
	v->len = 0;
	switch (a.selector) {
	case FOURCC('c', 'l', 'a', 's'): return (put32(v, cls));
	case FOURCC('b', 'c', 'l', 's'): return (put32(v, base));
	}
	switch (obj) {
	case OBJ_SYSTEM: return (system_get(a, qual, qlen, v));
	case OBJ_DEVICE: {
		int r = device_get(a, v);

		return (r == ERR_WHO ? device_control_get(a, v) : r);
	}
	case OBJ_STREAM: return (stream_get(a, v));
	case OBJ_VOLUME:
	case OBJ_MUTE: return (control_get(obj, a, v));
	}
	if (obj >= OBJ_IOCONTEXT)
		return (context_get(a, v));
	return (ERR_WHO);
}

int
obj_settable(u32 obj, struct address a)
{
	if (obj == OBJ_DEVICE || obj == OBJ_VOLUME || obj == OBJ_MUTE)
		switch (a.selector) {
		case FOURCC('v', 'o', 'l', 'm'):
		case FOURCC('v', 'm', 'v', 'c'):
		case FOURCC('m', 'u', 't', 'e'):
		case FOURCC('l', 'c', 's', 'v'):
		case FOURCC('b', 'c', 'v', 'l'):
			return (1);
		}
	return (0);
}

int
obj_set(u32 obj, struct address a, const void *data, u32 len)
{
	if (!obj_settable(obj, a) || len < 4)
		return (0);	/* accepted and ignored, as for the settings that change nothing here */
	if (a.selector == FOURCC('m', 'u', 't', 'e') || a.selector == FOURCC('b', 'c', 'v', 'l'))
		oss_set_mute(*(const u32 *)data != 0);
	else
		oss_set_volume(*(const float *)data);
	return (0);
}
