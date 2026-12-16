/* SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 * Test client: the same program runs against Apple's usernoted and against usernotificationsd (UN_REDIRECT, rd.dylib); the output of both is diffed.
 * It is a tool with an embedded Info.plist (CFBundleIdentifier) so that UNUserNotificationCenter works without an application bundle.
 * Output lines have no times or paths; argv[1] = the identifier of the notification; a second argument keeps it in the list. */
#import <Foundation/Foundation.h>
#import <UserNotifications/UserNotifications.h>
#import <unistd.h>

@interface D : NSObject <UNUserNotificationCenterDelegate> @end
@implementation D
- (void)userNotificationCenter:(UNUserNotificationCenter *)c willPresentNotification:(UNNotification *)n withCompletionHandler:(void (^)(UNNotificationPresentationOptions))h
{
	printf("willPresent id=%s title=%s\n", n.request.identifier.UTF8String, n.request.content.title.UTF8String);
	h(UNNotificationPresentationOptionBanner | UNNotificationPresentationOptionList); fflush(stdout);
}
@end

static void spin(BOOL (^done)(void)) { for (int i = 0; i < 300 && !done(); i++) [[NSRunLoop currentRunLoop] runUntilDate: [NSDate dateWithTimeIntervalSinceNow: 0.02]]; }
static void show(NSArray *a)
{
	printf("delivered count=%lu\n", (unsigned long)a.count);
	for (UNNotification *n in a) { UNNotificationContent *c = n.request.content;
		printf("  id=%s title=%s subtitle=%s body=%s thread=%s category=%s userInfo=%lu date=%d\n", n.request.identifier.UTF8String, c.title.UTF8String, c.subtitle.UTF8String, c.body.UTF8String, c.threadIdentifier.UTF8String, c.categoryIdentifier.UTF8String, (unsigned long)c.userInfo.count, n.date != nil); }
	fflush(stdout);
}
int main(int argc, char **argv)
{
	alarm(60);                                                                 /* no timeout(1) on macOS; DYLD_* does not survive a platform binary */
	@autoreleasepool {
		NSString *iden = argc > 1 ? @(argv[1]) : @"id-1";
		UNUserNotificationCenter *c = [UNUserNotificationCenter currentNotificationCenter]; D *d = [D new]; c.delegate = d;
		__block int step = 0;
		[c requestAuthorizationWithOptions: UNAuthorizationOptionAlert | UNAuthorizationOptionBadge | UNAuthorizationOptionSound completionHandler: ^(BOOL g, NSError *e) { printf("authorisation granted=%d error=%s\n", g, e ? e.description.UTF8String : "(none)"); step = 1; }];
		spin(^BOOL { return step == 1; }); if (step != 1) { puts("authorisation: no answer"); return 2; }
		UNMutableNotificationContent *m = [UNMutableNotificationContent new]; m.title = @"Hello title"; m.subtitle = @"sub"; m.body = @"Hello body"; m.userInfo = @{ @"k": @"v" }; m.threadIdentifier = @"thr"; m.categoryIdentifier = @"cat";
		[c addNotificationRequest: [UNNotificationRequest requestWithIdentifier: iden content: m trigger: nil] withCompletionHandler: ^(NSError *e) { printf("add error=%s\n", e ? e.description.UTF8String : "(none)"); step = 2; }];
		spin(^BOOL { return step == 2; });
		[[NSRunLoop currentRunLoop] runUntilDate: [NSDate dateWithTimeIntervalSinceNow: 1.0]];       /* the willPresent and the delivery */
		[c getDeliveredNotificationsWithCompletionHandler: ^(NSArray *a) { show(a); step = 3; }]; spin(^BOOL { return step == 3; });
		if (argc > 2) { puts("kept"); return 0; }                    /* the store is looked at from outside */
		[c removeAllDeliveredNotifications];
		[[NSRunLoop currentRunLoop] runUntilDate: [NSDate dateWithTimeIntervalSinceNow: 0.5]];
		[c getDeliveredNotificationsWithCompletionHandler: ^(NSArray *a) { show(a); step = 4; }]; spin(^BOOL { return step == 4; });
		puts("done");
	}
	return 0;
}
