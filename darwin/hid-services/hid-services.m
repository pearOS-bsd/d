/* SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * hid-services: the server side of com.apple.backboard.hid-services.xpc, service com.apple.windowserver.remote-view-events, for pearOS.
 * On a Mac the window server serves it (SkyLight: CPXRemoteViewEventServer, protocols CPXRemoteViewEventProtocolClientCallsServer / ServerCallsClient): the remote-view
 * machinery of AppKit (NSOpenPanel, NSSavePanel, every view service) connects to it first, and +[NSOpenPanel openPanel] returns nil when it is not there
 * ("Unable to display open panel: your app is missing the User Selected File Read app sandbox entitlement" is what AppKit then says).
 * The code of the server is Apple's, in the SkyLight of the cache; this program only gives it its configuration (what the window server's own default configuration
 * gives it: the Mach service, the service identifier, the interface, and a manager per connection) and a run loop.  Built on a Mac, no SDK headers:
 *   cc -arch x86_64 -fobjc-arc -framework Foundation -o hid-services hid-services.m
 * HID_LOG=1 logs on stderr. */
#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#import <objc/message.h>
#import <dlfcn.h>
extern void *os_log_set_hook(uint8_t level, void (^hook)(uint8_t type, void *msg));
extern char *os_log_copy_message_string(void *msg);

static BOOL gLog;
#define L(...) do { if (gLog) fprintf(stderr, "hid-services: %s\n", [[NSString stringWithFormat:__VA_ARGS__] UTF8String]); } while (0)

static id gService;

int main(int argc, char **argv)
{
	@autoreleasepool {
		gLog = getenv("HID_LOG") != NULL;
		if (gLog) os_log_set_hook(2, ^(uint8_t t, void *m) { char *x = os_log_copy_message_string(m); if (x) { fprintf(stderr, "oslog[%u]: %s\n", t, x); free(x); } });	/* pearOS has no logd */
		dlopen("/System/Library/PrivateFrameworks/BoardServices.framework/BoardServices", RTLD_NOW);
		void *bbs = dlopen("/System/Library/PrivateFrameworks/BackBoardServices.framework/BackBoardServices", RTLD_NOW);	/* the service domain BKSHIDServices is described there */
		L(@"BackBoardServices %p %s", bbs, bbs ? "" : dlerror());
		if (gLog) { unsigned n = 0; Class *cs = objc_copyClassList(&n); for (unsigned i = 0; i < n; i++) { const char *c = class_getName(cs[i]); if ((strstr(c, "HIDServices") || strstr(c, "DomainSpec")) && !strstr(c, "NSKVO")) L(@"class %s (%s)", c, class_getName(class_getSuperclass(cs[i]))); } free(cs); }
		dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/SkyLight", RTLD_NOW);
		Class srvc = NSClassFromString(@"CPXRemoteViewEventServer");
		if (!srvc) { fprintf(stderr, "hid-services: CPXRemoteViewEventServer missing\n"); return 1; }
		/* SkyLight's own default configuration (the Mach service, the service identifier, the interface and a manager per connection): the server of the window server is built from it */
		Class dcc = NSClassFromString(@"CPXRemoteViewEventServerDefaultConfig");
		id dcfg = dcc ? [[dcc alloc] init] : nil;
		L(@"default config %@: domain %@ service %@ interface %@", dcfg, [dcfg performSelector:NSSelectorFromString(@"listenerDomain")], [dcfg performSelector:NSSelectorFromString(@"listenerService")], [dcfg performSelector:NSSelectorFromString(@"serviceInterface")]);
		static id server;
		if (getenv("HID_SHARED")) server = [srvc performSelector:NSSelectorFromString(@"sharedInstance")];
		else server = ((id (*)(id, SEL, id))objc_msgSend)([srvc alloc], NSSelectorFromString(@"initWithConfig:"), dcfg);
		L(@"server %@", server);
		gService = @"com.apple.windowserver.remote-view-events";
		fprintf(stderr, "hid-services: serving %s\n", [gService UTF8String]);
		[[NSRunLoop mainRunLoop] run];
	}
	return 0;
}
