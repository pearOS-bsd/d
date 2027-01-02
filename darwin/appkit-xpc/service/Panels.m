/* The panels of the service: subclasses of AppKit's NSRemoteSavePanel / NSRemoteOpenPanel that ask the program (through ViewBridge) whatever the panel's delegate has to answer.
 * See OpenAndSavePanel.h.  BSD-2-Clause. */
#import "OpenAndSavePanel.h"

extern const void *const kCFBooleanTrue;
long NSSaveServicePanelOrdering;
static char sidebarContext;

#define KEY_UNIQUE _NSOpenAndSavePanelsServiceBridgeKeyUniqueID
#define KEY_DELEGATE _NSOpenAndSavePanelsServiceBridgeKeyRemoteDelegateInvocation
#define KEY_METHOD _NSOpenAndSavePanelsServiceBridgeKeyRemoteMethodInvocation
#define KEY_IBACTION _NSOpenAndSavePanelsServiceBridgeKeyRemoteIBActionInvocation

@implementation NSSavePanelServiceSidebarTrackingProxy

- (void)setSidebarTrackingAdapter:(id)adapter
{
	if ([_sidebarTrackingAdapter isEqual:adapter]) return;
	if (_sidebarTrackingAdapter) [_sidebarTrackingAdapter removeObserver:self forKeyPath:@"sidebarDividerPosition" context:&sidebarContext];
	_sidebarTrackingAdapter = adapter;
	if (_sidebarTrackingAdapter) [_sidebarTrackingAdapter addObserver:self forKeyPath:@"sidebarDividerPosition" options:0 context:&sidebarContext];
	[self _noteNeedsSidebarPositionUpdate];
}

- (void)_noteNeedsSidebarPositionUpdate
{
	NSRemoteSavePanel<NSOpenSaveServicePanelProtocol> *panel = self.panel;
	double position = NSSidebarTrackingAdapterNoSidebar;
	if ([self.panel isExpanded]) position = [_sidebarTrackingAdapter sidebarDividerPosition];
	[NSSavePanelServicePanel _updateSidebarDividerPositionForPanel:panel toPosition:position];
}

- (void)observeValueForKeyPath:(NSString *)path ofObject:(id)object change:(NSDictionary *)change context:(void *)context
{
	if (context != &sidebarContext)
		[super observeValueForKeyPath:path ofObject:object change:change context:context];
	else if ([path isEqualToString:@"sidebarDividerPosition"])
		[self _noteNeedsSidebarPositionUpdate];
}

@end

@interface NSSavePanelServicePanel ()
{
	NSSavePanelServiceSidebarTrackingProxy *_sidebarTrackingProxy;
	NSSavePanelServiceSidebarTrackingProxy *_trailingSidebarTrackingProxy;
}
@end

@implementation NSSavePanelServicePanel

#include "PanelCommon.inc"

+ (NSSet *)keyPathsForValuesAffectingValueForKey:(NSString *)key
{
	if ([key isEqualToString:@"filenames"] || [key isEqualToString:@"URLs"]) return [NSSet set];
	return [super keyPathsForValuesAffectingValueForKey:key];
}

+ (void)_setDelegateMethodReply:(NSDictionary *)reply onPanel:(id<NSOpenSaveServicePanelProtocol>)panel
{
	NSString *unique = [reply objectForKey:KEY_UNIQUE];
	NSMutableDictionary *replies = [panel delegateMethodReply];
	id semaphore = [replies objectForKeyedSubscript:unique];
	if (![semaphore isKindOfClass:[NSCFRunLoopSemaphore class]]) semaphore = nil;
	[replies setObject:nil forKeyedSubscript:unique];
	if (!semaphore)
		[[NSException exceptionWithName:NSInternalInconsistencyException
			reason:@"openAndSavePanelService could not signal an NSCFRunLoopSemaphore, and is going to be hung in a non terminatable CFRunLoop." userInfo:nil] raise];
	[replies setObject:reply forKey:unique];
	[semaphore signal];
}

