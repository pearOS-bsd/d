/* The consent prompt, asked with Apple's libTCC (TCC.framework), as a program that records asks: build on a Mac (test/prompt-build.sh), run the same binary there and on
 * pearOS.  prompt [SERVICE]: prints "granted 0|1".  BSD-2-Clause. */
#include <CoreFoundation/CoreFoundation.h>
#include <dispatch/dispatch.h>
#include <stdio.h>
#include <stdlib.h>

extern void TCCAccessRequest(CFStringRef service, CFDictionaryRef options, void (^handler)(Boolean granted));

int
main(int argc, char **argv)
{
	CFStringRef service = CFStringCreateWithCString(0, argc > 1 ? argv[1] : "kTCCServiceMicrophone", kCFStringEncodingUTF8);

	TCCAccessRequest(service, NULL, ^(Boolean granted) { printf("granted %d\n", granted); fflush(stdout); exit(0); });
	dispatch_main();
}
