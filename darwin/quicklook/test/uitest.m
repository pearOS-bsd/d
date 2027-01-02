// uitest: drives the Quick Look UI service through Apple's AppKit and QuickLookUI, as a real host does (QLPreviewPanel), and prints what the service answers.
//   uitest [--service NAME] [--shot DIR] [--no-resize] file...
// --service redirects the panel from com.apple.quicklook.QuickLookUIService to another XPC service of the program's own bundle (pearOS' program under a test
// name, so that it can be compared with Apple's on the same Mac); --shot writes a picture of the panel per item with screencapture (macOS).
// For each item: what the service reports to the host (previewLoaded:, updateProperties:, ...), and the answers of the calls made on its proxy.  BSD-2-Clause.
#import <Cocoa/Cocoa.h>
#import <Quartz/Quartz.h>
#import <objc/runtime.h>
#import <objc/message.h>

static NSString *redirect, *shots;
static BOOL noResize;
static BOOL reopened;
static NSMutableSet *hosts;	// the host view controllers that got a previewLoaded:
static id lastHost;

static void say(NSString *fmt, ...) NS_FORMAT_FUNCTION(1, 2);
static void say(NSString *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	NSString *s = [[NSString alloc] initWithFormat:fmt arguments:ap];
	va_end(ap);
	printf("%s\n", s.UTF8String);
	fflush(stdout);
}

// a property dictionary in a stable form: keys sorted, values short
static NSString *describe(NSDictionary *d)
{
	NSMutableArray *a = [NSMutableArray array];
	for (NSString *k in [d.allKeys sortedArrayUsingSelector:@selector(compare:)]) {
		id v = d[k];
		NSString *s = [[v description] stringByReplacingOccurrencesOfString:@"\n" withString:@" "];
		if ([v isKindOfClass:NSURL.class])
			s = [v lastPathComponent];
		else if (![v isKindOfClass:NSValue.class] && ![v isKindOfClass:NSString.class])
			s = NSStringFromClass([v class]);
		[a addObject:[NSString stringWithFormat:@"%@=%@", k, s]];
	}
	return [a componentsJoinedByString:@"; "];
}

static void hook(Class c, SEL sel, id (^make)(IMP))
{
	Method m = class_getInstanceMethod(c, sel);
	if (!m) {
		say(@"no method %@ in %@", NSStringFromSelector(sel), c);
		return;
	}
	IMP old = method_getImplementation(m);
	IMP new = imp_implementationWithBlock(make(old));
	if (!class_addMethod(c, sel, new, method_getTypeEncoding(m)))
		method_setImplementation(m, new);
}

static void install_hooks(void)
{
	Class remote = NSClassFromString(@"QLRemoteViewController");
	SEL connect = NSSelectorFromString(@"connectToUIServiceViewControllerWithServiceName:serviceViewControllerClass:completion:");
	hook(object_getClass(remote), connect, ^id(IMP old) {
		return ^(id self, NSString *name, NSString *cls, id completion) {
			NSString *to = redirect && [name isEqualToString:@"com.apple.quicklook.QuickLookUIService"] ? redirect : name;
			say(@"connect %@ %@", to, cls);
			((void (*)(id, SEL, id, id, id))old)(self, connect, to, cls, completion);
		};
	});
	Class host = NSClassFromString(@"QLUIServiceHostViewController");
	hook(host, NSSelectorFromString(@"previewLoaded:"), ^id(IMP old) {
		return ^(id self, NSDictionary *p) {
			say(@"host previewLoaded: %@", describe(p));
			lastHost = self;
			((void (*)(id, SEL, id))old)(self, NSSelectorFromString(@"previewLoaded:"), p);
		};
	});
	hook(host, NSSelectorFromString(@"updateProperties:"), ^id(IMP old) {
		return ^(id self, NSDictionary *p) {
			say(@"host updateProperties: %@", describe(p));
			((void (*)(id, SEL, id))old)(self, NSSelectorFromString(@"updateProperties:"), p);
		};
	});
	hook(host, NSSelectorFromString(@"remoteDesisted:displayBundle:error:"), ^id(IMP old) {
		return ^(id self, id preview, NSString *bundle, NSError *error) {
			say(@"host remoteDesisted: %@ %@ %ld", bundle, error.domain, (long)error.code);
			((void (*)(id, SEL, id, id, id))old)(self, NSSelectorFromString(@"remoteDesisted:displayBundle:error:"), preview, bundle, error);
		};
	});
	for (NSString *name in @[ @"sizingUpdated", @"previewNeedsPassword", @"serviceDidCancelMarkup" ]) {
		SEL sel = NSSelectorFromString(name);
		hook(host, sel, ^id(IMP old) {
			return ^(id self) {
				say(@"host %@", name);
				((void (*)(id, SEL))old)(self, sel);
			};
		});
	}
}

