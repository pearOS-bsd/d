/* SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * The server of com.apple.usernotifications.listener for pearOS: what UserNotifications.framework (UNUserNotificationCenter) talks to.
 * NSXPC, the five selectors of Apple's usernoted, observed on macOS 26.7.2 (research: docs/development/USERNOTED-OBSERVED.md,
 * mediaremote-traces/apple-usernotifications-listener.log), and the classes with Apple's names and coder keys:
 *   UNNotificationRequest, UNNotificationContent, UNNotification.
 * The delivered list is kept in Apple's db2 store (../../bsd/usernoted/WSUNStore.m, the same file Notification Center reads).
 * Objective-C with no SDK (../common/objc-min.h), Foundation of the Mac at run time.
 *
 * Not done (see README): triggers (a request with a trigger is delivered at once), sound/icon/attachments/communicationContext/attributedBody/
 * filterCriteria (not decoded), the caller's identity (the bundle id is the argument; Apple's server takes it from the audit token), the banner path.
 */
#ifdef UN_NATIVE
#import <Foundation/Foundation.h>     /* a build with the SDK (the macOS CI job); otherwise the declarations of compat/ */
#else
#import "compat/Foundation/Foundation.h"
#endif
#import "../../bsd/usernoted/WSUNStore.h"

static int logging;
#define L(...) do { if (logging) NSLog(@"usernotificationsd: " __VA_ARGS__); } while (0)

/* ---- the classes (names and coder keys as Apple's UserNotifications.framework) ---- */

/* the keys of UNNotificationContent by kind of value; all are encoded, a nil object is encoded as nil (as observed) */
static const char *const kObj[] = { "contentType", "accessoryImageName", "badge", "body", "categoryIdentifier", "date", "defaultActionTitle", "defaultActionURL",
	"defaultActionBundleIdentifier", "expirationDate", "header", "footer", "launchImageName", "peopleIdentifiers", "subtitle", "threadIdentifier", "title",
	"topicIdentifiers", "summaryArgument", "targetContentIdentifier", "userInfo", "speechLanguage", 0 };
static const char *const kBool[] = { "shouldHideDate", "shouldHideTime", "shouldIgnoreDoNotDisturb", "shouldIgnoreDowntime", "shouldAuthenticateDefaultAction",
	"shouldBackgroundDefaultAction", "shouldPreventNotificationDismissalAfterDefaultAction", "shouldShowSubordinateIcon", "shouldSuppressDefaultAction",
	"shouldSuppressScreenLightUp", "shouldSuppressSyncDismissalWhenRemoved", "shouldUseRequestIdentifierForDismissalSync", "shouldPreemptPresentedNotification",
	"shouldDisplayActionsInline", "screenCaptureProhibited", 0 };
static const char *const kInt[] = { "realertCount", "summaryArgumentCount", "interruptionLevel", 0 };
/* keys the client sends that we do not decode (their classes are not ours); they are encoded as nil, relevanceScore as 0 */
static const char *const kSkip[] = { "communicationContext", "attachments", "attributedBody", "icon", "sound", "filterCriteria", 0 };

static NSString *S(const char *s) { return [NSString stringWithUTF8String: s]; }