+ (void)_sendDidChangeToDirectoryURL:(id)url toProxy:(id)proxy uniqueID:(NSString *)unique
{
	const id keys[] = { KEY_UNIQUE, KEY_DELEGATE, @"directoryURL" };
	const id values[] = { unique, _NSOpenAndSavePanelsServiceBridgeKeySendDelegateDirectoryURLChanged, url ?: (id)[NSNull null] };
	[proxy sendMethodInvocation:[NSDictionary dictionaryWithObjects:values forKeys:keys count:3] key:KEY_DELEGATE expectReply:NO];
}

+ (void)_sendDirectoryDidChange:(id)directory toProxy:(id)proxy uniqueID:(NSString *)unique
{
	const id keys[] = { KEY_UNIQUE, KEY_DELEGATE, @"directory" };
	const id values[] = { unique, _NSOpenAndSavePanelsServiceBridgeKeySendDelegateDirectoryChanged, directory ?: (id)[NSNull null] };
	[proxy sendMethodInvocation:[NSDictionary dictionaryWithObjects:values forKeys:keys count:3] key:KEY_DELEGATE expectReply:NO];
}

+ (void)_sendSelectionDidChangeToDelegateToProxy:(id)proxy uniqueID:(NSString *)unique
{
	const id keys[] = { KEY_UNIQUE, KEY_DELEGATE, @"BOOL" };
	const id values[] = { unique, _NSOpenAndSavePanelsServiceBridgeKeySendDelegateSelectionDidChange, [NSNumber numberWithInt:1] };
	[proxy sendMethodInvocation:[NSDictionary dictionaryWithObjects:values forKeys:keys count:3] key:KEY_DELEGATE expectReply:NO];
}

+ (void)_sendPanelWillExpand:(BOOL)expand toProxy:(id)proxy uniqueID:(NSString *)unique
{
	const id keys[] = { KEY_UNIQUE, KEY_DELEGATE, @"BOOL" };
	const id values[] = { unique, _NSOpenAndSavePanelsServiceBridgeKeySendDelegatePanelWillExpand, [NSNumber numberWithBool:expand] };
	[proxy sendMethodInvocation:[NSDictionary dictionaryWithObjects:values forKeys:keys count:3] key:KEY_DELEGATE expectReply:NO];
}

+ (void)_sendNewDocumentActionToProxy:(id)proxy uniqueID:(NSString *)unique
{
	const id keys[] = { KEY_UNIQUE, KEY_IBACTION };
	const id values[] = { unique, _NSOpenAndSavePanelsServiceBridgeKeyRemoteIBActionNewDocument };
	[proxy sendMethodInvocation:[NSDictionary dictionaryWithObjects:values forKeys:keys count:2] key:KEY_IBACTION expectReply:NO];
}

+ (void)_sendUserEnteredFilename:(NSString *)name toProxy:(id)proxy replyObserver:(id)observer confirmed:(BOOL)confirmed uniqueID:(NSString *)unique
{
	const id keys[] = { KEY_UNIQUE, KEY_DELEGATE, @"nameFieldStringValue", @"confirmed" };
	const id values[] = { unique, _NSOpenAndSavePanelsServiceBridgeKeySendDelegatePanelUserEnteredFilename, name ?: (id)[NSNull null], [NSNumber numberWithBool:confirmed] };
	[proxy sendMethodInvocation:[NSDictionary dictionaryWithObjects:values forKeys:keys count:4] key:KEY_DELEGATE expectReply:YES];
}

