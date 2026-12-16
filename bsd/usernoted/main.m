/* usernoted: /usr/libexec/usernoted. WSBSD_XPC_DIR as for every XPC service; WSBSD_UN_DIR the store directory (default ~/Library/Group Containers/group.com.apple.usernoted: db2/db is Apple's SQLite store, db.plist ours). */
#import "WSUserNotificationService.h"
int main(int argc, char **argv)
{
	@autoreleasepool {
		NSString *dir = getenv("WSBSD_UN_DIR") ? @(getenv("WSBSD_UN_DIR")) : [NSHomeDirectory() stringByAppendingPathComponent: @"Library/Group Containers/group.com.apple.usernoted"];
		WSUserNotificationService *s = [[WSUserNotificationService alloc] initWithDirectory: dir]; [s startListening]; [[NSRunLoop currentRunLoop] run];
	}
	return 0;
}
