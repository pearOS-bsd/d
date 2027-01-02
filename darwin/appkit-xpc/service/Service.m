/* NSOpenAndSavePanelService and its two subclasses NSSavePanelService / NSOpenPanelService: the view controllers ViewBridge makes in the service (the host asks for them by these names).
 * See OpenAndSavePanel.h.  BSD-2-Clause. */
#import "OpenAndSavePanel.h"

@interface NSOpenAndSavePanelService ()
{
	NSUInteger _sessionIndex;
	NSUInteger _cancelIndex;
}
- (void)processAppRespondedEnabledStates:(NSArray *)states forItems:(NSArray *)items completionHandler:(void (^)(NSArray *))handler;
- (void)advanceToRunPhase:(NSRemoteSavePanel<NSOpenSaveServicePanelProtocol> *)panel;
- (void)observeNewValue:(id)value forKeyPath:(NSString *)path context:(id)context;
@end

static void warmUp(void)
{
	void *pool = objc_autoreleasePoolPush();
	NSSavePanelServicePanel *panel = [[NSSavePanelServicePanel alloc] init];
	[panel _setIsExpanded:YES andStoreState:NO];
	[panel orderOut:nil];
	[[panel _finderKitView] removeFromSuperview];
	panel = nil;
	objc_autoreleasePoolPop(pool);
}

/* hostSDKVersion of NSOpenSavePanelProxyProtocol is not implemented: Apple's class has no such method either */
#pragma clang diagnostic ignored "-Wprotocol"
@implementation NSOpenAndSavePanelService

+ (BOOL)remoteWarmUp
{
	static dispatch_once_t once;
	dispatch_once(&once, ^{
		CFRunLoopPerformBlock(CFRunLoopGetMain(), kCFRunLoopCommonModes, ^{ warmUp(); });
	});
	return YES;
}

+ (void)loadViewToService:(NSOpenAndSavePanelService *)service isOpenPanel:(BOOL)open
{
	NSString *category = @"OSPLocalInitPanelOpCat", *operation = @"OSPLocalInitPanelOp", *first = @"OSPInit_servicephase1_loadservice_before_init_of_panel";
	_NSSavePanelPAPerfOperation(1, 0, category, operation, nil);
	_NSSavePanelPAPerfOperationMarkInterval(1, category, operation, first);
	SecTaskRef task = SecTaskCreateWithAuditToken(kCFAllocatorDefault, [[service bridge] auditToken]);
	const char *entitlement = open ? APP_SANDBOX_READ : APP_SANDBOX_READ_WRITE;
	const char *permissions = 0;
	/* the program must have the sandbox entitlement that fits the panel, or no sandbox at all: AppKit decides */
	BOOL allowed = [NSSavePanel _clientWithSecurityTaskRef:task hasEntitlement:entitlement sandboxPermissions:&permissions];
	_NSSavePanelPAPerfOperationMarkInterval(0, category, operation, first);
	if (allowed) {
		NSRemoteSavePanel<NSOpenSaveServicePanelProtocol> *panel;
		if (!open)
			panel = [[NSSavePanelServicePanel alloc] initWithPID:[[service bridge] processIdentifier] auditToken:[[service bridge] auditToken]];
		else
			panel = [[NSOpenPanelServicePanel alloc] initWithPID:[[service bridge] processIdentifier] auditToken:[[service bridge] auditToken]];
		if (panel) {
			service.panel = panel;
			if (permissions) [panel _setSandboxPermissions:permissions];
		}
	}
	if (task) CFRelease(task);
	if (!allowed) {
		NSString *kind = entitlement == APP_SANDBOX_READ ? @"read" : @"read/write";
		const id keys[] = { @"NSOSP_Error_MissingEntitlements" }, values[] = { kind };
		[[NSException exceptionWithName:NSInternalInconsistencyException
			reason:[NSString stringWithFormat:@"%s : failed entitlements check", "+[NSOpenAndSavePanelService loadViewToService:isOpenPanel:]"]
			userInfo:[NSDictionary dictionaryWithObjects:values forKeys:keys count:1]] raise];
	}
	NSArray *intervals = (id)@[ @"OSPInit_servicephase1_loadservice_before_init_of_panel", @"OSPInit_phase1_initWithOptions", @"OSPInit_phase2_Pre_initContentView",
		@"OSPInit_phase3_Pre_setupFileBrowserView", @"OSPInit_phase4_postSetupNib", @"OSPInit_phase4_setupFIFinderTagView", @"OSPInit_phase4_makeFinderKitView",
		@"OSPInit_phase4_RecycleFinderKitView", @"OSPInit_phase4_InitFinderKitView", @"OSPInit_phase6_PostNSNavFinderViewFileBrowser_initWithFrame",
		@"OSPInit_phase7_PostNSNavFileBrowserWithFinderKit", @"OSPInit_phase8_PostMakeFileBrowserView", @"OSPInit_phase9_PostSetupFileBrowserView",
		@"OSPInit_phase10_PostInitContentView", @"OSPInit_phase11_postInitToWindowExpose" ];
	_NSSavePanelPAPerfOperation(0, 0, category, operation, intervals);
}

