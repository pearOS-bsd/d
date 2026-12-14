/* bsreplay NAME...: decodes each record of records.h with Apple's CGEventCreateFromData, prints what Apple reads from it and hands it to the handler of bezelservices; then the volume
 * and mute of the default output.  Needs coreaudiod; no window server.  (test/run.sh) */
#include "mac.h"
#include "records.h"

extern CFTypeRef CFDataCreate(CFTypeRef, const unsigned char *, long);
extern CGEventRef CGEventCreateFromData(CFTypeRef, CFTypeRef);
extern int printf(const char *, ...);
extern unsigned int sleep(unsigned int);
extern int memcmp(const void *, const void *, unsigned long);
extern unsigned long strlen(const char *);

static void
level(const char *after)
{
	AudioObjectPropertyAddress a = { FOURCC('d', 'O', 'u', 't'), FOURCC('g', 'l', 'o', 'b'), 0 };
	u32 dev = 0, size = 4, muted = 0;
	float v = -1;

	(void)AudioObjectGetPropertyData(1, &a, 0, 0, &size, &dev);
	a.scope = FOURCC('o', 'u', 't', 'p');
	a.selector = FOURCC('v', 'm', 'v', 'c');
	size = 4;
	(void)AudioObjectGetPropertyData(dev, &a, 0, 0, &size, &v);
	a.selector = FOURCC('m', 'u', 't', 'e');
	size = 4;
	(void)AudioObjectGetPropertyData(dev, &a, 0, 0, &size, &muted);
	printf("%s: volume %d/1000 mute %u\n", after, (int)(v * 1000.0f + 0.5f), muted);
}

int
main(int argc, char **argv)
{
	unsigned long i;
	int k;

	level("start");
	for (k = 1; k < argc; k++) {
		for (i = 0; i < sizeof(records) / sizeof(records[0]); i++)
			if (strlen(argv[k]) == strlen(records[i].name) && memcmp(argv[k], records[i].name, strlen(argv[k])) == 0)
				break;
		if (i == sizeof(records) / sizeof(records[0]))
			return (2);
		CGEventRef e = CGEventCreateFromData(0, CFDataCreate(0, records[i].data, (long)records[i].len));
		if (e == 0) {
			printf("%s: not an event to CoreGraphics\n", argv[k]);
			return (1);
		}
		printf("%s: type %u subtype %lld data1 0x%llx flags 0x%llx\n", argv[k], CGEventGetType(e), CGEventGetIntegerValueField(e, 0x53), CGEventGetIntegerValueField(e, 0x95), CGEventGetFlags(e));
		bs_handle_event(e);
		level(argv[k]);
	}
	(void)sleep(3);		/* the feedback sound plays after the call returns */
	return (0);
}
