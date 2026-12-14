/* props: what a program like Control Center does with the HAL: the devices, the default ones, the volume and the mute of the default output, listeners on them.
 *   props                 read, set the volume to 0.30 and mute on and off, wait for the notifications, then 3 s for changes made by others (mixer)
 *   props default UID     make the device with this UID the default output
 * BSD-2-Clause. */
#include "hal.h"

static volatile int heard_volume, heard_mute, heard_default, heard_other;

static OSStatus
changed(u32 obj, u32 n, const Address *a, void *ctx)
{
	u32 i;
	char s[5], t[5];

	for (i = 0; i < n; i++) {
		SAY("  changed: object %u '%s' '%s'\n", obj, four(a[i].selector, s), four(a[i].scope, t));
		if (a[i].selector == F('v', 'm', 'v', 'c') || a[i].selector == F('v', 'o', 'l', 'm'))
			heard_volume++;
		else if (a[i].selector == F('m', 'u', 't', 'e'))
			heard_mute++;
		else if (a[i].selector == F('d', 'O', 'u', 't'))
			heard_default++;
		else
			heard_other++;
	}
	return (0);
}

static void
list(void)
{
	u32 ids[16], n = sizeof(ids), i;
	Address a = { F('d', 'e', 'v', '#'), GLOB, 0 };
	u32 out = 0, in = 0;

	AudioObjectGetPropertyData(SYSTEM, &a, 0, 0, &n, ids);
	for (i = 0; i < n / 4; i++) {
		u32 so[4], si[4], no = sizeof(so), ni = sizeof(si);
		Address o = { F('s', 't', 'm', '#'), OUTP, 0 }, inp = { F('s', 't', 'm', '#'), INPT, 0 };
		double rate = 0;

		AudioObjectGetPropertyData(ids[i], &o, 0, 0, &no, so);
		AudioObjectGetPropertyData(ids[i], &inp, 0, 0, &ni, si);
		get(ids[i], F('n', 's', 'r', 't'), GLOB, &rate, 8);
		SAY("device %u: %u output streams, %u input streams, %.0f Hz\n", ids[i], no / 4, ni / 4, rate);
	}
	get(SYSTEM, F('d', 'O', 'u', 't'), GLOB, &out, 4);
	get(SYSTEM, F('d', 'I', 'n', ' '), GLOB, &in, 4);
	SAY("default output %u input %u\n", out, in);
}

int
main(int argc, char **argv)
{
	u32 dev = 0, mute = 0, settable_ = 0;
	unsigned char settable = 0;
	float v = 0;
	Address vmvc = { F('v', 'm', 'v', 'c'), OUTP, 0 }, volm = { F('v', 'o', 'l', 'm'), OUTP, 0 }, mut = { F('m', 'u', 't', 'e'), OUTP, 0 }, dout = { F('d', 'O', 'u', 't'), GLOB, 0 };
	OSStatus r;

	(void)settable_;
	list();
	get(SYSTEM, F('d', 'O', 'u', 't'), GLOB, &dev, 4);
	SAY("listen: %d %d %d %d\n", AudioObjectAddPropertyListener(dev, &vmvc, changed, 0), AudioObjectAddPropertyListener(dev, &volm, changed, 0),
	    AudioObjectAddPropertyListener(dev, &mut, changed, 0), AudioObjectAddPropertyListener(SYSTEM, &dout, changed, 0));
	if (argc > 1 && !strcmp(argv[1], "watch")) {		/* only what others change */
		SAY("watching\n");
		usleep(6000000);
		get(dev, F('v', 'm', 'v', 'c'), OUTP, &v, 4);
		get(dev, F('m', 'u', 't', 'e'), OUTP, &mute, 4);
		SAY("external: volume %.2f mute %u, notified %d %d\n", v, mute, heard_volume, heard_mute);
		return (heard_volume && heard_mute ? 0 : 1);
	}
	if (argc > 2 && !strcmp(argv[1], "default")) {
		u32 ids[16], n = sizeof(ids), i;
		Address a = { F('d', 'e', 'v', '#'), GLOB, 0 };

		AudioObjectGetPropertyData(SYSTEM, &a, 0, 0, &n, ids);
		for (i = 0; i < n / 4; i++) {
			u32 s[4], ns = sizeof(s);
			Address st = { F('s', 't', 'm', '#'), OUTP, 0 };

			AudioObjectGetPropertyData(ids[i], &st, 0, 0, &ns, s);
			if (ns && ids[i] != dev) {
				r = set(SYSTEM, F('d', 'O', 'u', 't'), GLOB, &ids[i], 4);
				usleep(500000);
				get(SYSTEM, F('d', 'O', 'u', 't'), GLOB, &dev, 4);
				SAY("set default output %u: %d, now %u, notified %d\n", ids[i], r, dev, heard_default);
				return (0);
			}
		}
		SAY("no other output device\n");
		return (1);
	}
	r = get(dev, F('v', 'm', 'v', 'c'), OUTP, &v, 4);
	AudioObjectIsPropertySettable(dev, &vmvc, &settable);
	SAY("has vmvc %d settable %d\n", AudioObjectHasProperty(dev, &vmvc), settable);
	SAY("volume (vmvc): %d %.2f\n", r, v);
	v = 0;
	r = get(dev, F('v', 'o', 'l', 'm'), OUTP, &v, 4);
	SAY("volume (volm): %d %.2f\n", r, v);
	v = 0.30f;
	r = set(dev, F('v', 'm', 'v', 'c'), OUTP, &v, 4);
	usleep(500000);
	v = 0;
	get(dev, F('v', 'm', 'v', 'c'), OUTP, &v, 4);
	SAY("set vmvc 0.30: %d, reads %.2f, notified %d\n", r, v, heard_volume);
	v = 0.60f;
	r = set(dev, F('v', 'o', 'l', 'm'), OUTP, &v, 4);
	usleep(500000);
	v = 0;
	get(dev, F('v', 'm', 'v', 'c'), OUTP, &v, 4);
	SAY("set volm 0.60: %d, vmvc reads %.2f, notified %d\n", r, v, heard_volume);
	mute = 1;
	r = set(dev, F('m', 'u', 't', 'e'), OUTP, &mute, 4);
	usleep(500000);
	mute = 9;
	get(dev, F('m', 'u', 't', 'e'), OUTP, &mute, 4);
	SAY("mute on: %d, reads %u, notified %d\n", r, mute, heard_mute);
	mute = 0;
	set(dev, F('m', 'u', 't', 'e'), OUTP, &mute, 4);
	usleep(500000);
	get(dev, F('m', 'u', 't', 'e'), OUTP, &mute, 4);
	SAY("mute off: reads %u, notified %d\n", mute, heard_mute);
	{
		int before = heard_volume;

		SAY("waiting for a change by another program\n");
		usleep(3000000);
		get(dev, F('v', 'm', 'v', 'c'), OUTP, &v, 4);
		SAY("external: volume %.2f, notified %d\n", v, heard_volume - before);
	}
	return (0);
}
