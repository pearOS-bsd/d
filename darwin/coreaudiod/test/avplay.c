/* avplay: plays a sound file with AVAudioPlayer of the Mac's AVFAudio (what NSSound and many programs use): avplay FILE [seconds].  BSD-2-Clause. */
#include "hal.h"

extern void *dlopen(const char *path, int mode);
extern void *objc_getClass(const char *name);
extern void *sel_registerName(const char *name);
extern void objc_msgSend(void);
extern void *objc_autoreleasePoolPush(void);
extern unsigned long strlen(const char *s);
extern const void *CFURLCreateFromFileSystemRepresentation(const void *alloc, const unsigned char *path, long len, unsigned char is_directory);

int
main(int argc, char **argv)
{
	void *(*msg)(void *, void *) = (void *(*)(void *, void *))objc_msgSend;
	void *(*msg2)(void *, void *, const void *, void *) = (void *(*)(void *, void *, const void *, void *))objc_msgSend;
	void *player;
	const void *url;

	if (argc < 2)
		return (2);
	objc_autoreleasePoolPush();
	if (!dlopen("/System/Library/Frameworks/AVFAudio.framework/Versions/A/AVFAudio", 2)) {
		SAY("no AVFAudio\n");
		return (1);
	}
	url = CFURLCreateFromFileSystemRepresentation(0, (const unsigned char *)argv[1], (long)strlen(argv[1]), 0);
	player = msg2(msg(objc_getClass("AVAudioPlayer"), sel_registerName("alloc")), sel_registerName("initWithContentsOfURL:error:"), url, 0);
	SAY("player: %d\n", player != 0);
	if (!player)
		return (1);
	SAY("play: %d\n", (int)(long)msg(player, sel_registerName("play")) & 1);
	usleep((u32)(argc > 2 ? atoi(argv[2]) : 3) * 1000000);
	SAY("playing still: %d\n", (int)(long)msg(player, sel_registerName("isPlaying")) & 1);
	return (0);
}
