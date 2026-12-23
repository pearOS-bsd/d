#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <string.h>
int main(int argc, char **argv) {
	char l[256];
	FILE *f = fopen(argv[1], "r");
	while (fgets(l, sizeof l, f)) { l[strcspn(l, "\n")] = 0; CFStringRef e = CFStringCreateWithCString(0, l, kCFStringEncodingUTF8), k = NULL; char b[512] = "";
		OSStatus s = LSCopyKindStringForTypeInfo(kLSUnknownType, kLSUnknownCreator, e, &k); if (!s && k) CFStringGetCString(k, b, sizeof b, kCFStringEncodingUTF8);
		printf("%s\t%s\n", l, b); }
	return 0;
}