@interface UNNotificationContent : NSObject <NSSecureCoding>
{ @public NSMutableDictionary *_v; double _relevance; }
@end
@implementation UNNotificationContent
+ (BOOL)supportsSecureCoding { return YES; }
- (instancetype)init { if ((self = [super init])) _v = [NSMutableDictionary dictionary]; return self; }
- (instancetype)initWithCoder:(NSCoder *)c
{
	if (!(self = [self init])) return nil;
	NSSet *ok = [NSSet setWithObjects: [NSString class], [NSNumber class], [NSData class], [NSDate class], [NSURL class], [NSArray class], [NSDictionary class], [NSSet class], nil];
	for (int i = 0; kObj[i]; i++) { NSString *k = S(kObj[i]); id o = nil; @try { o = [(NSCoder *)c decodeObjectOfClasses: ok forKey: k]; } @catch (id e) { L("%s: not decoded", kObj[i]); } if (o) [_v setObject: o forKey: k]; }
	for (int i = 0; kBool[i]; i++) [_v setObject: [NSNumber numberWithBool: [(NSCoder *)c decodeBoolForKey: S(kBool[i])]] forKey: S(kBool[i])];
	for (int i = 0; kInt[i]; i++) [_v setObject: [NSNumber numberWithInteger: [(NSCoder *)c decodeIntegerForKey: S(kInt[i])]] forKey: S(kInt[i])];
	_relevance = [(NSCoder *)c decodeDoubleForKey: @"relevanceScore"];
	return self;
}
- (void)encodeWithCoder:(NSCoder *)c
{
	for (int i = 0; kObj[i]; i++) [c encodeObject: [_v objectForKey: S(kObj[i])] forKey: S(kObj[i])];
	for (int i = 0; kSkip[i]; i++) [c encodeObject: nil forKey: S(kSkip[i])];
	for (int i = 0; kBool[i]; i++) [(NSCoder *)c encodeBool: [[_v objectForKey: S(kBool[i])] boolValue] forKey: S(kBool[i])];
	for (int i = 0; kInt[i]; i++) [(NSCoder *)c encodeInteger: [[_v objectForKey: S(kInt[i])] integerValue] forKey: S(kInt[i])];
	[(NSCoder *)c encodeDouble: _relevance forKey: @"relevanceScore"];
}
@end

@interface UNNotificationRequest : NSObject <NSSecureCoding>
{ @public NSString *_identifier, *_sourceIdentifier; UNNotificationContent *_content; NSArray *_intents; NSInteger _destinations; }
@end
@implementation UNNotificationRequest
+ (BOOL)supportsSecureCoding { return YES; }
- (instancetype)initWithCoder:(NSCoder *)c
{
	if (!(self = [super init])) return nil;
	_identifier = [c decodeObjectOfClass: [NSString class] forKey: @"identifier"];
	_content = [c decodeObjectOfClass: [UNNotificationContent class] forKey: @"content"];
	/* "trigger": not decoded (the classes of the triggers were not observed) */
	_destinations = [(NSCoder *)c decodeIntegerForKey: @"destinations"];
	_sourceIdentifier = [c decodeObjectOfClass: [NSString class] forKey: @"sourceIdentifier"];
	_intents = [(NSCoder *)c decodeObjectOfClasses: [NSSet setWithObjects: [NSArray class], [NSString class], nil] forKey: @"intentIdentifiers"];
	return self;
}
- (void)encodeWithCoder:(NSCoder *)c
{
	[c encodeObject: _identifier forKey: @"identifier"]; [c encodeObject: _content forKey: @"content"]; [c encodeObject: nil forKey: @"trigger"];
	[(NSCoder *)c encodeInteger: _destinations forKey: @"destinations"]; [c encodeObject: _sourceIdentifier forKey: @"sourceIdentifier"]; [c encodeObject: _intents forKey: @"intentIdentifiers"];
}
@end

@interface UNNotification : NSObject <NSSecureCoding>
{ @public NSDate *_date; UNNotificationRequest *_request; }
@end
@implementation UNNotification
+ (BOOL)supportsSecureCoding { return YES; }
- (instancetype)initWithCoder:(NSCoder *)c { if ((self = [super init])) { _date = [c decodeObjectOfClass: [NSDate class] forKey: @"date"]; _request = [c decodeObjectOfClass: [UNNotificationRequest class] forKey: @"request"]; } return self; }
- (void)encodeWithCoder:(NSCoder *)c { [c encodeObject: _date forKey: @"date"]; [c encodeObject: _request forKey: @"request"]; }
@end

