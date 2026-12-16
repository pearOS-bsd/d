/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * unwire: Apple's own client of the user notification service (UNUserNotificationServiceConnection of the Mac's UserNotifications.framework,
 * the class behind UNUserNotificationCenter) talking to our service (unservice.m) through an anonymous NSXPC listener of this process.
 * No launchd, no Mach name, no running stack touched.  Prints canonical lines; test/expected.txt is what it must print.
 *   unwire              run against ours
 * Needs the Mac's Foundation and UserNotifications.framework (cache disk).
 */
#import "../../common/objc-more.h"

typedef unsigned long long u64;
typedef struct dispatch_semaphore_s *dsem;
extern dsem dispatch_semaphore_create(long v);
extern long dispatch_semaphore_wait(dsem s, u64 t);
extern long dispatch_semaphore_signal(dsem s);
extern u64 dispatch_time(u64 when, long long delta);
extern void *dlopen(const char *path, int mode);
extern id objc_getClass(const char *);
extern int dprintf(int, const char *, ...);
extern SEL NSSelectorFromString(NSString *);
NSXPCListener *un_service_test_listener(void);

@protocol UTClient
+ (id)sharedInstance;
- (void)setConnection:(id)c;
- (void)requestAuthorizationWithOptions:(u64)o forBundleIdentifier:(NSString *)b completionHandler:(void (^)(BOOL, NSError *))d;
- (void)getNotificationSettingsForBundleIdentifier:(NSString *)b withCompletionHandler:(void (^)(id))d;
- (void)addNotificationRequest:(id)r forBundleIdentifier:(NSString *)b withCompletionHandler:(void (^)(NSError *))d;
- (void)getPendingNotificationRequestsForBundleIdentifier:(NSString *)b withCompletionHandler:(void (^)(NSArray *))d;
- (void)getDeliveredNotificationsForBundleIdentifier:(NSString *)b withCompletionHandler:(void (^)(NSArray *))d;
- (void)removeDeliveredNotificationsWithIdentifiers:(NSArray *)i forBundleIdentifier:(NSString *)b completionHandler:(void (^)(BOOL, NSError *))d;
- (void)removePendingNotificationRequestsWithIdentifiers:(NSArray *)i forBundleIdentifier:(NSString *)b completionHandler:(void (^)(BOOL, NSError *))d;
- (void)removeAllDeliveredNotificationsForBundleIdentifier:(NSString *)b completionHandler:(void (^)(BOOL, NSError *))d;
- (void)setBadgeString:(NSString *)s forBundleIdentifier:(NSString *)b withCompletionHandler:(void (^)(NSError *))d;
- (void)setBadgeNumber:(NSNumber *)s forBundleIdentifier:(NSString *)b withCompletionHandler:(void (^)(NSError *))d;
- (void)getBadgeNumberForBundleIdentifier:(NSString *)b withCompletionHandler:(void (^)(NSNumber *))d;
- (void)setNotificationCategories:(NSSet *)c forBundleIdentifier:(NSString *)b;
- (void)getNotificationCategoriesForBundleIdentifier:(NSString *)b withCompletionHandler:(void (^)(NSSet *))d;
- (void)setObservingUserNotifications:(BOOL)o forBundleIdentifier:(NSString *)b;
@end
@protocol UTMake
+ (id)new;
+ (id)requestWithIdentifier:(NSString *)i content:(id)c trigger:(id)t;
+ (id)triggerWithTimeInterval:(double)t repeats:(BOOL)r;
+ (NSXPCInterface *)serverInterface;
+ (NSXPCInterface *)clientInterface;
- (void)setTitle:(NSString *)t;
- (void)setBody:(NSString *)t;
- (void)setThreadIdentifier:(NSString *)t;
@end
@protocol UTSettings
- (long long)authorizationStatus; - (long long)alertSetting; - (long long)badgeSetting; - (long long)soundSetting; - (long long)alertStyle;
@end
@protocol UTReq
- (NSString *)identifier; - (id)content; - (id)trigger; - (id)request;
@end
@protocol UTContent
- (NSString *)title; - (NSString *)body;
@end
@interface NSXPCConnection (UT)
- (instancetype)initWithListenerEndpoint:(id)ep;
@end
@interface NSObject (UT)
- (id)endpoint;
@end