- (void)setPanel:(NSRemoteSavePanel<NSOpenSaveServicePanelProtocol> *)panel
{
	if (_panel) {
		[_panel setRemoteProxy:nil];
		[_panel _setClientPID:-1];
	}
	_panel = panel;
	if (_panel) {
		[_panel setRemoteProxy:self];
		[self setView:[_panel contentView]];
		[[self view] setWantsLayer:YES];
	}
}

- (id)_nonCachingHostAppViewControllerProxyWithErrorHandler:(void (^)(NSError *))handler
{
	__block id proxy = nil;
	__block NSError *failure = nil;
	NSCFRunLoopSemaphore *semaphore = [[NSCFRunLoopSemaphore alloc] initWithMode:[NSServiceViewController privateRunLoopMode]];
	if (!semaphore) {
		PANEL_LOG("no semaphore\n");
		return nil;
	}
	[self remoteViewControllerProxy:^(NSError *error, id remote) {
		proxy = remote;
		failure = error;
		[semaphore signal];
	}];
	[semaphore wait];
	if (handler && failure) handler(failure);
	failure = nil;
	return proxy;
}

- (NSUInteger)awakeFromRemoteView
{
	NSUInteger options = [super awakeFromRemoteView];
	[[self bridge] registerKey:_NSOpenAndSavePanelsServiceBridgeKeMostRecentCompletion defaultObject:nil owner:1];
	[[self bridge] registerKey:_NSOpenAndSavePanelsServiceBridgeKeyRemoteDelegateInvocation defaultObject:nil owner:1];
	[[self bridge] registerKey:_NSOpenAndSavePanelsServiceBridgeKeyRemoteIBActionInvocation defaultObject:nil owner:1];
	[[self bridge] registerKey:_NSOpenAndSavePanelsServiceBridgeKeyRemoteMethodInvocation defaultObject:nil owner:1];
	return options;
}

- (void)invalidate
{
	[super invalidate];
	/* release whoever waits for an answer of the program that will not come any more */
	NSMutableDictionary *replies = [[self panel] delegateMethodReply];
	[(NSDictionary *)[replies copy] enumerateKeysAndObjectsUsingBlock:^(id key, id value, BOOL *stop) {
		id waiting = [replies objectForKeyedSubscript:key];
		if (![waiting isKindOfClass:[NSCFRunLoopSemaphore class]]) waiting = nil;
		[replies removeObjectForKey:key];
		if (waiting) [waiting signal];
	}];
}

- (CGRect)_documentWindowFrameForPanelRunningAsASheet:(id)panel
{
	__block CGRect frame = { { 0, 0 }, { 0, 0 } };
	if (![self invalid]) {
		__block NSCFRunLoopSemaphore *semaphore = nil;
		void *pool = objc_autoreleasePoolPush();
		id proxy = [self _nonCachingHostAppViewControllerProxyWithErrorHandler:^(NSError *error) {
			PANEL_LOG("failed to communicate with host app due to error: %s\n", [[error description] UTF8String]);
			[semaphore signal];
			semaphore = nil;
		}];
		if (!proxy) {
			PANEL_LOG("remoteViewControllerProxy was nil\n");
		} else {
			semaphore = [[NSCFRunLoopSemaphore alloc] initWithMode:[NSServiceViewController privateRunLoopMode]];
			[(id<NSOSPHostExportedToServiceProtocol>)proxy _documentWindowFrameForPanelRunningAsASheetInService:^(CGRect answer) {
				frame = answer;
				[semaphore signal];
			}];
			[semaphore wait:5.0];
		}
		proxy = nil;
		objc_autoreleasePoolPop(pool);
	}
	return frame;
}

