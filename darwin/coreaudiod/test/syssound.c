/* syssound: plays a sound file with the system sound services, as NSBeep and the alerts of a Mac program do (AudioServicesPlaySystemSound): syssound FILE [seconds].  BSD-2-Clause. */
#include "hal.h"

typedef const void *CFURLRef;
extern CFURLRef CFURLCreateFromFileSystemRepresentation(const void *alloc, const unsigned char *path, long len, unsigned char is_directory);
extern OSStatus AudioServicesCreateSystemSoundID(CFURLRef url, u32 *id);
extern void AudioServicesPlaySystemSound(u32 id);
extern OSStatus AudioServicesDisposeSystemSoundID(u32 id);
extern unsigned long strlen(const char *s);

int
main(int argc, char **argv)
{
	CFURLRef url;
	u32 id = 0;
	OSStatus r;

	if (argc < 2)
		return (2);
	url = CFURLCreateFromFileSystemRepresentation(0, (const unsigned char *)argv[1], (long)strlen(argv[1]), 0);
	r = AudioServicesCreateSystemSoundID(url, &id);
	SAY("create system sound: %d, id %u\n", r, id);
	if (r)
		return (1);
	AudioServicesPlaySystemSound(id);
	usleep((u32)(argc > 2 ? atoi(argv[2]) : 3) * 1000000);
	AudioServicesDisposeSystemSoundID(id);
	SAY("played\n");
	return (0);
}
