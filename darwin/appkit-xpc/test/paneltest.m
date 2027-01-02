// A program that uses NSOpenPanel / NSSavePanel with a delegate and logs every call, to compare a panel service with Apple's.
// Build on a Mac: clang -fobjc-arc -framework AppKit paneltest.m -o paneltest
// Run: paneltest open|save [sheet] [accessory] [multi] [disable=<suffix>] [rename] [dir=<path>] ; the log is on stdout.
#import <AppKit/AppKit.h>
#include <dlfcn.h>
#include <objc/objc-exception.h>
#include <execinfo.h>
#include <signal.h>
#include <unistd.h>

/* a trap in the panel code of the program (AppKit) is reported with its function and stack, then it traps again and dies */
static void trapped(int sig, siginfo_t *info, void *context)
{
	void *pc = (void *)((ucontext_t *)context)->uc_mcontext->__ss.__rip, *frames[64];
	Dl_info d = {0};
	dladdr(pc, &d);
	printf("signal %d at %p %s +%ld %s\n", sig, pc, d.dli_sname ? d.dli_sname : "?", (long)((char *)pc - (char *)d.dli_saddr), d.dli_fname ? d.dli_fname : "");
	backtrace_symbols_fd(frames, backtrace(frames, 64), 1);
}

/* every exception raised in the program, with its reason */
static objc_exception_preprocessor before;
static id raised(id exception)
{
	if ([exception isKindOfClass:[NSException class]]) printf("exception %s: %s\n%s\n", [[exception name] UTF8String], [[exception reason] UTF8String], [[[NSThread callStackSymbols] componentsJoinedByString:@"\n"] UTF8String]);
	return before ? before(exception) : exception;
}

@interface T : NSObject <NSApplicationDelegate, NSOpenSavePanelDelegate>
@property NSString *disable;
@property BOOL rename;
@end

@implementation T
- (BOOL)panel:(id)sender shouldEnableURL:(NSURL *)url
{
	BOOL on = !self.disable || ![url.path hasSuffix:self.disable];
	printf("shouldEnableURL %s -> %d\n", url.lastPathComponent.UTF8String, on);
	return on;
}
- (BOOL)panel:(id)sender validateURL:(NSURL *)url error:(NSError **)error
{
	printf("validateURL %s\n", url.lastPathComponent.UTF8String);
	return YES;
}
- (void)panel:(id)sender didChangeToDirectoryURL:(NSURL *)url { printf("didChangeToDirectoryURL %s\n", url.path.UTF8String); }
- (void)panelSelectionDidChange:(id)sender { printf("panelSelectionDidChange %s\n", [[sender URL] lastPathComponent].UTF8String ?: "-"); }
- (void)panel:(id)sender willExpand:(BOOL)expanding { printf("willExpand %d\n", expanding); }
- (NSString *)panel:(id)sender userEnteredFilename:(NSString *)filename confirmed:(BOOL)okFlag
{
	NSString *answer = self.rename ? [[filename stringByDeletingPathExtension] stringByAppendingString:@".renamed"] : filename;
	printf("userEnteredFilename %s confirmed=%d -> %s\n", filename.UTF8String, okFlag, answer.UTF8String);
	return answer;
}
@end

static T *test;

int main(int argc, char **argv)
{
	@autoreleasepool {
		setvbuf(stdout, NULL, _IOLBF, 0);
		before = objc_setExceptionPreprocessor(raised);
		struct sigaction action = { .sa_sigaction = trapped, .sa_flags = SA_SIGINFO | SA_RESETHAND };
		int traps[] = { SIGILL, SIGTRAP, SIGABRT, SIGBUS, SIGSEGV };
		for (int i = 0; i < 5; i++) sigaction(traps[i], &action, NULL);
		BOOL save = argc > 1 && !strcmp(argv[1], "save"), sheet = NO, accessory = NO, multi = NO;
		NSString *dir = nil;
		test = [T new];
		for (int i = 2; i < argc; i++) {
			if (!strcmp(argv[i], "sheet")) sheet = YES;
			else if (!strcmp(argv[i], "accessory")) accessory = YES;
			else if (!strcmp(argv[i], "multi")) multi = YES;
			else if (!strcmp(argv[i], "rename")) test.rename = YES;
			else if (!strncmp(argv[i], "disable=", 8)) test.disable = @(argv[i] + 8);
			else if (!strncmp(argv[i], "dir=", 4)) dir = @(argv[i] + 4);
		}
		NSApplication *app = [NSApplication sharedApplication];
		[app setActivationPolicy:NSApplicationActivationPolicyRegular];
		NSMenu *bar = [NSMenu new];
		NSMenuItem *item = [bar addItemWithTitle:@"app" action:NULL keyEquivalent:@""];
		item.submenu = [NSMenu new];
		[item.submenu addItemWithTitle:@"Quit" action:@selector(terminate:) keyEquivalent:@"q"];
		app.mainMenu = bar;
		dispatch_async(dispatch_get_main_queue(), ^{
			NSSavePanel *panel = save ? [NSSavePanel savePanel] : [NSOpenPanel openPanel];
			printf("panel %s\n", panel ? object_getClassName(panel) : "nil");
			panel.delegate = test;
			panel.message = @"paneltest";
			if (dir) panel.directoryURL = [NSURL fileURLWithPath:dir];
			if (!save) ((NSOpenPanel *)panel).allowsMultipleSelection = multi;
			else panel.nameFieldStringValue = @"paneltest.txt";
			if (accessory) {
				NSButton *b = [NSButton checkboxWithTitle:@"accessory checkbox" target:nil action:NULL];
				b.frame = NSMakeRect(0, 0, 300, 40);
				panel.accessoryView = b;
				if (!save) ((NSOpenPanel *)panel).accessoryViewDisclosed = YES;
			}
			void (^done)(NSModalResponse) = ^(NSModalResponse result) {
				printf("result %ld URL %s\n", (long)result, result ? panel.URL.path.UTF8String : "-");
				if (!save && result) for (NSURL *u in ((NSOpenPanel *)panel).URLs) printf("  URLs %s\n", u.path.UTF8String);
				if (save && result) printf("  name %s\n", panel.nameFieldStringValue.UTF8String);
				[NSApp performSelector:@selector(terminate:) withObject:nil afterDelay:1];
			};
			if (sheet) {
				NSWindow *w = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 900, 560) styleMask:NSWindowStyleMaskTitled backing:NSBackingStoreBuffered defer:NO];
				w.title = @"paneltest";
				[w center];
				[w makeKeyAndOrderFront:nil];
				[panel beginSheetModalForWindow:w completionHandler:done];
			} else {
				[panel beginWithCompletionHandler:done];
			}
			/* where the panel and its parent are, each time it changes (to compare the two services) */
			__block NSString *last = nil;
			[NSTimer scheduledTimerWithTimeInterval:5 repeats:YES block:^(NSTimer *t) {
				NSString *now = [NSString stringWithFormat:@"frame panel %@ visible %d parent %@ expanded %d", NSStringFromRect(panel.frame), panel.visible, NSStringFromRect(panel.sheetParent.frame), panel.expanded];
				if (![now isEqual:last]) printf("%s\n", now.UTF8String);
				last = now;
			}];
			[NSApp activateIgnoringOtherApps:YES];
		});
		[app run];
	}
	return 0;
}
