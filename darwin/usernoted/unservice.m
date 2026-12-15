/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * usernoted's user notification service for pearOS: the server of UserNotifications.framework (UNUserNotificationCenter) of macOS 26.7.2.
 *
 * Evidence (UserNotifications.framework extracted from the shared cache, class-dump + Ghidra):
 *   - the client (UNUserNotificationServiceConnection -_queue_ensureConnection) makes an NSXPCConnection to the Mach service
 *     "com.apple.usernotifications.listener" when the feature flag UserNotifications/UserNotificationsCoreDesktop is on (it is
 *     FeatureComplete in /System/Library/FeatureFlags/Domain/UserNotifications.plist) and to "com.apple.usernotifications.usernotificationservice"
 *     when it is off; options 0.  Both names are served here.
 *   - remote object interface = +[UNUserNotificationService serverInterface] (protocol UNUserNotificationServerProtocol, 27 selectors),
 *     exported interface = +[UNUserNotificationService clientInterface] (UNUserNotificationClientProtocol, 3 selectors), exported object = the
 *     connection object.  The reply block types are in the protocol's extended type encodings (read from the image, see the protocol below).
 *   - this server exports serverInterface and uses clientInterface as its remote object interface.  The two interfaces are Apple's own objects
 *     (they carry the secure-coding class lists of every argument), taken from the framework when it is loadable; without it ours
 *     (interfaceWithProtocol: of the protocols below, default class lists) is used.
 *
 * What is implemented: authorization (requestAuthorization / settings / requestRemoveAuthorization), add (immediate and time interval
 * trigger), pending, delivered, remove, remove similar, replace content, badges (number, string, count), categories, topics,
 * observers (setObservingUserNotifications, willPresentNotification to the observing client).  Not implemented: calendar / location
 * triggers, push, the store on disk (state is in memory, lost at exit), checking the client's identity (the bundle identifier of a call is
 * trusted), the banner (a delivered notification goes to un_present() which only logs; NotificationCenter.app comes next), Focus,
 * time sensitive / critical rules, summaries.
 */
#import "../common/objc-more.h"
#include "unservice.h"

typedef unsigned long long u64;
extern void *dlopen(const char *path, int mode);
extern int dprintf(int fd, const char *fmt, ...);
extern char *getenv(const char *);
typedef long long dtime_t;
extern u64 dispatch_time(u64 when, dtime_t delta);
extern void dispatch_after(u64 when, dispatch_queue_t q, void (^block)(void));
extern dispatch_queue_t dispatch_queue_create(const char *label, void *attr);
extern void dispatch_sync(dispatch_queue_t q, void (^block)(void));
extern void dispatch_async(dispatch_queue_t q, void (^block)(void));
#define DISPATCH_TIME_NOW 0ull
#define NSEC_PER_SEC 1000000000ll

