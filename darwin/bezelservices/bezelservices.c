/* bezelservices: the volume and mute keys of the session.  On the Mac this is BezelServices.loginPlugin inside loginwindow; here it is a LaunchAgent of its own, because pearOS's
 * loginwindow is the login and lock screen only.  It receives the keys with a listen-only event tap for NSSystemDefined (our WindowServer posts them, as the Mac's does). */
#include "mac.h"

typedef CGEventRef (*CGEventTapCallBack)(void *, u32, CGEventRef, void *);
extern CFMachPortRef CGEventTapCreate(u32, u32, u32, u64, CGEventTapCallBack, void *);
extern void CGEventTapEnable(CFMachPortRef, unsigned char);
extern void *CFMachPortCreateRunLoopSource(CFTypeRef, CFMachPortRef, long);
extern void *CFRunLoopGetCurrent(void);
extern void CFRunLoopAddSource(void *, void *, CFTypeRef);
extern void CFRunLoopRun(void);
extern CFTypeRef kCFRunLoopCommonModes;
extern int sleep(unsigned int);
extern int CGSInitialize(void);
extern int CGSNewConnection(const void *, int *);

static CFMachPortRef port;
static int cid;

static CGEventRef
tap(void *proxy, u32 type, CGEventRef event, void *ctx)
{
	(void)proxy;
	(void)ctx;
	if (type == 0xfffffffe || type == 0xffffffff)	/* the tap was disabled (timeout, user input) */
		CGEventTapEnable(port, 1);
	else
		bs_handle_event(event);
	return (event);
}

int
main(void)
{
	/* CGSInitialize and a connection of its own first, as BezelServices does: the connection registers the notification port on which the tap's events come.  The agent can start before
	 * the window server answers */
	(void)CGSInitialize();
	while (CGSNewConnection(0, &cid) != 0)
		(void)sleep(2);
	while ((port = CGEventTapCreate(1 /* session */, 0 /* head */, 1 /* listen only */, 1ull << 14 /* NSSystemDefined */, tap, 0)) == 0)
		(void)sleep(2);
	CFRunLoopAddSource(CFRunLoopGetCurrent(), CFMachPortCreateRunLoopSource(0, port, 0), kCFRunLoopCommonModes);
	CGEventTapEnable(port, 1);
	CFRunLoopRun();
	return (0);
}