- (void)requestAppEnabledStateForItems:(NSArray *)items completionHandler:(void (^)(NSArray *))handler
{
	void *pool = objc_autoreleasePoolPush();
	__weak NSOpenAndSavePanelService *weakSelf = self;
	[self _getRemoteHostProxyAndCall:^(id<NSOSPHostExportedToServiceProtocol> host) {
		NSOpenAndSavePanelService *service = weakSelf;
		if (!service) return;
		[host requestAppEnabledStateForItems:items replyBlock:^(NSArray *states) {
			[service processAppRespondedEnabledStates:states forItems:items completionHandler:handler];
		}];
	} onError:^(NSError *error) {
		NSMutableArray *none = (id)[NSMutableArray array];
		for (NSUInteger i = 0; i < [items count]; i++) [none addObject:[NSNumber numberWithBool:NO]];
		handler(none);
	}];
	objc_autoreleasePoolPop(pool);
}

- (void)processAppRespondedEnabledStates:(NSArray *)states forItems:(NSArray *)items completionHandler:(void (^)(NSArray *))handler
{
	NSMutableArray *results = (id)[NSMutableArray array];
	for (NSUInteger i = 0; i < [states count]; i++) {
		NSNumber *state = [states objectAtIndex:i];
		NSDictionary *item = [items objectAtIndex:i];
		BOOL enabled = [_panel _replyToFinderKitShouldEnableURL:[item objectForKeyedSubscript:@"url"]
			isDirectory:[[item objectForKeyedSubscript:@"cntr"] boolValue]
			isPackage:[[item objectForKeyedSubscript:@"pkg"] boolValue]
			pathExtension:[item objectForKeyedSubscript:@"ext"]
			itemHFSType:[(NSString *)[item objectForKeyedSubscript:@"type"] intValue]
			typeIdentifier:[item objectForKeyedSubscript:@"uti"]
			delegateRepliedWith:[state boolValue]];
		[results addObject:[NSNumber numberWithBool:enabled]];
	}
	handler(results);
}

+ (NSString *)_delegateReplyKey:(NSString *)key uniqueNumber:(id)number
{
	return [NSString stringWithFormat:@"%@_%@", number, key];
}

- (void)observeNewValue:(id)value forKeyPath:(NSString *)path context:(id)context
{
	[context setValue:value forKey:path];
}

- (void)observeValueForKeyPath:(NSString *)path ofObject:(id)object change:(NSDictionary *)change context:(void *)context
{
	if ([(NSViewBridge *)object changeOriginatesLocally:path]) return;
	id value = [change objectForKey:NSKeyValueChangeNewKey];
	if (value == [NSNull null]) value = nil;
	[self observeNewValue:value forKeyPath:path context:(__bridge id)context];
}

- (void)advanceToRunPhase:(NSRemoteSavePanel<NSOpenSaveServicePanelProtocol> *)panel
{
	[panel setRemotePanelIs_RunningAsASheet:[(NSNumber *)[[self bridge] objectForKey:@"_runningAsASheet"] boolValue]];
	[panel _setRunningAsASheet:[panel remotePanelIs_RunningAsASheet]];
	if (![panel remotePanelIs_RunningAsASheet] && [[panel contentView] respondsToSelector:@selector(setHandleClientSideWindowDragEvents:)])
		[[panel contentView] setHandleClientSideWindowDragEvents:YES];
	_sessionIndex++;
	_cancelIndex = 0;
	[panel beginWithCompletionHandler:^(NSInteger result) {
		if ([self invalid]) return;
		id url = nil;
		NSArray *urls = nil;
		if (result == 0) {
			/* a cancel that the program itself asked for (-cancel below) is not reported back */
			if (self->_cancelIndex == self->_sessionIndex) {
				[self retreatToConfigPhase];
				return;
			}
		} else if (result == 1) {
			url = [panel URL];
			urls = [panel URLs];
			if (urls && !url) url = [urls count] ? [urls objectAtIndex:0] : nil;
			if (url && (!urls || ![urls count])) urls = (id)@[ url ];
		}
		const id keys[] = { _NSOpenAndSavePanelsServiceBridgeKeMostRecentCompletionKeyResult, _NSOpenAndSavePanelsServiceBridgeKeMostRecentCompletionKeyIndex, @"URL", @"URLs" };
		const id values[] = { [NSNumber numberWithInteger:result], [NSNumber numberWithUnsignedLongLong:self->_sessionIndex], url ?: (id)[NSNull null], urls ?: (id)[NSNull null] };
		[[self bridge] setObject:[NSDictionary dictionaryWithObjects:values forKeys:keys count:4] forKey:_NSOpenAndSavePanelsServiceBridgeKeMostRecentCompletion];
		[self retreatToConfigPhase];
	}];
}