static int logging;
static void L(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void L(const char *fmt, ...)
{
	__builtin_va_list a;

	if (!logging) return;
	dprintf(2, "usernoted/un: ");
	__builtin_va_start(a, fmt);
	{ extern int vdprintf(int, const char *, __builtin_va_list); vdprintf(2, fmt, a); }
	__builtin_va_end(a);
	dprintf(2, "\n");
}

@interface NSArray (UNMore)
+ (instancetype)arrayWithArray:(NSArray *)a;
- (NSArray *)arrayByAddingObject:(id)o;
@end
@interface NSMutableArray (UNMore)
+ (instancetype)array;
- (void)replaceObjectAtIndex:(NSUInteger)i withObject:(id)o;
@end
@interface NSString (UNMore)
@property (readonly) long long longLongValue;
@end
@interface NSDate (UNMore)
@end
extern SEL NSSelectorFromString(NSString *);
@protocol UNRequestFactory
+ (id)requestWithIdentifier:(NSString *)ident content:(id)content trigger:(id)trigger;
@end
@interface NSMutableSet (UNMore)
- (void)removeObject:(id)o;
@end
@interface NSNumber (UNMore)
+ (NSNumber *)numberWithDouble:(double)v;
@property (readonly) double doubleValue;
@property (readonly) long long integerValue;
@end
@interface NSSet (UNMore)
@property (readonly) NSArray *allObjects;
@end
@interface NSMutableDictionary (UNMore)
+ (instancetype)dictionary;
@end

/* the UserNotifications classes are looked up at run time (the framework is not linked) */
@protocol UNSetters
- (void)setAuthorizationStatus:(long long)v;
- (void)setSoundSetting:(long long)v;
- (void)setBadgeSetting:(long long)v;
- (void)setAlertSetting:(long long)v;
- (void)setNotificationCenterSetting:(long long)v;
- (void)setLockScreenSetting:(long long)v;
- (void)setAlertStyle:(long long)v;
- (void)setShowPreviewsSetting:(long long)v;
- (void)setCriticalAlertSetting:(long long)v;
- (void)setAnnouncementSetting:(long long)v;
- (void)setGroupingSetting:(long long)v;
- (void)setTimeSensitiveSetting:(long long)v;
- (void)setScheduledDeliverySetting:(long long)v;
- (void)setDirectMessagesSetting:(long long)v;
- (void)setSummarizationSetting:(long long)v;
- (void)setPrioritizationSetting:(long long)v;
- (void)setRemoteNotificationsSetting:(long long)v;
- (void)setCarPlaySetting:(long long)v;
@end
@protocol UNRequestLike
- (NSString *)identifier;
- (id)trigger;
- (id)content;
@end
@protocol UNTriggerLike
- (BOOL)repeats;
- (double)timeInterval;
@end
@protocol UNNotificationLike
- (id)request;
@end
@protocol UNContentLike
- (NSString *)threadIdentifier;
@end
@protocol UNFactory
+ (id)notificationWithRequest:(id)request date:(id)date;
+ (id)emptySettings;
+ (NSXPCInterface *)serverInterface;
+ (NSXPCInterface *)clientInterface;
@end

/* UserNotifications.framework's UNUserNotificationServerProtocol / ClientProtocol: selectors and block types as in the framework's
 * extended type encodings (22 required + 5 optional instance methods; 3 client methods). */
@protocol UNUserNotificationServerProtocol <NSObject>
- (void)getNotificationTopicsForBundleIdentifier:(NSString *)bid withCompletionHandler:(void (^)(NSSet *))done;
- (void)addNotificationRequest:(id)request forBundleIdentifier:(NSString *)bid withCompletionHandler:(void (^)(NSError *))done;
- (void)getBadgeNumberForBundleIdentifier:(NSString *)bid withCompletionHandler:(void (^)(NSNumber *))done;
- (void)getDeliveredNotificationsForBundleIdentifier:(NSString *)bid withCompletionHandler:(void (^)(NSArray *))done;
- (void)getNotificationCategoriesForBundleIdentifier:(NSString *)bid withCompletionHandler:(void (^)(NSSet *))done;
- (void)getNotificationSettingsForBundleIdentifier:(NSString *)bid withCompletionHandler:(void (^)(id))done;
- (void)getNotificationSettingsForTopicsWithBundleIdentifier:(NSString *)bid withCompletionHandler:(void (^)(NSDictionary *))done;
- (void)getPendingNotificationRequestsForBundleIdentifier:(NSString *)bid withCompletionHandler:(void (^)(NSArray *))done;
- (void)removeAllDeliveredNotificationsForBundleIdentifier:(NSString *)bid completionHandler:(void (^)(BOOL, NSError *))done;
- (void)removeAllPendingNotificationRequestsForBundleIdentifier:(NSString *)bid completionHandler:(void (^)(BOOL, NSError *))done;
- (void)removeDeliveredNotificationsWithIdentifiers:(NSArray *)ids forBundleIdentifier:(NSString *)bid completionHandler:(void (^)(BOOL, NSError *))done;
- (void)removePendingNotificationRequestsWithIdentifiers:(NSArray *)ids forBundleIdentifier:(NSString *)bid completionHandler:(void (^)(BOOL, NSError *))done;
- (void)removeSimilarNotificationRequests:(NSArray *)requests forBundleIdentifier:(NSString *)bid completionHandler:(void (^)(BOOL, NSError *))done;
- (void)replaceContentForRequestWithIdentifier:(NSString *)ident bundleIdentifier:(NSString *)bid replacementContent:(id)content completionHandler:(void (^)(NSError *))done;
- (void)requestAuthorizationWithOptions:(unsigned long long)options forBundleIdentifier:(NSString *)bid completionHandler:(void (^)(BOOL, NSError *))done;
- (void)setBadgeCount:(NSNumber *)count forBundleIdentifier:(NSString *)bid withCompletionHandler:(void (^)(NSError *))done;
- (void)setBadgeNumber:(NSNumber *)number forBundleIdentifier:(NSString *)bid withCompletionHandler:(void (^)(NSError *))done;
- (void)setBadgeString:(NSString *)string forBundleIdentifier:(NSString *)bid withCompletionHandler:(void (^)(NSError *))done;
- (void)setNotificationCategories:(NSSet *)categories forBundleIdentifier:(NSString *)bid;
- (void)setNotificationRequests:(NSArray *)requests forBundleIdentifier:(NSString *)bid;
- (void)setNotificationTopics:(NSSet *)topics forBundleIdentifier:(NSString *)bid withCompletionHandler:(void (^)(NSError *))done;
- (void)setObservingUserNotifications:(BOOL)observing forBundleIdentifier:(NSString *)bid;
@optional
- (void)invalidateBundleIdentifier:(NSString *)bid;
- (void)isAccessToNotificationCenterAllowedForServiceExtensionWithIdentifier:(NSString *)ident completionHandler:(void (^)(BOOL, NSError *))done;
- (void)requestRemoveAuthorizationForBundleIdentifier:(NSString *)bid completionHandler:(void (^)(BOOL, NSError *))done;
- (void)setConnectionDetails:(id)details;
- (void)setNotificationRequests:(NSArray *)requests forBundleIdentifier:(NSString *)bid completionHandler:(void (^)(NSError *))done;
@end
@protocol UNUserNotificationClientProtocol <NSObject>
- (void)didReceiveDeviceToken:(NSData *)token forBundleIdentifier:(NSString *)bid;
- (void)didReceiveNotificationResponse:(id)response forBundleIdentifier:(NSString *)bid withCompletionHandler:(void (^)(void))done;
- (void)willPresentNotification:(id)notification forBundleIdentifier:(NSString *)bid withCompletionHandler:(void (^)(unsigned long long))done;
@end

/* One client connection. */
@interface UNConn : NSObject { @public NSXPCConnection *conn; }
@end
@implementation UNConn
@end

/* Per application state. */
@interface UNApp : NSObject {
@public
	long long auth;                       /* UNAuthorizationStatus: 0 not determined, 1 denied, 2 authorized */
	NSMutableArray *pending;              /* UNNotificationRequest */
	NSMutableArray *delivered;            /* UNNotification */
	NSString *badgeString;
	NSSet *categories, *topics;
	NSMutableArray *observers;            /* UNConn of clients that called setObservingUserNotifications:YES */
	u64 gen;                              /* cancels the timers of a removed request */
}
@end
@implementation UNApp
- (instancetype)init
{
	self = [super init];
	pending = [NSMutableArray array]; delivered = [NSMutableArray array]; observers = [NSMutableArray array];
	categories = [NSSet set]; topics = [NSSet set];
	return self;
}
@end

/* Called for every notification that is delivered (banner / list entry).  NotificationCenter.app will take it from here. */
static void un_present(NSString *bid, id notification)
{
	L("present for %s: %s", bid.UTF8String, [[(id<UNNotificationLike>)notification request] description].UTF8String);
}

static id UNClass(const char *n)
{
	extern id objc_getClass(const char *);
	return objc_getClass(n);
}

@interface UNService : NSObject <UNUserNotificationServerProtocol, NSXPCListenerDelegate> {
	NSMutableDictionary *_apps;
	NSMutableArray *_conns;
	dispatch_queue_t _q, _dq;   /* _q guards the state; _dq delivers (deliver: takes _q itself) */
	BOOL _autoGrant;
}
@end
@interface UNService (Start)
- (void)startListeners;
@end

@implementation UNService
- (instancetype)init
{
	self = [super init];
	_apps = [NSMutableDictionary dictionary];
	_conns = [NSMutableArray array];
	_q = dispatch_queue_create("org.pearos.usernoted.unservice", 0);
	_dq = dispatch_queue_create("org.pearos.usernoted.unservice.deliver", 0);
	/* Apple asks the user (a system dialog in the Dock's name for the application); pearOS has no such dialog yet: a request is granted
	 * unless USERNOTED_UN_DENY is set (decision, not measured on the Mac). */
	_autoGrant = !getenv("USERNOTED_UN_DENY");
	return self;
}
- (UNApp *)app:(NSString *)bid
{
	UNApp *a = [_apps objectForKey:bid];

	if (!a) { a = [UNApp new]; [_apps setObject:a forKey:bid]; }
	return a;
}

/* ---- connections ---- */
- (BOOL)listener:(NSXPCListener *)l shouldAcceptNewConnection:(NSXPCConnection *)c
{
	UNConn *uc = [UNConn new];
	Class uns = (Class)UNClass("UNUserNotificationService");
	NSXPCInterface *srv = uns ? [(id<UNFactory>)uns serverInterface] : nil;
	NSXPCInterface *cli = uns ? [(id<UNFactory>)uns clientInterface] : nil;
	__weak UNService *me = self;

	if (!srv) srv = [NSXPCInterface interfaceWithProtocol:@protocol(UNUserNotificationServerProtocol)];
	if (!cli) cli = [NSXPCInterface interfaceWithProtocol:@protocol(UNUserNotificationClientProtocol)];
	uc->conn = c;
	c.exportedInterface = srv;
	c.exportedObject = self;
	c.remoteObjectInterface = cli;
	c.invalidationHandler = ^{ [me dropConn:uc]; };
	c.interruptionHandler = ^{ [me dropConn:uc]; };
	dispatch_sync(_q, ^{ [_conns addObject:uc]; });
	L("connection from pid %d", c.processIdentifier);
	[c resume];
	return YES;
}
- (void)dropConn:(UNConn *)uc
{
	dispatch_sync(_q, ^{
		NSUInteger i;
		[_conns removeObject:uc];
		for (id k in [_apps allKeys]) {
			UNApp *a = [_apps objectForKey:k];
			for (i = 0; i < a->observers.count; i++) if ([a->observers objectAtIndex:i] == uc) { [a->observers removeObjectAtIndex:i]; break; }
		}
	});
}
- (UNConn *)me
{
	NSXPCConnection *c = [NSXPCConnection currentConnection];
	for (UNConn *u in _conns) if (u->conn == c) return u;
	return nil;
}

/* ---- authorization and settings ---- */
- (void)requestAuthorizationWithOptions:(unsigned long long)options forBundleIdentifier:(NSString *)bid completionHandler:(void (^)(BOOL, NSError *))done
{
	__block BOOL granted = NO;
	dispatch_sync(_q, ^{
		UNApp *a = [self app:bid];
		if (a->auth == 0) a->auth = _autoGrant ? 2 : 1;
		granted = a->auth == 2;
	});
	L("requestAuthorization %s options %llu -> %d", bid.UTF8String, options, granted);
	done(granted, nil);
}
- (void)requestRemoveAuthorizationForBundleIdentifier:(NSString *)bid completionHandler:(void (^)(BOOL, NSError *))done
{
	dispatch_sync(_q, ^{ [self app:bid]->auth = 0; });
	done(YES, nil);
}
- (void)getNotificationSettingsForBundleIdentifier:(NSString *)bid withCompletionHandler:(void (^)(id))done
{
	__block long long auth = 0;
	id s = [(id<UNFactory>)UNClass("UNMutableNotificationSettings") emptySettings];
	long long on;
	dispatch_sync(_q, ^{ auth = [self app:bid]->auth; });
	on = auth == 2 ? 2 : 0;           /* enabled when authorized, otherwise not supported (unmeasured) */
	if (s) {
		id<UNSetters> m = s;
		[m setAuthorizationStatus:auth];
		[m setSoundSetting:on]; [m setBadgeSetting:on]; [m setAlertSetting:on];
		[m setNotificationCenterSetting:on]; [m setLockScreenSetting:on];
		[m setAlertStyle:on ? 1 : 0];     /* banner */
		[m setShowPreviewsSetting:0];     /* always */
		[m setCriticalAlertSetting:on]; [m setTimeSensitiveSetting:on]; [m setScheduledDeliverySetting:on];
		[m setAnnouncementSetting:0]; [m setGroupingSetting:on]; [m setDirectMessagesSetting:on];
		[m setSummarizationSetting:on]; [m setPrioritizationSetting:on]; [m setRemoteNotificationsSetting:0]; [m setCarPlaySetting:0];
	}
	done(s);
}
- (void)getNotificationSettingsForTopicsWithBundleIdentifier:(NSString *)bid withCompletionHandler:(void (^)(NSDictionary *))done { done([NSDictionary dictionary]); }
- (void)isAccessToNotificationCenterAllowedForServiceExtensionWithIdentifier:(NSString *)ident completionHandler:(void (^)(BOOL, NSError *))done { done(YES, nil); }
- (void)setConnectionDetails:(id)details { }
- (void)invalidateBundleIdentifier:(NSString *)bid { }

/* ---- adding and delivering ---- */
- (void)deliver:(id)request bundle:(NSString *)bid
{
	id n = [(id<UNFactory>)UNClass("UNNotification") notificationWithRequest:request date:[NSDate date]];
	NSString *rid = [(id<UNRequestLike>)request identifier];
	__block UNConn *obs = nil;

	if (!n) return;
	dispatch_sync(_q, ^{
		UNApp *a = [self app:bid];
		NSUInteger i;
		for (i = 0; i < a->delivered.count; i++)       /* same identifier replaces */
			if ([[[(id<UNNotificationLike>)[a->delivered objectAtIndex:i] request] identifier] isEqualToString:rid]) { [a->delivered removeObjectAtIndex:i]; break; }
		[a->delivered addObject:n];
		if (a->observers.count) obs = [a->observers objectAtIndex:0];
	});
	if (obs) {
		/* an application that observes is asked how to present it (UNNotificationPresentationOptions); only noted here */
		[[obs->conn remoteObjectProxy] willPresentNotification:n forBundleIdentifier:bid withCompletionHandler:^(unsigned long long opts) {
			L("willPresent %s -> options %llu", bid.UTF8String, opts);
		}];
	}
	un_present(bid, n);
}
- (void)addNotificationRequest:(id)request forBundleIdentifier:(NSString *)bid withCompletionHandler:(void (^)(NSError *))done
{
	id<UNRequestLike> r = request;
	id trig = [r trigger];
	__block long long auth = 0;
	NSString *rid = [r identifier];

	dispatch_sync(_q, ^{ auth = [self app:bid]->auth; });
	if (auth != 2) {
		/* the UNErrorDomain code UNErrorCodeNotificationsNotAllowed = 1 is what the framework reports for an application that may not post */
		done([NSError errorWithDomain:@"UNErrorDomain" code:1 userInfo:nil]);
		return;
	}
	L("add %s for %s trigger %s", rid.UTF8String, bid.UTF8String, trig ? class_getName(object_getClass(trig)) : "none");
	if (trig && [trig respondsToSelector:@selector(timeInterval)]) {
		double iv = [(id<UNTriggerLike>)trig timeInterval];
		__block u64 g = 0;
		dispatch_sync(_q, ^{
			UNApp *a = [self app:bid];
			NSUInteger i;
			for (i = 0; i < a->pending.count; i++)
				if ([[(id<UNRequestLike>)[a->pending objectAtIndex:i] identifier] isEqualToString:rid]) { [a->pending removeObjectAtIndex:i]; break; }
			[a->pending addObject:request];
			g = ++a->gen;
		});
		dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (dtime_t)(iv * NSEC_PER_SEC)), _q, ^{
			UNApp *a = [self app:bid];
			NSUInteger i;
			for (i = 0; i < a->pending.count; i++) {
				id p = [a->pending objectAtIndex:i];
				if ([[(id<UNRequestLike>)p identifier] isEqualToString:rid]) {
					[a->pending removeObjectAtIndex:i];
					(void)g;
					dispatch_async(_dq, ^{ [self deliver:p bundle:bid]; });
					break;
				}
			}
		});
	} else if (trig) {
		/* calendar / location / push triggers: kept pending, never fired (not implemented) */
		dispatch_sync(_q, ^{ [[self app:bid]->pending addObject:request]; });
	} else {
		[self deliver:request bundle:bid];
	}
	done(nil);
}
- (void)setNotificationRequests:(NSArray *)requests forBundleIdentifier:(NSString *)bid { dispatch_sync(_q, ^{ UNApp *a = [self app:bid]; a->pending = [NSMutableArray arrayWithArray:requests]; }); }
- (void)setNotificationRequests:(NSArray *)requests forBundleIdentifier:(NSString *)bid completionHandler:(void (^)(NSError *))done { [self setNotificationRequests:requests forBundleIdentifier:bid]; done(nil); }

