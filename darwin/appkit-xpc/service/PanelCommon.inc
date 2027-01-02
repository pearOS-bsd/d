/* The methods NSSavePanelServicePanel and NSOpenPanelServicePanel have alike: they cannot share a class (one is a NSRemoteSavePanel, the other a NSRemoteOpenPanel), Apple's program has them
 * twice too.  Included inside both @implementations.  BSD-2-Clause. */

- (instancetype)initWithPID:(int)pid auditToken:(audit_token_t)token
{
	const id keys[] = { _NSSavePanelInitOptionKeyService, _NSSavePanelInitOptionKeyPID, _NSSavePanelInitOptionKeyAuditToken };
	const id values[] = { (id)kCFBooleanTrue, [NSNumber numberWithInt:pid], [NSData dataWithBytes:&token length:sizeof(token)] };
	self = [super initWithOptions:[NSDictionary dictionaryWithObjects:values forKeys:keys count:3]];
	if (self) _delegateMethodReply = [[NSMutableDictionary alloc] init];
	return self;
}

- (BOOL)_useRemotePanel { return NO; }	/* this is the panel itself, not the program's stand-in for it */

- (CGRect)_documentWindowFrameForPanelRunningAsASheet:(id)panel
{
	CGRect frame = { { 0, 0 }, { 0, 0 } };
	if ([panel remoteProxy]) frame = [[panel remoteProxy] _documentWindowFrameForPanelRunningAsASheet:panel];
	return frame;
}

- (NSString *)_nextInvocationID:(NSString *)name
{
	NSUInteger number = [self uniqueDelegateInvocationID];
	[self setUniqueDelegateInvocationID:number + 1];
	return [NSString stringWithFormat:@"%lu_%@", (unsigned long)number, name];
}

- (void)_postNewDocumentActionAndClose:(id)sender
{
	NSString *unique = [self _nextInvocationID:_NSOpenAndSavePanelsServiceBridgeKeyRemoteIBActionNewDocument];
	[NSSavePanelServicePanel _sendNewDocumentActionToProxy:[self remoteProxy] uniqueID:unique];
}

- (void)_sendDidChangeToDirectoryURL:(id)url toDelegate:(id)delegate
{
	NSString *unique = [self _nextInvocationID:_NSOpenAndSavePanelsServiceBridgeKeySendDelegateDirectoryURLChanged];
	[NSSavePanelServicePanel _sendDidChangeToDirectoryURL:url toProxy:[self remoteProxy] uniqueID:unique];
}

- (void)_sendDirectoryDidChange:(id)directory toDelegate:(id)delegate
{
	NSString *unique = [self _nextInvocationID:_NSOpenAndSavePanelsServiceBridgeKeySendDelegateDirectoryChanged];
	[NSSavePanelServicePanel _sendDirectoryDidChange:directory toProxy:[self remoteProxy] uniqueID:unique];
}

- (void)_sendSelectionDidChangeToDelegate:(id)delegate
{
	NSString *unique = [self _nextInvocationID:_NSOpenAndSavePanelsServiceBridgeKeySendDelegateSelectionDidChange];
	[NSSavePanelServicePanel _sendSelectionDidChangeToDelegateToProxy:[self remoteProxy] uniqueID:unique];
}

- (void)_sendPanelWillExpand:(BOOL)expand toDelegate:(id)delegate
{
	NSString *unique = [self _nextInvocationID:_NSOpenAndSavePanelsServiceBridgeKeySendDelegatePanelWillExpand];
	[NSSavePanelServicePanel _sendPanelWillExpand:expand toProxy:[self remoteProxy] uniqueID:unique];
}

/* set from the bridge (the program's answer), through observeNewValue:forKeyPath:context: */
- (void)setDelegateMethodReply:(NSDictionary *)reply
{
	[NSSavePanelServicePanel _setDelegateMethodReply:reply onPanel:self];
}

- (BOOL)_sendShouldEnableURL:(id)url toDelegate:(id)delegate
{
	return [NSSavePanelServicePanel _panel:self sendToDelegateShouldEnableURL:url orShowFilename:NO];
}

- (BOOL)_sendShouldShowFileName:(id)name fileSchemePath:(id)path toDelegate:(id)delegate
{
	return [NSSavePanelServicePanel _panel:self sendToDelegateShouldEnableURL:name orShowFilename:YES];
}

- (void)_discloseAccessoryView:(BOOL)flag withAnimation:(unsigned char)animation
{
	id view = [self accessoryView];
	if (view && [view respondsToSelector:@selector(disclose:withAnimation:)]) [view disclose:flag withAnimation:animation];
}

- (void)_actuallyDiscloseAccessoryView:(BOOL)flag
{
	[super _actuallyDiscloseAccessoryView:flag];
	[self _discloseAccessoryView:flag withAnimation:0];
}

- (void)_beginDiscloseAccessoryView:(BOOL)flag
{
	[super _beginDiscloseAccessoryView:flag];
	[self _discloseAccessoryView:flag withAnimation:1];
}

- (void)_endDiscloseAccessoryView:(BOOL)flag
{
	[self _discloseAccessoryView:flag withAnimation:2];
	[super _endDiscloseAccessoryView:flag];
}

- (void)_orderRemoteWindow:(NSInteger)place sender:(id)sender
{
	[NSSavePanelServicePanel _orderRemoteWindowForPanel:self toPlace:place];
}

/* the size of the program's accessory view, which is shown by the program over a stand-in here; (-1, -1) takes it away */
- (void)setRemoteAccessoryViewDesiredSize:(CGSize)size
{
	if (size.width == -1.0 && size.height == -1.0) {
		[self setAccessoryView:nil];
		return;
	}
	if (![self accessoryView]) {
		CGRect frame = { { 0, 0 }, { [(NSObject *)self frame].size.width, size.height } };
		[self setAccessoryView:[[NSViewServiceAccessoryView alloc] initWithFrame:frame]];
	}
	[super setRemoteAccessoryViewDesiredSize:size];
}

- (void)scheduleURLEnableTestForItems:(NSArray *)items callDelegate:(BOOL)call completionHandler:(void (^)(NSArray *states))handler
{
	if (!call)
		[super scheduleURLEnableTestForItems:items callDelegate:NO completionHandler:handler];
	else
		[[self remoteProxy] requestAppEnabledStateForItems:items completionHandler:handler];
}