@interface NSObject (ServiceCalls)
- (void)getRemotePropertiesWithReply:(void (^)(NSDictionary *))reply;
- (void)getRemotePropertiesAtSize:(NSValue *)size forPreviewMode:(NSNumber *)mode updatedPropertiesReply:(void (^)(NSDictionary *))reply;
- (void)setRemoteProperties:(NSDictionary *)p updatedPropertiesReply:(void (^)(NSDictionary *))reply;
- (void)generateThumbnailForPage:(NSInteger)page withMaxSize:(NSValue *)size resultReply:(void (^)(NSData *, NSDictionary *))reply;
- (void)getImageRepresentation:(NSValue *)frame reply:(void (^)(NSData *, NSDictionary *, NSValue *))reply;
@end

@interface Tester : NSResponder <NSApplicationDelegate, QLPreviewPanelDataSource, QLPreviewPanelDelegate>
@property (strong) NSArray<NSURL *> *urls;
@property (strong) NSWindow *window;
@property NSInteger item;
@end

@implementation Tester
- (BOOL)acceptsPreviewPanelControl:(QLPreviewPanel *)panel { return YES; }
- (void)beginPreviewPanelControl:(QLPreviewPanel *)panel { panel.dataSource = self; panel.delegate = self; }
- (void)endPreviewPanelControl:(QLPreviewPanel *)panel {}
- (NSInteger)numberOfPreviewItemsInPreviewPanel:(QLPreviewPanel *)panel { return self.urls.count; }
- (id<QLPreviewItem>)previewPanel:(QLPreviewPanel *)panel previewItemAtIndex:(NSInteger)i { return self.urls[i]; }

- (void)applicationDidFinishLaunching:(NSNotification *)n
{
	self.window = [[NSWindow alloc] initWithContentRect:NSMakeRect(40, 40, 200, 100) styleMask:NSWindowStyleMaskTitled backing:NSBackingStoreBuffered defer:NO];
	self.window.nextResponder = nil;
	[self.window makeKeyAndOrderFront:nil];
	NSApp.nextResponder = self;
	[NSApp activateIgnoringOtherApps:YES];
	[self after:0.5 :^{
		QLPreviewPanel *panel = [QLPreviewPanel sharedPreviewPanel];
		panel.dataSource = self;
		panel.delegate = self;
		[panel makeKeyAndOrderFront:nil];
		[panel updateController];
		panel.dataSource = self;
		[panel reloadData];
		[self show:0];
	}];
}

- (void)after:(double)s :(void (^)(void))b
{
	dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(s * NSEC_PER_SEC)), dispatch_get_main_queue(), b);
}

- (void)show:(NSInteger)i
{
	QLPreviewPanel *panel = [QLPreviewPanel sharedPreviewPanel];
	if (i == (NSInteger)self.urls.count) {
		[panel close];
		[self after:1 :^{ say(@"end"); exit(0); }];
		return;
	}
	say(@"--- item %ld %@", (long)i, self.urls[i].lastPathComponent);
	if (i) {
		lastHost = nil;
		panel.currentPreviewItemIndex = i;
	}
	[self waitThenAsk:i tries:30];
}