/* ---- lists and removal ---- */
- (void)getPendingNotificationRequestsForBundleIdentifier:(NSString *)bid withCompletionHandler:(void (^)(NSArray *))done
{
	__block NSArray *r = nil;
	dispatch_sync(_q, ^{ r = [NSArray arrayWithArray:[self app:bid]->pending]; });
	done(r);
}
- (void)getDeliveredNotificationsForBundleIdentifier:(NSString *)bid withCompletionHandler:(void (^)(NSArray *))done
{
	__block NSArray *r = nil;
	dispatch_sync(_q, ^{ r = [NSArray arrayWithArray:[self app:bid]->delivered]; });
	done(r);
}
- (void)removeIds:(NSArray *)ids from:(NSMutableArray *)list delivered:(BOOL)del
{
	NSUInteger i;
	for (i = list.count; i > 0; i--) {
		id e = [list objectAtIndex:i - 1];
		NSString *eid = del ? [[(id<UNNotificationLike>)e request] identifier] : [(id<UNRequestLike>)e identifier];
		if (!ids || [ids containsObject:eid]) [list removeObjectAtIndex:i - 1];
	}
}
- (void)removeAllDeliveredNotificationsForBundleIdentifier:(NSString *)bid completionHandler:(void (^)(BOOL, NSError *))done
{ dispatch_sync(_q, ^{ [self removeIds:nil from:[self app:bid]->delivered delivered:YES]; }); done(YES, nil); }
- (void)removeAllPendingNotificationRequestsForBundleIdentifier:(NSString *)bid completionHandler:(void (^)(BOOL, NSError *))done
{ dispatch_sync(_q, ^{ [self removeIds:nil from:[self app:bid]->pending delivered:NO]; }); done(YES, nil); }
- (void)removeDeliveredNotificationsWithIdentifiers:(NSArray *)ids forBundleIdentifier:(NSString *)bid completionHandler:(void (^)(BOOL, NSError *))done
{ dispatch_sync(_q, ^{ [self removeIds:ids from:[self app:bid]->delivered delivered:YES]; }); done(YES, nil); }
- (void)removePendingNotificationRequestsWithIdentifiers:(NSArray *)ids forBundleIdentifier:(NSString *)bid completionHandler:(void (^)(BOOL, NSError *))done
{ dispatch_sync(_q, ^{ [self removeIds:ids from:[self app:bid]->pending delivered:NO]; }); done(YES, nil); }
- (void)removeSimilarNotificationRequests:(NSArray *)requests forBundleIdentifier:(NSString *)bid completionHandler:(void (^)(BOOL, NSError *))done
{
	NSMutableArray *ids = [NSMutableArray array];
	for (id r in requests) [ids addObject:[(id<UNRequestLike>)r identifier]];
	dispatch_sync(_q, ^{ UNApp *a = [self app:bid]; [self removeIds:ids from:a->pending delivered:NO]; [self removeIds:ids from:a->delivered delivered:YES]; });
	done(YES, nil);
}
- (void)replaceContentForRequestWithIdentifier:(NSString *)ident bundleIdentifier:(NSString *)bid replacementContent:(id)content completionHandler:(void (^)(NSError *))done
{
	/* the identifier must be a delivered notification; the new content replaces the old one (UNNotificationRequest is immutable: a new one) */
	__block BOOL found = NO;
	dispatch_sync(_q, ^{
		UNApp *a = [self app:bid];
		NSUInteger i;
		for (i = 0; i < a->delivered.count; i++) {
			id n = [a->delivered objectAtIndex:i];
			id old = [(id<UNNotificationLike>)n request];
			if ([[(id<UNRequestLike>)old identifier] isEqualToString:ident]) {
				id nr = [(id<UNRequestFactory>)UNClass("UNNotificationRequest") requestWithIdentifier:ident content:content trigger:[(id<UNRequestLike>)old trigger]];
				id nn = nr ? [(id<UNFactory>)UNClass("UNNotification") notificationWithRequest:nr date:[NSDate date]] : nil;
				if (nn) { [a->delivered replaceObjectAtIndex:i withObject:nn]; found = YES; }
				break;
			}
		}
	});
	done(found ? nil : [NSError errorWithDomain:@"UNErrorDomain" code:1 userInfo:nil]);
}

