/* main of the Open and Save panel service: a named anonymous listener on the shared service listener, then ViewBridge's application loop.  See OpenAndSavePanel.h.  BSD-2-Clause. */
#import "OpenAndSavePanel.h"

NSString *const _NSOpenAndSavePanelsServiceBridgeKeMostRecentCompletion = @"most-recent-completion";
NSString *const _NSOpenAndSavePanelsServiceBridgeKeMostRecentCompletionKeyResult = @"result";
NSString *const _NSOpenAndSavePanelsServiceBridgeKeMostRecentCompletionKeyIndex = @"index";
NSString *const _NSOpenAndSavePanelsServiceBridgeKeyRemoteDelegateInvocation = @"delegateInvocation";
NSString *const _NSOpenAndSavePanelsServiceBridgeKeyRemoteIBActionInvocation = @"ibActionInvocation";
NSString *const _NSOpenAndSavePanelsServiceBridgeKeyRemoteMethodInvocation = @"remoteMethodInvocation";
NSString *const _NSOpenAndSavePanelsServiceBridgeKeySendDelegateDirectoryURLChanged = @"panel:directoryURL:";
NSString *const _NSOpenAndSavePanelsServiceBridgeKeySendDelegateDirectoryChanged = @"panel:directory:";
NSString *const _NSOpenAndSavePanelsServiceBridgeKeySendDelegateSelectionDidChange = @"panelSelectionDidChange";
NSString *const _NSOpenAndSavePanelsServiceBridgeKeySendDelegatePanelWillExpand = @"panel:willExpand:";
NSString *const _NSOpenAndSavePanelsServiceBridgeKeySendDelegatePanelUserEnteredFilename = @"panel:userEnteredFilename:confirmed:";
NSString *const _NSOpenAndSavePanelsServiceBridgeKeyRemoteIBActionNewDocument = @"newDocument:";
NSString *const _NSOpenAndSavePanelsServiceBridgeKeySendDelegatePanelShouldEnableURL = @"panel:shouldEnableURL:";
NSString *const _NSOpenAndSavePanelsServiceBridgeKeyUniqueID = @"uniqueID";
NSString *const _NSOpenAndSavePanelsServiceBridgeKeyBOOL = @"BOOLKey";
NSString *const _NSOpenAndSavePanelsServiceBridgeKeyNSError = @"NSErrorKey";
NSString *const _NSOpenAndSavePanelsServiceBridgeKeyQueryFilenameOK = @"queryFilenameOK";
NSString *const _NSOpenAndSavePanelServiceRequestsOrderWindow = @"orderWindow:";
NSString *const _NSOpenAndSavePanelServiceRequestsUpdateSidebarTrackingPosition = @"updateSidebarTrackingPosition:";

@interface OpenAndSaveMarshal : NSObject <OpenAndSaveMarshal>
@end
@implementation OpenAndSaveMarshal
@end

@interface OpenAndSaveListenerDelegate : NSObject <NSXPCListenerDelegate>
@property (nonatomic, strong) NSXPCListener *listener;
@end

@implementation OpenAndSaveListenerDelegate
- (BOOL)listener:(NSXPCListener *)listener shouldAcceptNewConnection:(NSXPCConnection *)connection
{
	connection.exportedInterface = [NSXPCInterface interfaceWithProtocol:@protocol(OpenAndSaveMarshal)];
	connection.exportedObject = [[OpenAndSaveMarshal alloc] init];
	[connection resume];
	return YES;
}
@end

int main(int argc, const char **argv)
{
	void *pool = objc_autoreleasePoolPush();
	NSXPCListener *listener = [NSXPCListener anonymousListener];
	NSXPCSharedListener *shared = [NSXPCSharedListener sharedServiceListener];
	OpenAndSaveListenerDelegate *delegate = [[OpenAndSaveListenerDelegate alloc] init];
	delegate.listener = listener;
	listener.delegate = delegate;
	[shared addListener:listener withName:@"OpenAndSaveMain"];
	int status = NSViewServiceApplicationMain(argc, argv);
	objc_autoreleasePoolPop(pool);
	return status;
}