static int fails;
static dsem S;
#define WAIT() do { if (dispatch_semaphore_wait(S, dispatch_time(0, 5000000000ll))) { dprintf(1, "TIMEOUT line %d\n", __LINE__); fails++; } } while (0)
#define OUT(...) dprintf(1, __VA_ARGS__)
static const char *E(NSError *e) { return e ? [[e description] UTF8String] : "nil"; }
static void SORT(NSArray *a, NSString **out) { (void)a; (void)out; }

int main(void)
{
	@autoreleasepool {
		NSString *bid = @"org.pearos.test.app";
		id<UTClient> cl;
		Class mkc, reqc, trigc, svcc;
		NSXPCListener *l;
		NSXPCConnection *c;
		__block id settings = nil;

		dlopen("/System/Library/Frameworks/UserNotifications.framework/Versions/A/UserNotifications", 2);
		cl = (id<UTClient>)[(id)objc_getClass("UNUserNotificationServiceConnection") performSelector:NSSelectorFromString(@"sharedInstance")];
		mkc = (Class)objc_getClass("UNMutableNotificationContent");
		reqc = (Class)objc_getClass("UNNotificationRequest");
		trigc = (Class)objc_getClass("UNTimeIntervalNotificationTrigger");
		svcc = (Class)objc_getClass("UNUserNotificationService");
		if (!cl || !mkc || !reqc || !trigc || !svcc) { OUT("UserNotifications.framework not loadable\n"); return 2; }
		S = dispatch_semaphore_create(0);
		l = un_service_test_listener();
		c = [[NSXPCConnection alloc] initWithListenerEndpoint:[(id)l endpoint]];
		c.remoteObjectInterface = [(id<UTMake>)svcc serverInterface];
		c.exportedInterface = [(id<UTMake>)svcc clientInterface];
		c.exportedObject = cl;
		[c resume];
		[cl setConnection:c];

		[cl getNotificationSettingsForBundleIdentifier:bid withCompletionHandler:^(id s) { settings = s; dispatch_semaphore_signal(S); }]; WAIT();
		{ id<UTSettings> s = settings; OUT("settings before: class %s auth %lld alert %lld badge %lld sound %lld style %lld\n", settings ? class_getName(object_getClass(settings)) : "nil", s.authorizationStatus, s.alertSetting, s.badgeSetting, s.soundSetting, s.alertStyle); }
		[cl requestAuthorizationWithOptions:7 forBundleIdentifier:bid completionHandler:^(BOOL g, NSError *e) { OUT("authorization: granted %d error %s\n", g, E(e)); dispatch_semaphore_signal(S); }]; WAIT();
		[cl getNotificationSettingsForBundleIdentifier:bid withCompletionHandler:^(id s) { settings = s; dispatch_semaphore_signal(S); }]; WAIT();
		{ id<UTSettings> s = settings; OUT("settings after: auth %lld alert %lld badge %lld sound %lld style %lld\n", s.authorizationStatus, s.alertSetting, s.badgeSetting, s.soundSetting, s.alertStyle); }

		/* an application that is not authorized may not post */
		{
			id<UTMake> cnt = [mkc new]; id r;
			[cnt setTitle:@"t0"];
			r = [(id<UTMake>)reqc requestWithIdentifier:@"r0" content:cnt trigger:nil];
			[cl addNotificationRequest:r forBundleIdentifier:@"org.pearos.test.other" withCompletionHandler:^(NSError *e) { OUT("add unauthorized: error %s\n", E(e)); dispatch_semaphore_signal(S); }]; WAIT();
		}
		/* immediate */
		{
			id<UTMake> cnt = [mkc new]; id r;
			[cnt setTitle:@"Hello"]; [cnt setBody:@"world"];
			r = [(id<UTMake>)reqc requestWithIdentifier:@"now" content:cnt trigger:nil];
			[cl addNotificationRequest:r forBundleIdentifier:bid withCompletionHandler:^(NSError *e) { OUT("add now: error %s\n", E(e)); dispatch_semaphore_signal(S); }]; WAIT();
		}
		[cl getDeliveredNotificationsForBundleIdentifier:bid withCompletionHandler:^(NSArray *a) {
			id<UTReq> n = a.count ? [a objectAtIndex:0] : nil; id<UTReq> r = [n request]; id<UTContent> ct = [r content];
			OUT("delivered: %lu first id %s title %s body %s\n", (unsigned long)a.count, [[r identifier] UTF8String], [[ct title] UTF8String], [[ct body] UTF8String]);
			dispatch_semaphore_signal(S); }]; WAIT();
		/* time interval trigger: pending first, delivered after the interval */
		{
			id<UTMake> cnt = [mkc new]; id r, t;
			[cnt setTitle:@"Later"];
			t = [(id<UTMake>)trigc triggerWithTimeInterval:1.0 repeats:NO];
			r = [(id<UTMake>)reqc requestWithIdentifier:@"later" content:cnt trigger:t];
			[cl addNotificationRequest:r forBundleIdentifier:bid withCompletionHandler:^(NSError *e) { OUT("add later: error %s\n", E(e)); dispatch_semaphore_signal(S); }]; WAIT();
		}
		[cl getPendingNotificationRequestsForBundleIdentifier:bid withCompletionHandler:^(NSArray *a) { OUT("pending: %lu\n", (unsigned long)a.count); dispatch_semaphore_signal(S); }]; WAIT();
		{ extern int usleep(unsigned); usleep(1500000); }
		[cl getPendingNotificationRequestsForBundleIdentifier:bid withCompletionHandler:^(NSArray *a) { OUT("pending after 1.5 s: %lu\n", (unsigned long)a.count); dispatch_semaphore_signal(S); }]; WAIT();
		[cl getDeliveredNotificationsForBundleIdentifier:bid withCompletionHandler:^(NSArray *a) { OUT("delivered after 1.5 s: %lu\n", (unsigned long)a.count); dispatch_semaphore_signal(S); }]; WAIT();
		[cl removeDeliveredNotificationsWithIdentifiers:[NSArray arrayWithObject:@"now"] forBundleIdentifier:bid completionHandler:^(BOOL ok, NSError *e) { OUT("remove delivered now: %d %s\n", ok, E(e)); dispatch_semaphore_signal(S); }]; WAIT();
		[cl getDeliveredNotificationsForBundleIdentifier:bid withCompletionHandler:^(NSArray *a) { OUT("delivered: %lu\n", (unsigned long)a.count); dispatch_semaphore_signal(S); }]; WAIT();
		[cl removeAllDeliveredNotificationsForBundleIdentifier:bid completionHandler:^(BOOL ok, NSError *e) { OUT("remove all delivered: %d %s\n", ok, E(e)); dispatch_semaphore_signal(S); }]; WAIT();
		/* badges */
		[cl setBadgeString:@"7" forBundleIdentifier:bid withCompletionHandler:^(NSError *e) { OUT("badge string 7: %s\n", E(e)); dispatch_semaphore_signal(S); }]; WAIT();
		[cl getBadgeNumberForBundleIdentifier:bid withCompletionHandler:^(NSNumber *n) { OUT("badge number: %lld\n", n ? n.longLongValue : -1); dispatch_semaphore_signal(S); }]; WAIT();
		[cl setBadgeNumber:[NSNumber numberWithLongLong:0] forBundleIdentifier:bid withCompletionHandler:^(NSError *e) { OUT("badge 0: %s\n", E(e)); dispatch_semaphore_signal(S); }]; WAIT();
		[cl getBadgeNumberForBundleIdentifier:bid withCompletionHandler:^(NSNumber *n) { OUT("badge number: %lld\n", n ? n.longLongValue : -1); dispatch_semaphore_signal(S); }]; WAIT();
		[cl setNotificationCategories:[NSSet set] forBundleIdentifier:bid];
		[cl getNotificationCategoriesForBundleIdentifier:bid withCompletionHandler:^(NSSet *s) { OUT("categories: %lu\n", (unsigned long)s.count); dispatch_semaphore_signal(S); }]; WAIT();
		OUT(fails ? "FAIL %d\n" : "done\n", fails);
	}
	return fails != 0;
}