+ (void)_sendShouldEnableURL:(id)url orShowFilename:(BOOL)show toProxy:(id)proxy panel:(id)panel uniqueID:(NSString *)unique
{
	const id keys[] = { KEY_UNIQUE, KEY_DELEGATE, @"URL", _NSOpenAndSavePanelsServiceBridgeKeyQueryFilenameOK };
	const id values[] = { unique, _NSOpenAndSavePanelsServiceBridgeKeySendDelegatePanelShouldEnableURL, url ?: (id)[NSNull null], [NSNumber numberWithBool:show] };
	[proxy sendMethodInvocation:[NSDictionary dictionaryWithObjects:values forKeys:keys count:4] key:KEY_DELEGATE expectReply:YES];
}

/* the program's delegate may rewrite the name typed into a Save panel.  A sandboxed program may not; others may only change the extension. */
+ (NSString *)_panel:(NSRemoteSavePanel<NSOpenSaveServicePanelProtocol> *)panel sendToDelegateUserEnteredFileName:(NSString *)name confirmed:(BOOL)confirmed
{
	NSString *unique = [(id)panel _nextInvocationID:_NSOpenAndSavePanelsServiceBridgeKeySendDelegatePanelUserEnteredFilename];
	NSEventLoopSemaphore *semaphore = [[NSEventLoopSemaphore alloc] initWithMode:[NSServiceViewController privateRunLoopMode] andEventMask:~0UL];
	if (!semaphore) return name;
	[[panel delegateMethodReply] setObject:semaphore forKey:unique];
	[NSSavePanelServicePanel _sendUserEnteredFilename:name toProxy:[panel remoteProxy] replyObserver:panel confirmed:confirmed uniqueID:unique];
	[semaphore wait];
	id reply = [[panel delegateMethodReply] objectForKeyedSubscript:unique];
	if (!reply) return nil;
	if (![reply isKindOfClass:[NSDictionary class]]) reply = nil;
	id entered = [reply objectForKey:@"nameFieldStringValue"];
	NSString *result;
	if ([entered isKindOfClass:[NSNull class]]) {
		result = nil;
	} else if (!entered || [entered isEqualToString:name]) {
		result = name;
	} else {
		result = name;
		BOOL allowed = NO;
		if (sandbox_check_by_audit_token([panel _clientAuditToken], 0, 0) <= 0) {
			NSString *base = [entered stringByDeletingPathExtension];
			if ([base caseInsensitiveCompare:[name stringByDeletingPathExtension]] == 0 || [base caseInsensitiveCompare:name] == 0) allowed = YES;
		}
		if (allowed) result = entered;
		else PANEL_LOG("Client attempted to rewrite panel filename in userEnteredFilename delegate; denying.\n");
	}
	[[panel delegateMethodReply] removeObjectForKey:unique];
	return result;
}

+ (BOOL)_panel:(NSRemoteSavePanel<NSOpenSaveServicePanelProtocol> *)panel sendToDelegateShouldEnableURL:(id)url orShowFilename:(BOOL)show
{
	NSString *unique = [(id)panel _nextInvocationID:_NSOpenAndSavePanelsServiceBridgeKeySendDelegatePanelShouldEnableURL];
	NSCFRunLoopSemaphore *semaphore = [[NSCFRunLoopSemaphore alloc] initWithMode:[NSServiceViewController privateRunLoopMode]];
	if (!semaphore) return YES;
	[[panel delegateMethodReply] setObject:semaphore forKeyedSubscript:unique];
	[NSSavePanelServicePanel _sendShouldEnableURL:url orShowFilename:show toProxy:[panel remoteProxy] panel:panel uniqueID:unique];
	[semaphore wait];
	id reply = [[panel delegateMethodReply] objectForKeyedSubscript:unique];
	if (!reply) return NO;
	if (![reply isKindOfClass:[NSDictionary class]]) reply = nil;
	id answer = [(NSDictionary *)reply objectForKeyedSubscript:_NSOpenAndSavePanelsServiceBridgeKeyBOOL];
	if (![answer isKindOfClass:[NSNumber class]]) answer = nil;
	BOOL result = [(NSNumber *)answer boolValue];
	[[panel delegateMethodReply] setObject:nil forKeyedSubscript:unique];
	return result;
}