/* ---- badges ---- */
- (void)getBadgeNumberForBundleIdentifier:(NSString *)bid withCompletionHandler:(void (^)(NSNumber *))done
{
	__block NSString *s = nil;
	dispatch_sync(_q, ^{ s = [self app:bid]->badgeString; });
	done(s ? [NSNumber numberWithLongLong:[s longLongValue]] : nil);
}
- (void)setBadgeNumber:(NSNumber *)n forBundleIdentifier:(NSString *)bid withCompletionHandler:(void (^)(NSError *))done
{
	dispatch_sync(_q, ^{ [self app:bid]->badgeString = n && n.longLongValue ? [NSString stringWithFormat:@"%lld", n.longLongValue] : nil; });
	done(nil);
}
- (void)setBadgeCount:(NSNumber *)n forBundleIdentifier:(NSString *)bid withCompletionHandler:(void (^)(NSError *))done { [self setBadgeNumber:n forBundleIdentifier:bid withCompletionHandler:done]; }
- (void)setBadgeString:(NSString *)s forBundleIdentifier:(NSString *)bid withCompletionHandler:(void (^)(NSError *))done
{
	dispatch_sync(_q, ^{ [self app:bid]->badgeString = s.length ? s : nil; });
	done(nil);
}

/* ---- categories, topics, observers ---- */
- (void)getNotificationCategoriesForBundleIdentifier:(NSString *)bid withCompletionHandler:(void (^)(NSSet *))done
{ __block NSSet *s = nil; dispatch_sync(_q, ^{ s = [self app:bid]->categories; }); done(s); }
- (void)setNotificationCategories:(NSSet *)c forBundleIdentifier:(NSString *)bid { dispatch_sync(_q, ^{ [self app:bid]->categories = c ? c : [NSSet set]; }); }
- (void)getNotificationTopicsForBundleIdentifier:(NSString *)bid withCompletionHandler:(void (^)(NSSet *))done
{ __block NSSet *s = nil; dispatch_sync(_q, ^{ s = [self app:bid]->topics; }); done(s); }
- (void)setNotificationTopics:(NSSet *)t forBundleIdentifier:(NSString *)bid withCompletionHandler:(void (^)(NSError *))done
{ dispatch_sync(_q, ^{ [self app:bid]->topics = t ? t : [NSSet set]; }); done(nil); }
- (void)setObservingUserNotifications:(BOOL)observing forBundleIdentifier:(NSString *)bid
{
	UNConn *u = [self me];
	if (!u) return;
	dispatch_sync(_q, ^{
		UNApp *a = [self app:bid];
		NSUInteger i;
		for (i = 0; i < a->observers.count; i++) if ([a->observers objectAtIndex:i] == u) { [a->observers removeObjectAtIndex:i]; break; }
		if (observing) [a->observers addObject:u];
	});
	L("observing %s: %d", bid.UTF8String, observing);
}

