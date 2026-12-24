/* datest: the unmount approval of fseventsd.c alone, on a Mac with Apple's diskarbitrationd (the daemon itself cannot take com.apple.FSEvents there).
 * cc -w -o datest datest.c -lz && FSEVENTSD_LOG=1 ./datest & hdiutil attach x.dmg; ./daunmount /Volumes/X   -> "unmount pending /Volumes/X", "unmount ok" */
#define main fseventsd_main
#include "../fseventsd.c"
#undef main
int main(void) { logon = 1; disks_watch(0); return 1; }
