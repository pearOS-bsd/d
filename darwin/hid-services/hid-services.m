/* SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * hid-services: the server side of com.apple.backboard.hid-services.xpc, service com.apple.windowserver.remote-view-events, for pearOS.
 * On a Mac the window server serves it (SkyLight: CPXRemoteViewEventServer, protocols CPXRemoteViewEventProtocolClientCallsServer / ServerCallsClient): the remote-view
 * machinery of AppKit (NSOpenPanel, NSSavePanel, every view service) connects to it first, and +[NSOpenPanel openPanel] returns nil when it is not there
 * ("Unable to display open panel: your app is missing the User Selected File Read app sandbox entitlement" is what AppKit then says).
 * The BoardServices side is Apple's, exactly as in the window server: the service domain BKSHIDServices comes from this program's Info.plist (key BSServiceDomains, embedded with
 * -sectcreate __TEXT __info_plist, as the window server's own Info.plist has it); the objects that answer are ours (SkyLight's CPXRemoteViewEventServer is tied to the window server's
 * internals and aborts elsewhere).  Built on a Mac, no SDK headers:
 *   cc -arch x86_64 -fobjc-arc -framework Foundation -Wl,-sectcreate,__TEXT,__info_plist,Info.plist -o hid-services hid-services.m
 * hid-services -dump PATTERN... lists protocols and classes by name.
 * State (2026-12-19, pearOS VM): the open panel's process connects to com.apple.windowserver.remote-view-events and logs, as on the Mac, "Got activation reply from server",
 * "Established", "Remote proxy: <CPXRemoteViewEventProtocolClientCallsServer>" (the "invalidated at once" seen earlier was the client process exiting at the end of the test).
 * BKHIDEventDeliveryManager is established too ("Remote proxy: <BKSHIDEventDeliveryManagerServerInterface>"); its target only logs "Dropping message. No method found" (no
 * protocol methods: the BSServiceInterface is made with interfaceWithIdentifier:).  The panel stays nil for other reasons: docs WEBKIT.md section 20.
 * HID_LOG=1 logs on stderr. */
#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#import <objc/message.h>
#import <dlfcn.h>
extern void *os_log_set_hook(uint8_t level, void (^hook)(uint8_t type, void *msg));
extern char *os_log_copy_message_string(void *msg);

static BOOL gLog;
#define L(...) do { if (gLog) fprintf(stderr, "hid-services: %s\n", [[NSString stringWithFormat:__VA_ARGS__] UTF8String]); } while (0)

static id gDefault;

/* The server of the protocol CPXRemoteViewEventProtocolClientCallsServer.  SkyLight's own CPXRemoteViewEventServer / CPXRemoteViewEventManager are tied to the window server's
 * internals (a main-thread block hoist, the HID delivery manager): in another process they abort.  The BoardServices side is Apple's, exactly as in the window server (the domain
 * BKSHIDServices comes from this program's Info.plist, as the window server's Info.plist has it); the object that answers is ours. */
@interface HIDSrv : NSObject
@end
@implementation HIDSrv
- (void)passEventUpstreamToHost:(id)ev fullDispatch:(id)fd reply:(void (^)(id))reply { L(@"passEventUpstreamToHost %@ %@", ev, fd); if (reply) reply(nil); }
- (void)listener:(id)l didReceiveConnection:(id)c withContext:(id)ctx
{
	L(@"connection %@", c);
	static NSMutableArray *conns; if (!conns) conns = [NSMutableArray new]; [conns addObject:c];		/* a connection dies with its last reference */
	void (^b)(id) = ^(id cfg) {
		[cfg performSelector:NSSelectorFromString(@"setInterface:") withObject:[gDefault performSelector:NSSelectorFromString(@"serviceInterface")]];
		[cfg performSelector:NSSelectorFromString(@"setInterfaceTarget:") withObject:self];
		[cfg performSelector:NSSelectorFromString(@"setTargetQueue:") withObject:dispatch_get_main_queue()];
		[cfg performSelector:NSSelectorFromString(@"setInvalidationHandler:") withObject:^(id x) { L(@"connection invalidated %@", x); }];
	};
	[c performSelector:NSSelectorFromString(@"configureConnection:") withObject:b];
	[c performSelector:NSSelectorFromString(@"activate")];
}
@end