// the first start of a service takes seconds: wait for the preview (15 s at most), let it settle, then ask
- (void)waitThenAsk:(NSInteger)i tries:(int)tries
{
	QLPreviewPanel *panel = [QLPreviewPanel sharedPreviewPanel];
	if (!lastHost && tries) {
		[self after:0.5 :^{ [self waitThenAsk:i tries:tries - 1]; }];
		return;
	}
	// no preview: close and open the panel again, once (on pearOS a panel can come up blank)
	if (!lastHost && !reopened) {
		reopened = YES;
		say(@"reopen");
		[panel close];
		[self after:2 :^{
			[panel makeKeyAndOrderFront:nil];
			[panel reloadData];
			[self waitThenAsk:i tries:30];
		}];
		return;
	}
	[self after:3 :^{
		say(@"panel visible=%d index=%ld size=%@", panel.isVisible, (long)panel.currentPreviewItemIndex, NSStringFromSize(panel.frame.size));
		if (shots) {
			NSTask *t = [NSTask launchedTaskWithLaunchPath:@"/usr/sbin/screencapture" arguments:@[ @"-x", @"-o", [NSString stringWithFormat:@"-l%ld", (long)panel.windowNumber],
			    [shots stringByAppendingPathComponent:[NSString stringWithFormat:@"%ld.png", (long)i]] ]];
			[t waitUntilExit];
		}
		[self ask:lastHost];
		[self after:4 :^{ [self show:i + 1]; }];
	}];
}

// calls on the service's view controller, over the host's connection
- (void)ask:(NSViewController *)host
{
	if (!host) {
		say(@"no preview was loaded by the service");
		return;
	}
	id proxy = ((id (*)(id, SEL, id))objc_msgSend)(host, NSSelectorFromString(@"serviceViewControllerProxyWithErrorHandler:"), ^(NSError *e) {
		say(@"proxy error %@ %ld", e.domain, (long)e.code);
	});
	[proxy getRemotePropertiesWithReply:^(NSDictionary *p) { say(@"getRemoteProperties: %@", describe(p)); }];
	[self after:0.5 :^{
		[proxy setRemoteProperties:@{ @"isWindowKey": @YES } updatedPropertiesReply:^(NSDictionary *p) { say(@"setRemoteProperties: %@", describe(p)); }];
	}];
	[self after:1.5 :^{
		[proxy generateThumbnailForPage:0 withMaxSize:[NSValue valueWithSize:NSMakeSize(64, 64)] resultReply:^(NSData *d, NSDictionary *p) {
			say(@"generateThumbnail: data=%d properties=%@", d.length > 0, describe(p));
		}];
	}];
	[self after:2 :^{
		[proxy getImageRepresentation:[NSValue valueWithRect:NSMakeRect(0, 0, 100, 100)] reply:^(NSData *d, NSDictionary *p, NSValue *frame) {
			say(@"getImageRepresentation: data=%d properties=%@ frame=%@", d.length > 0, describe(p), frame);
		}];
	}];
	// last: on some kinds (text, folder) a service ends here, Apple's too
	[self after:2.5 :^{
		if (noResize)
			return;
		[proxy getRemotePropertiesAtSize:[NSValue valueWithSize:NSMakeSize(320, 240)] forPreviewMode:@1 updatedPropertiesReply:^(NSDictionary *p) {
			say(@"getRemotePropertiesAtSize: %@", describe(p));
		}];
	}];
}
@end

int main(int argc, const char **argv)
{
	@autoreleasepool {
		NSMutableArray *urls = [NSMutableArray array];
		for (int i = 1; i < argc; i++) {
			if (!strcmp(argv[i], "--service") && i + 1 < argc)
				redirect = @(argv[++i]);
			else if (!strcmp(argv[i], "--no-resize"))
				noResize = YES;
			else if (!strcmp(argv[i], "--shot") && i + 1 < argc)
				shots = @(argv[++i]);
			else
				[urls addObject:[NSURL fileURLWithPath:@(argv[i])]];
		}
		NSApplication *app = NSApplication.sharedApplication;
		app.activationPolicy = NSApplicationActivationPolicyRegular;
		[[QLPreviewPanel class] description];
		install_hooks();
		Tester *t = [[Tester alloc] init];
		t.urls = urls;
		app.delegate = t;
		[app run];
	}
	return 0;
}