- (NSString *)_sendUserEnteredFilename:(NSString *)name
{
	return [NSSavePanelServicePanel _panel:self sendToDelegateUserEnteredFileName:name confirmed:YES];
}

/* the program orders its window (the one the user sees) and answers when it has */
+ (void)_orderRemoteWindowForPanel:(NSRemoteSavePanel<NSOpenSaveServicePanelProtocol> *)panel toPlace:(NSInteger)place
{
	NSString *unique = [(id)panel _nextInvocationID:_NSOpenAndSavePanelServiceRequestsOrderWindow];
	NSCFRunLoopSemaphore *semaphore = [[NSCFRunLoopSemaphore alloc] initWithMode:[NSServiceViewController privateRunLoopMode]];
	if (!semaphore) return;
	[[panel delegateMethodReply] setObject:semaphore forKeyedSubscript:unique];
	const id keys[] = { KEY_UNIQUE, KEY_METHOD, @"orderingMode" };
	const id values[] = { unique, _NSOpenAndSavePanelServiceRequestsOrderWindow, [NSNumber numberWithInteger:place] };
	[[panel remoteProxy] sendMethodInvocation:[NSDictionary dictionaryWithObjects:values forKeys:keys count:3] key:KEY_METHOD expectReply:YES];
	[semaphore wait];
	[[panel delegateMethodReply] setObject:nil forKeyedSubscript:unique];
}

+ (void)_updateSidebarDividerPositionForPanel:(NSRemoteSavePanel<NSOpenSaveServicePanelProtocol> *)panel toPosition:(double)position
{
	id<NSOpenSavePanelProxyProtocol> proxy = [panel remoteProxy];
	if (!proxy) return;
	NSString *unique = [(id)panel _nextInvocationID:@"sidebarDividerPosition"];
	const id keys[] = { KEY_UNIQUE, KEY_METHOD, @"sidebarDividerPosition" };
	const id values[] = { unique, _NSOpenAndSavePanelServiceRequestsUpdateSidebarTrackingPosition, [NSNumber numberWithDouble:position] };
	[proxy sendMethodInvocation:[NSDictionary dictionaryWithObjects:values forKeys:keys count:3] key:KEY_METHOD expectReply:NO];
}

- (void)orderWindow:(NSInteger)place relativeTo:(NSInteger)other
{
	NSSaveServicePanelOrdering++;
	[super orderWindow:place relativeTo:other];
	NSSaveServicePanelOrdering--;
}

- (void)_finalConfigurationBeforeOrderIn
{
	[_sidebarTrackingProxy _noteNeedsSidebarPositionUpdate];
	[super _finalConfigurationBeforeOrderIn];
}

- (id)_sidebarTrackingAdapter { return _sidebarTrackingProxy.sidebarTrackingAdapter; }

- (void)_setSidebarTrackingAdapter:(id)adapter
{
	if (!_sidebarTrackingProxy) {
		_sidebarTrackingProxy = [[NSSavePanelServiceSidebarTrackingProxy alloc] init];
		_sidebarTrackingProxy.panel = self;
	}
	_sidebarTrackingProxy.sidebarTrackingAdapter = adapter;
}

- (id)_trailingSidebarTrackingAdapter { return _trailingSidebarTrackingProxy.sidebarTrackingAdapter; }

- (void)_setTrailingSidebarTrackingAdapter:(id)adapter
{
	if (!_trailingSidebarTrackingProxy) {
		_trailingSidebarTrackingProxy = [[NSSavePanelServiceSidebarTrackingProxy alloc] init];
		_sidebarTrackingProxy.panel = self;	/* the leading one, as in Apple's program */
	}
	_trailingSidebarTrackingProxy.sidebarTrackingAdapter = adapter;
}