/* state for tests */
- (NSDictionary *)stateOf:(NSString *)bid
{
	__block NSDictionary *d = nil;
	dispatch_sync(_q, ^{
		UNApp *a = [self app:bid];
		d = [NSDictionary dictionaryWithObject:[NSNumber numberWithLongLong:a->auth] forKey:@"auth"];
	});
	return d;
}
@end

static UNService *g_service;
static NSXPCListener *g_l1, *g_l2;

void un_service_start(void)
{
	logging = getenv("USERNOTED_LOG") != 0;
	dlopen("/System/Library/Frameworks/UserNotifications.framework/Versions/A/UserNotifications", RTLD_NOW);
	g_service = [UNService new];
	[g_service startListeners];
}
@implementation UNService (Start)
- (void)startListeners
{
	/* the two names the client chooses between (see the head of this file) */
	g_l1 = [[NSXPCListener alloc] initWithMachServiceName:@"com.apple.usernotifications.listener"];
	g_l2 = [[NSXPCListener alloc] initWithMachServiceName:@"com.apple.usernotifications.usernotificationservice"];
	g_l1.delegate = self; g_l2.delegate = self;
	[g_l1 resume]; [g_l2 resume];
	L("serving both service names");
}
@end

/* Test entry: the same service behind an anonymous listener of the calling process (no launchd, no Mach name).  Returns the listener. */
NSXPCListener *un_service_test_listener(void)
{
	NSXPCListener *l;
	extern id objc_getClass(const char *);
	logging = getenv("USERNOTED_LOG") != 0;
	dlopen("/System/Library/Frameworks/UserNotifications.framework/Versions/A/UserNotifications", RTLD_NOW);
	g_service = [UNService new];
	l = [(id)objc_getClass("NSXPCListener") performSelector:NSSelectorFromString(@"anonymousListener")]; /* class method, no argument */
	l.delegate = g_service;
	[l resume];
	return l;
}