/* ---- the protocols: Apple's selectors and type encodings ---- */
@protocol UNUserNotificationServer <NSObject>
- (void)setObservingUserNotifications:(BOOL)observing forBundleIdentifier:(NSString *)bundle;
- (void)requestAuthorizationWithOptions:(NSUInteger)options forBundleIdentifier:(NSString *)bundle completionHandler:(void (^)(BOOL granted, NSError *error))reply;
- (void)addNotificationRequest:(UNNotificationRequest *)request forBundleIdentifier:(NSString *)bundle withCompletionHandler:(void (^)(NSError *error))reply;
- (void)getDeliveredNotificationsForBundleIdentifier:(NSString *)bundle withCompletionHandler:(void (^)(NSArray *delivered))reply;
- (void)removeAllDeliveredNotificationsForBundleIdentifier:(NSString *)bundle completionHandler:(void (^)(BOOL ok, NSError *error))reply;
@end
@protocol UNUserNotificationClient <NSObject>
- (void)willPresentNotification:(UNNotification *)notification forBundleIdentifier:(NSString *)bundle withCompletionHandler:(void (^)(NSUInteger options))reply;
@end

/* ---- the service ---- */
@interface UNSession : NSObject
{ @public NSXPCConnection *conn; NSString *bundle; BOOL observing; }
@end
@implementation UNSession @end

