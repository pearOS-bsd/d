/* record: records from the default input device through the HAL (AudioDeviceCreateIOProcID on the microphone), the way a Mac program does, and says what it heard: record [seconds] [hz]
 * With a frequency it exits 1 unless the recording is that tone.  BSD-2-Clause. */
#include "hal.h"

#define MAX (48000 * 8)
static float rec[MAX];
static volatile u32 frames;
static volatile int calls;

static OSStatus
capture(u32 dev, const TimeStamp *now, const BufferList *in, const TimeStamp *intime, BufferList *out, const TimeStamp *outtime, void *ctx)
{
	u32 i;

	if (in && in->count) {
		const float *p = in->buffers[0].data;
		u32 ch = in->buffers[0].channels, n = in->buffers[0].bytes / (4 * ch);

		for (i = 0; i < n && frames < MAX; i++)
			rec[frames++] = p[i * ch];
	}
	calls++;
	return (0);
}

int
main(int argc, char **argv)
{
	u32 dev = 0, i, first = 0, crossings = 0;
	double rate = 0;
	float peak = 0, v = 0;
	IOProc id = 0;
	int seconds = argc > 1 ? atoi(argv[1]) : 3, hz = argc > 2 ? atoi(argv[2]) : 0;
	OSStatus r;

	get(SYSTEM, F('d', 'I', 'n', ' '), GLOB, &dev, 4);
	get(dev, F('n', 's', 'r', 't'), GLOB, &rate, 8);
	get(dev, F('v', 'm', 'v', 'c'), INPT, &v, 4);
	SAY("default input: device %u, %.0f Hz, volume %.2f\n", dev, rate, v);
	if (!dev)
		return (1);
	r = AudioDeviceCreateIOProcID(dev, capture, 0, &id);
	r = r ? r : AudioDeviceStart(dev, id);
	SAY("start: %d\n", r);
	if (r)
		return (1);
	usleep((u32)seconds * 1000000);
	AudioDeviceStop(dev, id);
	AudioDeviceDestroyIOProcID(dev, id);
	for (i = 0; i < frames; i++) {
		float a = rec[i] < 0 ? -rec[i] : rec[i];

		if (a > peak)
			peak = a;
		if (!first && a > 0.05f)
			first = i;
	}
	for (i = first + 1; first && i < frames; i++)
		if (rec[i - 1] < 0 && rec[i] >= 0)
			crossings++;
	{
		double length = first && frames > first ? (frames - first) / (rate ? rate : 48000.0) : 0, freq = length ? crossings / length : 0;

		SAY("recorded %u frames in %d calls, peak %.2f, tone from frame %u: %.1f Hz\n", frames, calls, peak, first, freq);
		return (hz && !(freq > hz * 0.95 && freq < hz * 1.05) ? 1 : 0);
	}
}