static void dumpmethods(Class c, BOOL meta)
{
	unsigned n = 0;
	Method *m = class_copyMethodList(meta ? object_getClass(c) : c, &n);
	for (unsigned i = 0; i < n; i++) printf("    %c%s  %s\n", meta ? '+' : '-', sel_getName(method_getName(m[i])), method_getTypeEncoding(m[i]));
	free(m);
}

/* hid-services -dump PATTERN...: the protocols and classes whose names contain a pattern, with their methods (to learn what a client of the window server's HID services asks) */
static int dump(int argc, char **argv)
{
	dlopen("/System/Library/PrivateFrameworks/BoardServices.framework/BoardServices", RTLD_NOW);
	dlopen("/System/Library/PrivateFrameworks/BackBoardServices.framework/BackBoardServices", RTLD_NOW);
	dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/SkyLight", RTLD_NOW);
	unsigned n = 0;
	Protocol *__unsafe_unretained *ps = objc_copyProtocolList(&n);
	for (unsigned i = 0; i < n; i++) {
		const char *name = protocol_getName(ps[i]);
		BOOL hit = NO; for (int a = 2; a < argc; a++) if (strstr(name, argv[a])) hit = YES;
		if (!hit) continue;
		printf("PROTOCOL %s\n", name);
		for (int req = 1; req >= 0; req--) { unsigned k = 0; struct objc_method_description *d = protocol_copyMethodDescriptionList(ps[i], req, YES, &k); for (unsigned j = 0; j < k; j++) printf("    -%s  %s\n", sel_getName(d[j].name), d[j].types); free(d); }
	}
	free(ps);
	Class *cs = objc_copyClassList(&n);
	for (unsigned i = 0; i < n; i++) {
		const char *name = class_getName(cs[i]);
		BOOL hit = NO; for (int a = 2; a < argc; a++) if (strstr(name, argv[a])) hit = YES;
		if (hit) { printf("CLASS %s : %s\n", name, class_getSuperclass(cs[i]) ? class_getName(class_getSuperclass(cs[i])) : ""); dumpmethods(cs[i], NO); dumpmethods(cs[i], YES); }
	}
	free(cs);
	return 0;
}

/* a target for a protocol: every method is accepted and answers nil / nothing (the clients of the HID services only need their connection to be there) */
@interface HIDGeneric : NSObject { NSArray *_protos; }
- (instancetype)initWithProtocols:(NSArray *)p;
@end
@implementation HIDGeneric
- (instancetype)initWithProtocols:(NSArray *)p { _protos = p; return self; }
- (BOOL)conformsToProtocol:(Protocol *)p { for (id q in _protos) if (protocol_conformsToProtocol((Protocol *)q, p) || (Protocol *)q == p) return YES; return [super conformsToProtocol:p]; }
- (BOOL)respondsToSelector:(SEL)s { return [self methodSignatureForSelector:s] != nil || [super respondsToSelector:s]; }
- (NSMethodSignature *)methodSignatureForSelector:(SEL)s
{
	NSMethodSignature *r = [super methodSignatureForSelector:s];
	if (r) return r;
	for (id q in _protos) for (int req = 1; req >= 0; req--) {
		struct objc_method_description d = protocol_getMethodDescription((Protocol *)q, s, req, YES);
		if (d.name) return [NSMethodSignature signatureWithObjCTypes:d.types];
	}
	return nil;
}
- (void)forwardInvocation:(NSInvocation *)i { L(@"call %s", sel_getName(i.selector)); id nothing = nil; if (i.methodSignature.methodReturnType[0] == '@') [i setReturnValue:&nothing]; }
@end

static id service_interface(NSString *identifier)
{
	/* only the identifier: the protocols of these two services are not made into a BSServiceInterface here (objc_getProtocol's objects fail BoardServices' isKindOfClass: check on pearOS) */
	return ((id (*)(id, SEL, id))objc_msgSend)(NSClassFromString(@"BSServiceInterface"), NSSelectorFromString(@"interfaceWithIdentifier:"), identifier);
}