@interface UNService : NSObject <NSXPCListenerDelegate, UNUserNotificationServer>
{ WSUNStore *_store; NSString *_dir; NSMutableDictionary *_auth, *_extras; NSMutableArray *_sessions; }
- (instancetype)initWithDirectory:(NSString *)dir;
@end
@implementation UNService
- (instancetype)initWithDirectory:(NSString *)dir
{
	if (!(self = [super init])) return nil; _dir = dir; _store = [[WSUNStore alloc] initWithDirectory: dir]; if (!_store) return nil; _sessions = [NSMutableArray array];
	NSDictionary *a = [NSDictionary dictionaryWithContentsOfFile: [dir stringByAppendingPathComponent: @"authorisations.plist"]]; _auth = a ? [a mutableCopy] : [NSMutableDictionary dictionary];
	/* what Apple's record keeps for thread, category and userInfo was not observed: kept beside the store (our file, invisible to readers of the store) */
	NSDictionary *x = [NSDictionary dictionaryWithContentsOfFile: [dir stringByAppendingPathComponent: @"extras.plist"]]; _extras = x ? [x mutableCopy] : [NSMutableDictionary dictionary];
	return self;
}
- (void)_saveExtras { [_extras writeToFile: [_dir stringByAppendingPathComponent: @"extras.plist"] atomically: YES]; }
- (BOOL)listener:(NSXPCListener *)l shouldAcceptNewConnection:(NSXPCConnection *)c
{
	NSXPCInterface *srv = [NSXPCInterface interfaceWithProtocol: @protocol(UNUserNotificationServer)];
	[srv setClasses: [NSSet setWithObjects: [UNNotificationRequest class], nil] forSelector: @selector(addNotificationRequest:forBundleIdentifier:withCompletionHandler:) argumentIndex: 0 ofReply: NO];
	NSXPCInterface *cli = [NSXPCInterface interfaceWithProtocol: @protocol(UNUserNotificationClient)];
	UNSession *s = [UNSession new]; s->conn = c; @synchronized (self) { [_sessions addObject: s]; }
	__weak UNService *me = self; __weak UNSession *ws = s; void (^drop)(void) = ^{ UNService *m = me; UNSession *k = ws; if (m && k) @synchronized (m) { [m->_sessions removeObject: k]; } };
	c.exportedInterface = srv; c.exportedObject = self; c.remoteObjectInterface = cli; c.invalidationHandler = drop; c.interruptionHandler = drop; [c resume];
	L("connection from pid %d", c.processIdentifier); return YES;
}
- (UNSession *)_me { NSXPCConnection *c = [NSXPCConnection currentConnection]; @synchronized (self) { for (UNSession *s in _sessions) if (s->conn == c) return s; } return nil; }
/* the applications of the system and of this project need no question (the Mac does not ask for its own either); the others are authorised when they ask, unless USERNOTIFICATIONSD_AUTH=deny */
- (NSInteger)_status:(NSString *)b { NSNumber *s = [_auth objectForKey: b]; if (s) return [s integerValue]; return ([b hasPrefix: @"com.apple."] || [b hasPrefix: @"org.pearos."] || [b hasPrefix: @"org.wsbsd."]) ? 2 : 0; }
- (NSError *)_notAllowed { return [NSError errorWithDomain: @"UNErrorDomain" code: 1 userInfo: [NSDictionary dictionaryWithObject: @"Notifications are not allowed for this application" forKey: @"NSLocalizedDescription"]]; }
- (void)setObservingUserNotifications:(BOOL)observing forBundleIdentifier:(NSString *)b { UNSession *s = [self _me]; if (s) { s->bundle = b; s->observing = observing; L("%s observing=%d", b.UTF8String, observing); } }
- (void)requestAuthorizationWithOptions:(NSUInteger)o forBundleIdentifier:(NSString *)b completionHandler:(void (^)(BOOL, NSError *))reply
{
	NSInteger st; @synchronized (self) {
		st = [self _status: b];
		if (st == 0) { st = (getenv("USERNOTIFICATIONSD_AUTH") && !strcmp(getenv("USERNOTIFICATIONSD_AUTH"), "deny")) ? 1 : 2; [_auth setObject: [NSNumber numberWithInteger: st] forKey: b]; [_auth writeToFile: [_dir stringByAppendingPathComponent: @"authorisations.plist"] atomically: YES]; }
	}
	if (reply) reply(st == 2, nil);
}
- (void)addNotificationRequest:(UNNotificationRequest *)r forBundleIdentifier:(NSString *)b withCompletionHandler:(void (^)(NSError *))reply
{
	if (!r || !r->_identifier || !b) { if (reply) reply([NSError errorWithDomain: @"UNErrorDomain" code: 100 userInfo: nil]); return; }
	if ([self _status: b] != 2) { if (reply) reply([self _notAllowed]); return; }
	if (reply) reply(nil);
	NSDictionary *cv = r->_content ? r->_content->_v : nil;
	NSMutableDictionary *n = [NSMutableDictionary dictionary]; [n setObject: b forKey: @"bundle"]; [n setObject: r->_identifier forKey: @"id"];
	id t = [cv objectForKey: @"title"], st = [cv objectForKey: @"subtitle"], bo = [cv objectForKey: @"body"];
	if (t) [n setObject: t forKey: @"title"]; if (st) [n setObject: st forKey: @"subtitle"]; if (bo) [n setObject: bo forKey: @"body"]; [n setObject: [NSDate date] forKey: @"date"];
	/* the application in the foreground decides how it is shown (willPresent), as with Apple's server; a silent one gets the default (alert) after 2 s */
	UNSession *app = nil; @synchronized (self) { for (UNSession *s in _sessions) if (s->observing && [s->bundle isEqualToString: b]) app = s; }
	NSMutableDictionary *ex = [NSMutableDictionary dictionary]; for (NSString *k in @[ @"threadIdentifier", @"categoryIdentifier", @"userInfo" ]) if ([cv objectForKey: k]) [ex setObject: [cv objectForKey: k] forKey: k];
	void (^finish)(NSUInteger) = ^(NSUInteger options) { if (options & (4 | 8)) { [self->_store add: n]; @synchronized (self) { [self->_extras setObject: ex forKey: [NSString stringWithFormat: @"%@|%@", b, r->_identifier]]; [self _saveExtras]; } L("delivered %s/%s", b.UTF8String, ((NSString *)n[@"id"]).UTF8String); } };
	if (!app) { finish(4); return; }
	UNNotification *un = [UNNotification new]; un->_date = n[@"date"]; un->_request = r;
	__block int done = 0; NSLock *lk = [NSLock new]; void (^once)(NSUInteger) = ^(NSUInteger o) { [lk lock]; int first = !done; done = 1; [lk unlock]; if (first) finish(o); };
	[[app->conn remoteObjectProxyWithErrorHandler: ^(NSError *e) { once(4); }] willPresentNotification: un forBundleIdentifier: b withCompletionHandler: ^(NSUInteger o) { once(o); }];
	dispatch_after(dispatch_time(0, 2000000000LL), dispatch_get_global_queue(0, 0), ^{ once(4); });
}
- (void)getDeliveredNotificationsForBundleIdentifier:(NSString *)b withCompletionHandler:(void (^)(NSArray *))reply
{
	NSMutableArray *out = [NSMutableArray array];
	for (NSDictionary *n in [_store delivered]) {
		if (![[n objectForKey: @"bundle"] isEqualToString: b]) continue;
		UNNotificationContent *c = [UNNotificationContent new];
		for (NSString *k in @[ @"title", @"subtitle", @"body" ]) [c->_v setObject: [n objectForKey: k] ?: @"" forKey: k];
		[c->_v setObject: @"UNNotificationContentTypeDefault" forKey: @"contentType"]; [c->_v setObject: @"" forKey: @"categoryIdentifier"]; [c->_v setObject: @"" forKey: @"threadIdentifier"]; [c->_v setObject: [NSDictionary dictionary] forKey: @"userInfo"];
		[c->_v setObject: @"" forKey: @"summaryArgument"]; [c->_v setObject: @"" forKey: @"header"]; [c->_v setObject: @"" forKey: @"footer"]; [c->_v setObject: @"" forKey: @"launchImageName"];
		NSDictionary *ex; @synchronized (self) { ex = [_extras objectForKey: [NSString stringWithFormat: @"%@|%@", b, [n objectForKey: @"id"]]]; }
		for (NSString *k in [ex allKeys]) [c->_v setObject: [ex objectForKey: k] forKey: k];
		[c->_v setObject: [NSArray array] forKey: @"peopleIdentifiers"]; [c->_v setObject: [NSSet set] forKey: @"topicIdentifiers"];
		[c->_v setObject: [NSNumber numberWithInteger: 1] forKey: @"interruptionLevel"];
		UNNotificationRequest *r = [UNNotificationRequest new]; r->_identifier = [n objectForKey: @"id"]; r->_content = c; r->_sourceIdentifier = b; r->_destinations = 15; r->_intents = [NSArray array];
		UNNotification *un = [UNNotification new]; un->_date = [n objectForKey: @"date"]; un->_request = r; [out addObject: un];
	}
	if (reply) reply(out);
}
- (void)removeAllDeliveredNotificationsForBundleIdentifier:(NSString *)b completionHandler:(void (^)(BOOL, NSError *))reply { [_store removeAllOfBundle: b]; @synchronized (self) { for (NSString *k in [_extras allKeys]) if ([k hasPrefix: [b stringByAppendingString: @"|"]]) [_extras removeObjectForKey: k]; [self _saveExtras]; } if (reply) reply(YES, nil); }
@end

int main(int argc, char **argv)
{
	@autoreleasepool {
		const char *name = argc > 1 ? argv[1] : "com.apple.usernotifications.listener";
		const char *dir = argc > 2 ? argv[2] : 0; logging = getenv("USERNOTIFICATIONSD_LOG") != 0;
		NSString *d = dir ? S(dir) : [S(getenv("HOME") ?: "/tmp") stringByAppendingPathComponent: @"Library/Group Containers/group.com.apple.usernoted"];
		UNService *s = [[UNService alloc] initWithDirectory: d]; if (!s) { dprintf(2, "usernotificationsd: cannot open the store in %s\n", d.UTF8String); return 1; }
		NSXPCListener *l = [[NSXPCListener alloc] initWithMachServiceName: S(name)]; l.delegate = s; [l resume];
		L("serving %s, store %s", name, d.UTF8String);
		[[NSRunLoop currentRunLoop] run];
	}
	return 0;
}