- (void)sendMethodInvocation:(id)invocation key:(NSString *)key expectReply:(BOOL)reply
{
	[[self bridge] setObject:invocation forKey:key];
}

- (void)validateVisibleColumns { [_panel validateVisibleColumns]; }
- (void)setCurrentContentType:(UTType *)type { [_panel setCurrentContentType:type]; }
- (void)setRemoteAccessoryViewDesiredSize:(CGSize)size { [_panel setRemoteAccessoryViewDesiredSize:size]; }
- (void)spi_setCustomActions:(NSArray *)actions { [_panel setSpi_customActions:actions]; }
- (void)retryAfterPresentingError { [_panel _retryAfterPresentingError]; }

- (void)cancel
{
	_cancelIndex = _sessionIndex;
	[_panel cancel:nil];
}

- (void)getRemoteContentSizeValue:(void (^)(CGSize))reply
{
	id view = [_panel contentView];
	CGSize size = { 0, 0 };
	if (view) size = [view frame].size;
	reply(size);
}

- (NSXPCInterface *)remoteViewControllerInterface
{
	NSXPCInterface *interface = [NSXPCInterface interfaceWithProtocol:@protocol(NSOSPHostExportedToServiceProtocol)];
	[interface setClasses:[NSSet setWithObjects:[NSDictionary class], [NSArray class], [NSNumber class], [NSString class], [NSURL class], nil]
		forSelector:@selector(requestAppEnabledStateForItems:replyBlock:) argumentIndex:0 ofReply:NO];
	NSSet *urls = [NSSet setWithObjects:[NSArray class], [NSURL class], nil];
	[interface setClasses:urls forSelector:@selector(delegateCustomActionInvoked:forURLs:) argumentIndex:1 ofReply:NO];
	[interface setClasses:urls forSelector:@selector(delegateValidateURLs:withReply:) argumentIndex:0 ofReply:NO];
	return interface;
}

- (NSXPCInterface *)exportedInterface
{
	NSXPCInterface *interface = [NSXPCInterface interfaceWithProtocol:@protocol(NSOSPServiceExportedToHostProtocol)];
	[interface setClasses:[NSSet setWithObjects:[NSArray class], [NSString class], [NSNumber class], NSClassFromString(@"_NSSavePanelCustomActionXPC"), nil]
		forSelector:@selector(spi_setCustomActions:) argumentIndex:0 ofReply:NO];
	return interface;
}

- (BOOL)shouldRetainExportedObject { return NO; }

- (void)_getRemoteHostProxyAndCall:(void (^)(id<NSOSPHostExportedToServiceProtocol>))block onError:(void (^)(NSError *))errorBlock
{
	[self remoteViewControllerProxy:^(NSError *error, id proxy) {
		if (!error) {
			block(proxy);
		} else {
			PANEL_LOG("failed to communicate with host app due to error %s\n", [[error description] UTF8String]);
			if (errorBlock) errorBlock(error);
		}
	}];
}

@end

#define PANEL_SERVICE_SUBCLASS(NAME, OPEN) \
@implementation NAME { BOOL _kvoKeysRegistered; } \
- (NSUInteger)awakeFromRemoteView \
{ \
	NSUInteger options = [super awakeFromRemoteView]; \
	[[self panel] _registerKVOWithViewBridgeService:self onBridge:[self bridge]]; \
	_kvoKeysRegistered = YES; \
	return options; \
} \
- (void)loadView { [NSOpenAndSavePanelService loadViewToService:self isOpenPanel:OPEN]; } \
- (void)forgetAccessoryView { [[self panel] setAccessoryView:nil]; } \
- (void)advanceToRunPhase { [super advanceToRunPhase:[self panel]]; } \
- (void)invalidate \
{ \
	if (_kvoKeysRegistered == YES) [[self panel] _unregisterKVOWithViewBridgeService:self onBridge:[self bridge]]; \
	[super invalidate]; \
	[[self panel] cancel:self]; \
}

@interface NSSavePanelService : NSOpenAndSavePanelService
@end
@interface NSOpenPanelService : NSOpenAndSavePanelService
@end

PANEL_SERVICE_SUBCLASS(NSSavePanelService, NO)
@end

PANEL_SERVICE_SUBCLASS(NSOpenPanelService, YES)
- (void)setRemoteViewSafeAreaInsets:(NSEdgeInsets)insets {}
@end
