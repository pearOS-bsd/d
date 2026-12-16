/* SPDX-License-Identifier: BSD-2-Clause
 * Live client for pboard (Apple's or ours): the Pasteboard Manager API of ApplicationServices (HIServices), which runs over CFPasteboard and talks to
 * com.apple.pasteboard.1.  Run the same commands against Apple's daemon and ours and diff the output (live.sh).
 *   pbclient set TEXT      clear the clipboard and put TEXT (public.utf8-plain-text and NSStringPboardType-style com.apple.traditional-mac-plain-text)
 *   pbclient get           print the items, their flavors and the text
 *   pbclient watch N       print the sync flags / item count every second for N seconds (a second process changing the clipboard shows up)
 * Output is deterministic (no ids, no pids) so two runs can be diffed.  Built as a Mach-O without an SDK: build-client.sh. */
typedef void *CFTypeRef; typedef const void *CFStringRef, *CFDataRef, *CFArrayRef; typedef void *PasteboardRef; typedef long OSStatus; typedef long CFIndex;
extern CFStringRef CFStringCreateWithCString(void *, const char *, unsigned);
extern CFDataRef CFDataCreate(void *, const unsigned char *, CFIndex);
extern CFIndex CFDataGetLength(CFDataRef);
extern const unsigned char *CFDataGetBytePtr(CFDataRef);
extern CFIndex CFArrayGetCount(CFArrayRef);
extern const void *CFArrayGetValueAtIndex(CFArrayRef, CFIndex);
extern CFIndex CFStringGetLength(CFStringRef);
extern unsigned char CFStringGetCString(CFStringRef, char *, CFIndex, unsigned);
extern void CFRelease(CFTypeRef);
extern OSStatus PasteboardCreate(CFStringRef, PasteboardRef *);
extern OSStatus PasteboardClear(PasteboardRef);
extern unsigned PasteboardSynchronize(PasteboardRef);
extern OSStatus PasteboardPutItemFlavor(PasteboardRef, void *item, CFStringRef flavor, CFDataRef data, unsigned flags);
extern OSStatus PasteboardGetItemCount(PasteboardRef, unsigned long *);
extern OSStatus PasteboardGetItemIdentifier(PasteboardRef, unsigned long idx, void **id);
extern OSStatus PasteboardCopyItemFlavors(PasteboardRef, void *id, CFArrayRef *);
extern OSStatus PasteboardCopyItemFlavorData(PasteboardRef, void *id, CFStringRef flavor, CFDataRef *);
extern int printf(const char *, ...);
extern int strcmp(const char *, const char *);
extern unsigned long strlen(const char *);
extern int atoi(const char *);
extern unsigned sleep(unsigned);

static CFStringRef S(const char *s) { return CFStringCreateWithCString(0, s, 0x08000100); }

int
main(int argc, char **argv)
{
	PasteboardRef pb = 0;
	OSStatus st = PasteboardCreate(S("com.apple.pasteboard.clipboard"), &pb);

	printf("PasteboardCreate %ld\n", st);
	if (st || !pb) return 1;
	if (argc > 2 && !strcmp(argv[1], "set")) {
		CFDataRef d = CFDataCreate(0, (const unsigned char *)argv[2], (CFIndex)strlen(argv[2]));

		printf("PasteboardClear %ld\n", PasteboardClear(pb));
		printf("Put utf8 %ld\n", PasteboardPutItemFlavor(pb, (void *)1, S("public.utf8-plain-text"), d, 0));
		printf("Put plain %ld\n", PasteboardPutItemFlavor(pb, (void *)1, S("com.apple.traditional-mac-plain-text"), d, 0));
		printf("sync 0x%x\n", PasteboardSynchronize(pb));
	} else if (argc > 1 && !strcmp(argv[1], "get")) {
		unsigned long n = 0, i;

		printf("sync 0x%x\n", PasteboardSynchronize(pb));
		printf("count %ld\n", PasteboardGetItemCount(pb, &n));
		printf("items %lu\n", n);
		for (i = 1; i <= n; i++) {
			void *id = 0;
			CFArrayRef fl = 0;
			CFIndex k;

			PasteboardGetItemIdentifier(pb, i, &id);
			PasteboardCopyItemFlavors(pb, id, &fl);
			for (k = 0; fl && k < CFArrayGetCount(fl); k++) {
				char name[256];
				CFDataRef d = 0;
				CFStringRef f = CFArrayGetValueAtIndex(fl, k);

				CFStringGetCString(f, name, sizeof name, 0x08000100);
				st = PasteboardCopyItemFlavorData(pb, id, f, &d);
				printf("item %lu flavor %s status %ld bytes %ld", i, name, st, d ? (long)CFDataGetLength(d) : -1L);
				if (d && CFDataGetLength(d) < 200) { printf(" text '%.*s'", (int)CFDataGetLength(d), CFDataGetBytePtr(d)); }
				printf("\n");
			}
		}
	} else if (argc > 2 && !strcmp(argv[1], "watch")) {
		int n = atoi(argv[2]);

		while (n-- > 0) { unsigned long c = 0; unsigned f = PasteboardSynchronize(pb); PasteboardGetItemCount(pb, &c); printf("sync 0x%x items %lu\n", f, c); sleep(1); }
	}
	return 0;
}