int main(int argc, char **argv)
{
	if (argc > 2 && !strcmp(argv[1], "-dump")) return dump(argc, argv);
	@autoreleasepool {
		gLog = getenv("HID_LOG") != NULL;
		if (gLog) os_log_set_hook(2, ^(uint8_t t, void *m) { char *x = os_log_copy_message_string(m); if (x) { fprintf(stderr, "oslog[%u]: %s\n", t, x); free(x); } });	/* pearOS has no logd */
		dlopen("/System/Library/PrivateFrameworks/BoardServices.framework/BoardServices", RTLD_NOW);
		dlopen("/System/Library/PrivateFrameworks/BackBoardServices.framework/BackBoardServices", RTLD_NOW);
		dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/SkyLight", RTLD_NOW);
		Class lis = NSClassFromString(@"BSServiceConnectionListener"), cfgc = NSClassFromString(@"BSServiceConnectionListenerConfiguration"), dcc = NSClassFromString(@"CPXRemoteViewEventServerDefaultConfig");
		if (!lis || !cfgc || !dcc) { fprintf(stderr, "hid-services: classes missing (%p %p %p)\n", lis, cfgc, dcc); return 1; }
		gDefault = [[dcc alloc] init];		/* SkyLight's configuration: the domain, the service identifier and the interface, as the window server uses them */
		id dom = [gDefault performSelector:NSSelectorFromString(@"listenerDomain")], svc = [gDefault performSelector:NSSelectorFromString(@"listenerService")];
		L(@"domain %@ service %@", dom, svc);
		{ Protocol *pr = objc_getProtocol("CPXRemoteViewEventProtocolClientCallsServer"); if (pr) class_addProtocol([HIDSrv class], pr); L(@"protocol %p", pr); }
		static HIDSrv *srv; srv = [HIDSrv new];
		id ifaceRVE = [gDefault performSelector:NSSelectorFromString(@"serviceInterface")];
		id ifaceMgr = service_interface(@"BKHIDEventDeliveryManager");
		id ifaceObs = service_interface(@"BKHIDEventDeliveryObserver");
		static NSMutableArray *keep; keep = [NSMutableArray new];
		Protocol *mgrp = objc_getProtocol("BKSHIDEventDeliveryManagerServerInterface"), *obsp = objc_getProtocol("BKSHIDEventObserverServerInterface");
		NSArray *svcs = @[ @[svc, ifaceRVE, srv],
			@[@"BKHIDEventDeliveryManager", ifaceMgr, [[HIDGeneric alloc] initWithProtocols:@[mgrp]]],
			@[@"BKHIDEventDeliveryObserver", ifaceObs, [[HIDGeneric alloc] initWithProtocols:@[obsp]]] ];
		for (NSArray *e in svcs) {
			NSString *nm = e[0]; id iface = e[1], target = e[2];
			id conf = ((id (*)(id, SEL, id, id))objc_msgSend)(cfgc, NSSelectorFromString(@"configurationWithDomain:service:"), dom, nm);
			void (^hand)(id, id) = ^(id l, id c) {
				L(@"connection to %@: %@", nm, c);
				[keep addObject:c];		/* a connection dies with its last reference */
				void (^b)(id) = ^(id cfg) {
					[cfg performSelector:NSSelectorFromString(@"setInterface:") withObject:iface];
					[cfg performSelector:NSSelectorFromString(@"setInterfaceTarget:") withObject:target];
					[cfg performSelector:NSSelectorFromString(@"setTargetQueue:") withObject:dispatch_get_main_queue()];
					[cfg performSelector:NSSelectorFromString(@"setInvalidationHandler:") withObject:^(id x) { L(@"connection to %@ invalidated %@", nm, x); }];
				};
				[c performSelector:NSSelectorFromString(@"configureConnection:") withObject:b];
				[c performSelector:NSSelectorFromString(@"activate")];
			};
			id listener = ((id (*)(id, SEL, id, id))objc_msgSend)(lis, NSSelectorFromString(@"listenerWithConfiguration:handler:"), conf, hand);
			[keep addObject:listener];
			[listener performSelector:NSSelectorFromString(@"activate")];
			L(@"listening for %@", nm);
		}
		fprintf(stderr, "hid-services: serving %s\n", [svc description].UTF8String);
		[[NSRunLoop mainRunLoop] run];
	}
	return 0;
}