- (void)_notifyHostDidChangeContentType:(UTType *)type
{
	[[self remoteProxy] _getRemoteHostProxyAndCall:^(id<NSOSPHostExportedToServiceProtocol> host) {
		[host _serviceDidChangeContentType:type];
	} onError:^(NSError *error) {}];
}

/* a Save panel has no New Document: the program is not asked */
- (void)_sendDelegateRequestNewDocumentNameAndContinue:(void (^)(NSString *))reply { reply(nil); }
- (BOOL)_sendDelegateShouldCreateNewDocumentAtURL:(id)url { return NO; }

- (void)_sendDelegateCustomActionActivated:(id)action forURLs:(NSArray *)urls
{
	if (![self _issueSandboxExtensionsToHostForURLs:urls]) return;
	NSString *identifier = [action identifier];
	[[self remoteProxy] _getRemoteHostProxyAndCall:^(id<NSOSPHostExportedToServiceProtocol> host) {
		[host delegateCustomActionInvoked:identifier forURLs:urls];
	} onError:nil];
}

- (void)_sendDelegateValidateURLs:(NSArray *)urls withReply:(void (^)(BOOL))reply
{
	[[self remoteProxy] _getRemoteHostProxyAndCall:^(id<NSOSPHostExportedToServiceProtocol> host) {
		[host delegateValidateURLs:urls withReply:reply];
	} onError:^(NSError *error) {
		reply(NO);
	}];
}

@end

@implementation NSOpenPanelServicePanel

#include "PanelCommon.inc"

+ (NSSet *)keyPathsForValuesAffectingValueForKey:(NSString *)key
{
	if ([key isEqualToString:@"filenames"]) return [NSSet set];
	return [super keyPathsForValuesAffectingValueForKey:key];
}

- (BOOL)canBecomeKeyWindow { return NSSaveServicePanelOrdering == 0; }

- (BOOL)_enableSeamlessOpening
{
	if (![super _enableSeamlessOpening]) return NO;
	return ![self remotePanelIs_RunningAsASheet];
}

- (BOOL)respondsToAction:(SEL)action fromTask:(audit_token_t)token
{
	if (action == sel_registerName("newDocument:")) return YES;
	return [super respondsToAction:action fromTask:token];
}

- (void)_sendDelegateRequestNewDocumentNameAndContinue:(void (^)(NSString *))reply
{
	[[self remoteProxy] _getRemoteHostProxyAndCall:^(id<NSOSPHostExportedToServiceProtocol> host) {
		[host delegateRequestNewDocumentNameWithReply:reply];
	} onError:^(NSError *error) {
		reply(nil);
	}];
}

- (BOOL)_sendDelegateShouldCreateNewDocumentAtURL:(id)url
{
	if (![self _issueSandboxExtensionsToHostForURLs:(id)@[ url ]]) return NO;
	[[self remoteProxy] _getRemoteHostProxyAndCall:^(id<NSOSPHostExportedToServiceProtocol> host) {
		[host delegateShouldCreateNewDocumentAtURL:url];
	} onError:nil];
	return YES;
}

- (void)_sendDelegateCustomActionActivated:(id)action forURLs:(NSArray *)urls
{
	if (![self _issueSandboxExtensionsToHostForURLs:urls]) return;
	NSString *identifier = [action identifier];
	[[self remoteProxy] _getRemoteHostProxyAndCall:^(id<NSOSPHostExportedToServiceProtocol> host) {
		[host delegateCustomActionInvoked:identifier forURLs:urls];
	} onError:nil];
}

- (void)_sendDelegateValidateURLs:(NSArray *)urls withReply:(void (^)(BOOL))reply
{
	[[self remoteProxy] _getRemoteHostProxyAndCall:^(id<NSOSPHostExportedToServiceProtocol> host) {
		[host delegateValidateURLs:urls withReply:reply];
	} onError:^(NSError *error) {
		reply(NO);
	}];
}

@end
