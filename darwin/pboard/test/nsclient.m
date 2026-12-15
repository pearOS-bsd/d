/* SPDX-License-Identifier: BSD-2-Clause
 * NSPasteboard client for the live A/B (live-macos.sh): the AppKit API that applications use, over CFPasteboard, against Apple's pboard or ours.
 *   nsclient set NAME TEXT       declare types, set string + a property list + a URL + raw data on the pasteboard NAME (general, drag, find, font, ruler or any name)
 *   nsclient get NAME            print types, string, plist, URL, data, change count delta (the count itself is random, only whether it changed is printed)
 *   nsclient lazy NAME           an owner that provides data on demand: declares a type, stays 2 s, answers provideDataForType: ; a reader in another process pastes
 * Output is deterministic so two runs can be diffed. */
#import <AppKit/AppKit.h>
@interface Owner : NSObject <NSPasteboardItemDataProvider> @end
@implementation Owner
- (void)pasteboard:(NSPasteboard *)pb item:(NSPasteboardItem *)item provideDataForType:(NSPasteboardType)type {
	[item setString:@"lazy-data" forType:type];
}
@end
static NSPasteboardName nameOf(const char *n) {
	if (!strcmp(n, "general")) return NSPasteboardNameGeneral;
	if (!strcmp(n, "drag")) return NSPasteboardNameDrag;
	if (!strcmp(n, "find")) return NSPasteboardNameFind;
	if (!strcmp(n, "font")) return NSPasteboardNameFont;
	if (!strcmp(n, "ruler")) return NSPasteboardNameRuler;
	return [NSString stringWithUTF8String:n];
}
int main(int argc, char **argv) {
	@autoreleasepool {
		if (argc < 3) return 2;
		NSPasteboard *pb = [NSPasteboard pasteboardWithName:nameOf(argv[2])];
		if (!strcmp(argv[1], "set") && argc > 3) {
			NSInteger c0 = [pb changeCount];
			NSInteger c1 = [pb clearContents];
			printf("clearContents changed %d\n", c1 != c0);
			NSString *t = [NSString stringWithUTF8String:argv[3]];
			printf("setString %d\n", [pb setString:t forType:NSPasteboardTypeString]);
			printf("setPropertyList %d\n", [pb setPropertyList:@{@"a": @1, @"b": @[@"x", @"y"]} forType:@"com.pearos.test.plist"]);
			printf("setData %d\n", [pb setData:[NSData dataWithBytes:"\x00\x01\x02\xff" length:4] forType:@"com.pearos.test.data"]);
			NSURL *u = [NSURL URLWithString:@"https://pearos.xyz/bsd"];
			printf("writeObjects %d\n", [pb writeObjects:@[u]]);
			printf("changed after writes %d\n", [pb changeCount] != c1);
		} else if (!strcmp(argv[1], "get")) {
			printf("types:"); for (NSString *ty in [pb types]) printf(" %s", [ty UTF8String]); printf("\n");
			printf("string: %s\n", [[pb stringForType:NSPasteboardTypeString] UTF8String] ?: "(nil)");
			printf("plist: %s\n", [[[pb propertyListForType:@"com.pearos.test.plist"] description] UTF8String] ?: "(nil)");
			NSData *d = [pb dataForType:@"com.pearos.test.data"]; printf("data: %lu bytes\n", (unsigned long)[d length]);
			NSArray *us = [pb readObjectsForClasses:@[[NSURL class]] options:nil]; printf("urls: %lu %s\n", (unsigned long)[us count], [[[us firstObject] absoluteString] UTF8String] ?: "");
			printf("lazy: %s\n", [[pb stringForType:@"com.pearos.test.lazy"] UTF8String] ?: "(nil)");
			printf("canReadItem string %d\n", [pb canReadItemWithDataConformingToTypes:@[(NSString *)NSPasteboardTypeString]]);
			printf("items %lu\n", (unsigned long)[[pb pasteboardItems] count]);
			printf("availableType %s\n", [[pb availableTypeFromArray:@[@"nonexistent.type", NSPasteboardTypeString]] UTF8String] ?: "(nil)");
		} else if (!strcmp(argv[1], "lazy")) {
			static Owner *o; o = [Owner new];
			NSPasteboardItem *item = [NSPasteboardItem new];
			[item setDataProvider:o forTypes:@[@"com.pearos.test.lazy"]];
			[pb clearContents];
			printf("writeObjects lazy %d\n", [pb writeObjects:@[item]]);
			fflush(stdout);
			[[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:3]];
		}
	}
	return 0;
}
