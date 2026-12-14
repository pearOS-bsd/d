/* sine: plays a tone through the real CoreAudio client API (AudioObject*, IOProc) on the default output device, the way a Mac program does.  sine [seconds] [hz] [sample rate to set] [buffer frames to set]
 * Freestanding (no header of Apple's): the few declarations are written here.  BSD-2-Clause. */
typedef unsigned int u32;
typedef int OSStatus;
typedef struct { u32 selector, scope, element; } Address;
typedef struct { u32 channels, bytes; void *data; } Buffer;
typedef struct { u32 count; Buffer buffers[1]; } BufferList;
typedef struct { double sample; unsigned long host; double scalar; unsigned long word; unsigned char smpte[24]; u32 flags, reserved; } TimeStamp;
typedef OSStatus (*IOProc)(u32, const TimeStamp *, const BufferList *, const TimeStamp *, BufferList *, const TimeStamp *, void *);

extern OSStatus AudioObjectSetPropertyData(u32 obj, const Address *a, u32 qsize, const void *qual, u32 size, const void *data);
extern OSStatus AudioObjectGetPropertyData(u32 obj, const Address *a, u32 qsize, const void *qual, u32 *size, void *data);
extern OSStatus AudioDeviceCreateIOProcID(u32 dev, IOProc proc, void *ctx, IOProc *id);
extern OSStatus AudioDeviceStart(u32 dev, IOProc id);
extern OSStatus AudioDeviceStop(u32 dev, IOProc id);
extern OSStatus AudioDeviceDestroyIOProcID(u32 dev, IOProc id);
extern int snprintf(char *s, unsigned long n, const char *fmt, ...);
extern long write(int fd, const void *buf, unsigned long n);
extern int usleep(u32 us);
extern int atoi(const char *s);
extern double sin(double x);

#define F(a, b, c, d) ((u32)(a) << 24 | (u32)(b) << 16 | (u32)(c) << 8 | (u32)(d))
#define SAY(...) do { char b_[256]; int n_ = snprintf(b_, sizeof(b_), __VA_ARGS__); write(1, b_, n_); } while (0)

static double phase, step;
static volatile unsigned long frames_done;
static volatile int calls;

static OSStatus
render(u32 dev, const TimeStamp *now, const BufferList *in, const TimeStamp *intime, BufferList *out, const TimeStamp *outtime, void *ctx)
{
	u32 b, i, c;

	for (b = 0; out && b < out->count; b++) {
		float *p = out->buffers[b].data;
		u32 ch = out->buffers[b].channels, n = out->buffers[b].bytes / (4 * ch);

		for (i = 0; i < n; i++) {
			float s = (float)(0.5 * sin(phase));

			phase += step;
			if (phase > 6.283185307179586)
				phase -= 6.283185307179586;
			for (c = 0; c < ch; c++)
				*p++ = s;
		}
		frames_done += n;
	}
	calls++;
	return (0);
}

static OSStatus get(u32 obj, u32 sel, u32 scope, void *data, u32 *size);

/* what a program sees of a device's output: its streams and their channels ('slay', an AudioBufferList) */
static void
show(u32 dev, const char *when)
{
	u32 streams[8], n = sizeof(streams), config[16], c = sizeof(config);
	OSStatus r = get(dev, F('s', 't', 'm', '#'), F('o', 'u', 't', 'p'), streams, &n), r2;

	config[0] = config[2] = 0;
	r2 = get(dev, F('s', 'l', 'a', 'y'), F('o', 'u', 't', 'p'), config, &c);
	SAY("%s: device %u: %d, %u output streams; configuration %d, %u buffers, %u channels\n", when, dev, r, r ? 0 : n / 4, r2, config[0], config[2]);
}

static OSStatus
get(u32 obj, u32 sel, u32 scope, void *data, u32 *size)
{
	Address a = { sel, scope, 0 };

	return (AudioObjectGetPropertyData(obj, &a, 0, 0, size, data));
}

int
main(int argc, char **argv)
{
	u32 dev = 0, size = 4;
	double rate = 0;
	IOProc id = 0;
	int seconds = argc > 1 ? atoi(argv[1]) : 3, hz = argc > 2 ? atoi(argv[2]) : 440;
	OSStatus r;

	{
		u32 list[16], n = sizeof(list), i;

		r = get(1, F('d', 'e', 'v', '#'), F('g', 'l', 'o', 'b'), list, &n);
		SAY("devices: %d, %u\n", r, n / 4);
		for (i = 0; !r && i < n / 4; i++)
			show(list[i], "before");
		dev = 0;
		size = 4;
	}
	r = get(1, F('d', 'O', 'u', 't'), F('g', 'l', 'o', 'b'), &dev, &size);
	SAY("default output: %d device %u\n", r, dev);
	if (r || !dev)
		return (1);
	if (argc > 3 && atoi(argv[3])) {
		double want = atoi(argv[3]);
		Address a = { F('n', 's', 'r', 't'), F('g', 'l', 'o', 'b'), 0 };

		SAY("set rate %.0f: %d\n", want, AudioObjectSetPropertyData(dev, &a, 0, 0, 8, &want));
		usleep(300000);
	}
	if (argc > 4 && atoi(argv[4])) {
		u32 want = (u32)atoi(argv[4]), got = 0;
		Address a = { F('f', 's', 'i', 'z'), F('g', 'l', 'o', 'b'), 0 };

		r = AudioObjectSetPropertyData(dev, &a, 0, 0, 4, &want);
		size = 4;
		get(dev, F('f', 's', 'i', 'z'), F('g', 'l', 'o', 'b'), &got, &size);
		SAY("set buffer %u: %d, reads %u\n", want, r, got);
	}
	size = 8;
	r = get(dev, F('n', 's', 'r', 't'), F('g', 'l', 'o', 'b'), &rate, &size);
	SAY("nominal rate: %d %.0f\n", r, rate);
	step = 6.283185307179586 * hz / (rate ? rate : 48000);
	r = AudioDeviceCreateIOProcID(dev, render, 0, &id);
	SAY("create IOProc: %d\n", r);
	if (r)
		return (1);
	SAY("AudioDeviceStart at %p\n", (void *)AudioDeviceStart);
	r = AudioDeviceStart(dev, id);
	SAY("start: %d\n", r);
	if (r)
		return (1);
	show(dev, "running");
	usleep((u32)seconds * 1000000);
	SAY("calls %d frames %lu (%u frames each)\n", calls, frames_done, calls ? (u32)(frames_done / (unsigned)calls) : 0);
	r = AudioDeviceStop(dev, id);
	SAY("stop: %d\n", r);
	AudioDeviceDestroyIOProcID(dev, id);
	return (0);
}
