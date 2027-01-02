/* QLUIServiceViewController: one per preview in the host.  It asks QuickLookUI's QLDisplayBundleLoader for the display bundle of the item, puts the bundle's view or
 * layer in its own view (ViewBridge shows it in the host's panel), forwards the host's calls to the bundle and sends the bundle's changing properties back.
 * Behaviour of Apple's class of macOS 26.7.2, method by method.  See QLUIService.h.  BSD-2-Clause. */
#import "QLUIService.h"

/* as Apple's class: startAttachment and receivedData of the protocol are not implemented, forwardTextSelectionModification is the base class's */
#pragma clang diagnostic ignored "-Wprotocol"
#pragma clang diagnostic ignored "-Wmismatched-return-types"

static NSMapTable *serviceViewControllers;	/* remote view identifier -> controller (weak) */

static NSData *image_data(CGImageRef image, NSDictionary *__strong *properties)
{
	CFDictionaryRef p = 0;
	size_t length = 0;
	const void *bytes = _QLCreateImageDataFromCGImageForXPC(image, &p, &length);
	*properties = (__bridge NSDictionary *)p;
	return dispatch_data_create(bytes, length, 0, _dispatch_data_destructor_vm_deallocate);
}

@interface QLUIServiceViewController ()
@property (nonatomic) int previewMode;
@property int flavor;
@property (nonatomic, readonly) BOOL isWindowKey;
@property BOOL canShare;
@property BOOL showCustomOverlay;
@property (retain) NSString *sandboxToken;
@property (retain) id preview;
@property (nonatomic, readonly) BOOL isAppHDRSuppressed;
@property int state;
@property NSInteger initialActivity;
@property NSInteger saveMode;
@property (nonatomic, readonly) int previewStatus;
@property (retain) NSView *contentView;
@property long sandboxHandle;
@property BOOL updatingPropertiesFromHost;
@property (copy) NSDictionary *propertiesBeingUpdated;
@property (retain) NSMutableDictionary *updatedProperties;
@property double cumulativeMagnification;
@property BOOL observingPropertiesForFullscreen;
@property BOOL needsToGuessOptimalSize;
@property (retain) NSArray *contentViewConstraints;
@end

@implementation QLUIServiceViewController {
	NSURL *_savedCopyURL;
	id _displayBundle;
	int _previewMode, _flavor, _previewStatus, _state;
	BOOL _isWindowKey, _canShare, _showCustomOverlay, _isAppHDRSuppressed;
}
@synthesize displayBundle = _displayBundle, previewMode = _previewMode, flavor = _flavor, previewStatus = _previewStatus, state = _state;
@synthesize isWindowKey = _isWindowKey, canShare = _canShare, showCustomOverlay = _showCustomOverlay, isAppHDRSuppressed = _isAppHDRSuppressed;

+ (void)initialize
{
	[super initialize];
	static dispatch_once_t once;
	dispatch_once(&once, ^{
		/* NSPointerFunctionsCopyIn keys, NSPointerFunctionsWeakMemory values */
		serviceViewControllers = [[NSMapTable alloc] initWithKeyOptions:0x10000 valueOptions:5 capacity:10];
	});
}

+ (BOOL)remoteWarmUp
{
	return YES;
}

+ (instancetype)serviceViewControllerFromID:(NSString *)identifier
{
	return [serviceViewControllers objectForKey:identifier];
}

- (id)remoteViewControllerInterface
{
	return QLUIServiceHostInterface();
}

- (id)exportedInterface
{
	return QLUIServiceInterface();
}

- (instancetype)initWithNibName:(NSString *)name bundle:(id)bundle
{
	if ((self = [super initWithNibName:name bundle:bundle]))
		[self setState:1];
	return self;
}

- (void)dealloc
{
	if (_savedCopyURL) {
		NSError *error = nil;
		[[NSFileManager defaultManager] removeItemAtURL:_savedCopyURL error:&error];
		if (error)
			QLLog(_os_log_error_impl, 3, QL_LOG_TYPE_ERROR, "failed to clean up saved copy file at %@: %@", _savedCopyURL, error);
	}
	[serviceViewControllers removeObjectForKey:[self remoteViewIdentifier]];
	[self setUpdatedProperties:nil];
	[[self displayBundle] setOwner:nil];
	[self setDisplayBundle:nil];
	[self _cleanup];
}

- (NSUInteger)awakeFromRemoteView
{
	NSUInteger mask = [super awakeFromRemoteView];
	[serviceViewControllers setObject:self forKey:[self remoteViewIdentifier]];
	return mask;
}

- (void)invalidate
{
	[super invalidate];
	[self _cleanup];
}

- (void)viewDidLoad
{
	[super viewDidLoad];
	[[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(_viewFrameChanged:) name:NSViewFrameDidChangeNotification object:[self view]];
}

- (void)_viewFrameChanged:(id)note
{
	[[self displayBundle] setQuickLookFrame:[self bounds]];
}

- (void)viewWillAppear
{
	[[self contentView] setTranslatesAutoresizingMaskIntoConstraints:NO];
	if ([self contentViewConstraints])
		[[self view] removeConstraints:[self contentViewConstraints]];
	NSMutableArray *constraints = [NSMutableArray new];
	NSString *formats[2] = { @"H:|[view]|", @"V:|[view]|" };
	for (int i = 0; i < 2; i++) {
		id key = @"view", view = [self contentView];
		[constraints addObjectsFromArray:[NSLayoutConstraint constraintsWithVisualFormat:formats[i] options:0 metrics:nil
		    views:[NSDictionary dictionaryWithObjects:&view forKeys:&key count:1]]];
	}
	[[self view] addConstraints:constraints];
	[self setContentViewConstraints:constraints];
}

- (BOOL)gestureRecognizerShouldBegin:(NSGestureRecognizer *)recognizer
{
	CGPoint at = [recognizer locationInView:[[self displayBundle] quickLookView]];
	/* the drag recognizer only in the panel (mode 5) or where behaviour 13 allows it; nothing else than these two begins */
	if (recognizer == [self dragRecognizer] && ([self previewMode] == 5 || QLPreviewTestBehavior([self previewMode], 13)))
		return ![[self displayBundle] mustHandleDragAtLocation:at];
	if (recognizer == [self doubleClickRecognizer])
		return ![[self displayBundle] mustHandleDoubleClickAtLocation:at];
	return NO;
}

- (BOOL)gestureRecognizer:(NSGestureRecognizer *)recognizer shouldAttemptToRecognizeWithEvent:(NSEvent *)event
{
	if ([event type] != 1)	/* NSEventTypeLeftMouseDown */
		return YES;
	id controller = [[self displayBundle] quickLookViewController];
	if ([[self displayBundle] canSelectText])
		return NO;
	CGPoint at = [[[self displayBundle] quickLookView] convertPoint:[event locationInWindow] fromView:nil];
	if ([controller hasOverlayControlAtPoint:at])
		return NO;
	return ![controller hasTimeControlsAtLocation:at];
}

- (NSURL *)draggedURL
{
	return [[self preview] url];
}

- (CGRect)sourceFrame
{
	return [self displayBundle] ? [[self displayBundle] quickLookFrame] : (CGRect){ { 0, 0 }, { 0, 0 } };
}

- (void)getImageRepresentationWithFrame:(CGRect)frame completion:(void (^)(CGImageRef, CGRect))completion
{
	[[self displayBundle] getImageRepresentationWithFrame:frame completion:^(CGImageRef image, CGRect imageFrame) {
		completion(image, imageFrame);
	}];
}

- (void)disableHDRUpdates
{
	[[self displayBundle] disableHDRUpdates];
}

- (void)reenableHDRUpdatesWithAnimationDuration:(double)duration
{
	[[self displayBundle] reenableHDRUpdatesWithAnimationDuration:duration];
}

- (void)animateEDRToMatchViewSize:(CGSize)size duration:(double)duration
{
	[[self displayBundle] animateEDRToMatchViewSize:size duration:duration];
}

- (id)pasteboardWriter
{
	return [[self preview] url];
}

+ (NSSet *)keyPathsForValuesAffectingTouchBar
{
	return [NSSet setWithObject:@"displayBundle.touchBar"];
}

- (id)touchBar
{
	return [[self displayBundle] touchBar];
}

- (void)loadPreviewWithPreview:(QLPreview *)preview displayBundleID:(NSString *)bundleID size:(NSValue *)size sandboxToken:(NSString *)token
    properties:(NSDictionary *)properties hints:(NSDictionary *)hints reply:(void (^)(NSDictionary *))reply
{
	[self setPreview:preview];
	[self setInitialActivity:[[hints objectForKeyedSubscript:QLDisplayBundleHintActivity] integerValue]];
	[self setSaveMode:[[hints objectForKeyedSubscript:QLDisplayBundleHintSaveMode] integerValue]];
	[self setNeedsToGuessOptimalSize:[[hints objectForKeyedSubscript:QLDisplayBundleHintGuessOptimalSize] boolValue]];
	Class loader = NSClassFromString(@"QLDisplayBundleLoader");
	if ([loader useBlankDisplayBundleForPerformanceTesting])
		bundleID = @"com.apple.qldisplay.Blank";
	[self setDisplayBundle:[[loader sharedLoader] displayBundleForPreview:preview owner:self forcedDisplayBundleID:bundleID]];
	[self setSandboxToken:token];
	[self updateProperties:properties];
	[self loadWithHints:hints];
	id constraints = [[self displayBundle] sizingConstraints];
	if (constraints) {
		id key = @"sizingConstraints";
		reply([NSDictionary dictionaryWithObjects:&constraints forKeys:&key count:1]);
	} else {
		reply([NSDictionary dictionary]);
	}
}

- (void)reloadPreview:(QLPreview *)preview sandboxToken:(NSString *)token hints:(NSDictionary *)hints
{
	[[self preview] updateWithPreview:preview];
	[CATransaction begin];
	[CATransaction setDisableActions:YES];
	[self setSandboxToken:token];
	[self reloadWithHints:hints];
	[CATransaction commit];
}

- (void)changeActivationState:(int)state
{
	if (state == 2)
		[self activate];
	else if (state == 4)
		[self deactivate];
	else if (state == 8)
		[self discard];
}

- (void)setRemoteProperties:(NSDictionary *)properties updatedPropertiesReply:(void (^)(NSDictionary *))reply
{
	reply([self updateProperties:properties]);
}

- (void)getRemotePropertiesWithReply:(void (^)(NSDictionary *))reply
{
	reply([self _displayBundlePropertiesToForward]);
}

/* lays the content out at another size and mode for a moment, reports the properties the bundle has there, and puts everything back */
- (void)getRemotePropertiesAtSize:(NSValue *)size forPreviewMode:(NSNumber *)mode updatedPropertiesReply:(void (^)(NSDictionary *))reply
{
	CGRect oldFrame = [self contentView] ? [[self contentView] frame] : (CGRect){ { 0, 0 }, { 0, 0 } };
	CGRect newFrame = { { 0, 0 }, [size sizeValue] };
	int oldMode = [self previewMode];
	[[self view] removeConstraints:[self contentViewConstraints]];
	NSLayoutConstraint *width = [[[self contentView] widthAnchor] constraintEqualToConstant:newFrame.size.width];
	NSLayoutConstraint *height = [[[self contentView] heightAnchor] constraintEqualToConstant:newFrame.size.height];
	[[self contentView] setFrame:newFrame];
	[width setActive:YES];
	[height setActive:YES];
	[[self displayBundle] setQuickLookFrame:newFrame];
	[self setPreviewMode:[mode intValue]];
	reply([self _displayBundlePropertiesToForward]);
	[width setActive:NO];
	[height setActive:NO];
	[[self contentView] setFrame:oldFrame];
	[[self displayBundle] setQuickLookFrame:oldFrame];
	[self setPreviewMode:oldMode];
	[[self view] addConstraints:[self contentViewConstraints]];
}

- (void)willOpen
{
	if (!NSEqualRects([self displayBundle] ? [[self displayBundle] quickLookFrame] : (CGRect){ { 0, 0 }, { 0, 0 } }, [self bounds])) {
		QLLog(_os_log_impl, 1, QL_LOG_TYPE_INFO, "predicted content frame for panel was incorrect");
		[[self displayBundle] setQuickLookFrame:[self bounds]];
	}
	[[self displayBundle] willOpen];
}

- (void)didOpen
{
	[[self displayBundle] didOpen];
}

- (void)refreshSynchronously
{
	[[self displayBundle] refreshSynchronously];
}

- (void)showOverlayControls:(BOOL)show
{
	[[self displayBundle] showOverlayControls:show withOverlayController:nil];
}

- (void)setOverlayControlOverlayFrame:(NSValue *)overlay rollOverFrame:(NSValue *)rollOver
{
	CGRect zero = { { 0, 0 }, { 0, 0 } };
	[(NSObject *)[self displayBundle] setOverlayControlOverlayFrame:overlay ? [overlay rectValue] : zero rollOverFrame:rollOver ? [rollOver rectValue] : zero];
}

- (void)generateThumbnailForPage:(NSInteger)page withMaxSize:(NSValue *)size resultReply:(void (^)(NSData *, NSDictionary *))reply
{
	if (![self displayBundle]) {
		reply(nil, nil);
		return;
	}
	[[self displayBundle] generateThumbnailForPage:page maxSize:[size sizeValue] completionBlock:^(CGImageRef image) {
		NSDictionary *properties = nil;
		NSData *data = image_data(image, &properties);
		reply(data, properties);
	}];
}

- (void)getImageRepresentation:(NSValue *)frame reply:(void (^)(NSData *, NSDictionary *, NSValue *))reply
{
	if (![self displayBundle]) {
		reply(nil, nil, frame);	/* Apple passes the frame through in the third place */
		return;
	}
	CGRect zero = { { 0, 0 }, { 0, 0 } };
	[[self displayBundle] getImageRepresentationWithFrame:frame ? [frame rectValue] : zero completion:^(CGImageRef image, CGRect imageFrame) {
		NSDictionary *properties = nil;
		NSData *data = image_data(image, &properties);
		reply(data, properties, [NSValue valueWithRect:imageFrame]);
	}];
}

- (void)zoomWithAction:(NSInteger)action
{
	[[self displayBundle] zoomWithAction:action];
}

- (void)copy:(id)sender
{
	[[self displayBundle] copy:sender];
}

- (void)selectAll:(id)sender
{
	[[self displayBundle] selectAll:sender];
}

/* the display bundle's properties the host is told about */
- (NSSet *)_propertiesToForward
{
	return [NSSet setWithObjects:@"numberOfPages", @"currentPage", @"totalScroll", @"totalHorizontalScroll", @"hasAudio", @"volume", @"pageDisplay",
	    @"defaultPageThumbnailRatio", @"backgroundStyle", @"showScrollerToChangePages", @"canBeReused", @"prefersLocalEventLoop", @"openingApplicationInfo",
	    @"displayFlags", @"sizingConstraints", @"customDisplayName", @"navigationControls", @"autoplay", @"needsTimeControl", @"fullyLoaded", @"scalable",
	    @"launchURL", @"keepThumbnailUnderInlinePreview", @"invalidModes", @"visualSearchSupported", @"inVisualSearch", @"visualSearchSymbolName",
	    @"markupSupported", @"inMarkup", @"documentDirty", @"trimmingSupported", @"isTrimming", @"duration", @"opaqueFrame", @"contentFrame", @"playing",
	    @"isExporting", @"rotateSupported", @"shareItemURL", @"supportsZoomActions", @"hasActiveTextSelection", @"contentHasHDR", @"contentsEDRStrength", nil];
}

- (NSSet *)_fullscreenPropertiesToForward
{
	return [NSSet setWithObject:@"currentTime"];
}

- (void)_startObserving
{
	for (NSString *key in [self _propertiesToForward]) {
		/* the two frames are read again from the controller when they change; the others are taken from the change (NSKeyValueObservingOptionNew) */
		NSUInteger options = [key isEqualToString:@"contentFrame"] || [key isEqualToString:@"opaqueFrame"] ? 0 : 1;
		[_displayBundle addObserver:self forKeyPath:key options:options context:0];
	}
	if ([self previewMode] == 3)
		[self _startObservingForFullScreen];
}

- (void)_startObservingForFullScreen
{
	if ([self observingPropertiesForFullscreen])
		return;
	[_displayBundle addObserver:self forKeyPath:@"currentTime" options:1 context:0];
	[self setObservingPropertiesForFullscreen:YES];
}

- (void)_stopObserving
{
	for (NSString *key in [self _propertiesToForward])
		[_displayBundle removeObserver:self forKeyPath:key];
	if ([self previewMode] == 3)
		[self _stopObservingForFullScreen];
}

- (void)_stopObservingForFullScreen
{
	if (![self observingPropertiesForFullscreen])
		return;
	[self setObservingPropertiesForFullscreen:NO];
	[_displayBundle removeObserver:self forKeyPath:@"currentTime"];
}

- (void)_setupUpdatedPropertiesDictionaryIfNecessary
{
	if (![self updatedProperties])
		[self setUpdatedProperties:[[NSMutableDictionary alloc] init]];
}

- (void)observeValueForKeyPath:(NSString *)keyPath ofObject:(id)object change:(NSDictionary *)change context:(void *)context
{
	if (![[self _propertiesToForward] containsObject:keyPath] && ![[self _fullscreenPropertiesToForward] containsObject:keyPath]) {
		[super observeValueForKeyPath:keyPath ofObject:object change:change context:context];
		return;
	}
	if ([[self propertiesBeingUpdated] objectForKey:keyPath])
		return;	/* the host set it: do not send it back */
	[self _setupUpdatedPropertiesDictionaryIfNecessary];
	id value = [keyPath isEqualToString:@"contentFrame"] || [keyPath isEqualToString:@"opaqueFrame"] ?
	    [self valueForKey:keyPath] : [change objectForKey:NSKeyValueChangeNewKey];
	if (value)
		[[self updatedProperties] setObject:value forKey:keyPath];
	if (![self updatingPropertiesFromHost]) {
		[[self class] cancelPreviousPerformRequestsWithTarget:self selector:@selector(sendUpdatedPropertiesToHost) object:nil];
		[self performSelector:@selector(sendUpdatedPropertiesToHost) withObject:nil afterDelay:0];
	}
}

- (void)sendUpdatedPropertiesToHost
{
	NSMutableDictionary *properties = [self updatedProperties];
	if (!properties)
		return;
	[self setUpdatedProperties:nil];
	[(id<QLUIServiceHostViewControllerProtocol>)[self uiServiceHostViewController] updateProperties:properties];
}

- (id)uiServiceHostViewController
{
	return [self hostViewController];
}

- (CGRect)contentFrame
{
	return [self displayBundle] ? [[self displayBundle] contentFrame] : (CGRect){ { 0, 0 }, { 0, 0 } };
}

- (CGRect)opaqueFrame
{
	return [self displayBundle] ? [[self displayBundle] opaqueFrame] : (CGRect){ { 0, 0 }, { 0, 0 } };
}

- (CGRect)borderFrame
{
	return [self displayBundle] ? [[self displayBundle] borderFrame] : (CGRect){ { 0, 0 }, { 0, 0 } };
}

- (BOOL)isSaving
{
	return NO;
}

/* the host's properties go to the controller or the bundle; returns what changed in the bundle because of them */
- (NSDictionary *)updateProperties:(NSDictionary *)properties
{
	[self setUpdatingPropertiesFromHost:YES];
	[[self class] cancelPreviousPerformRequestsWithTarget:self selector:@selector(sendUpdatedPropertiesToHost) object:nil];
	QLLog(_os_log_debug_impl, 5, QL_LOG_TYPE_DEBUG, "updateProperties: %@", properties);
	[self setPropertiesBeingUpdated:properties];
	[self _setupUpdatedPropertiesDictionaryIfNecessary];
	[properties enumerateKeysAndObjectsUsingBlock:^(id key, id value, BOOL *stop) {
		if ([key isEqualToString:@"mode"])
			[self setPreviewMode:[[properties objectForKey:@"mode"] intValue]];
		else if ([key isEqualToString:@"saveMode"])
			[self setSaveMode:[[properties objectForKey:@"saveMode"] integerValue]];
		else if ([key isEqualToString:@"flavor"])
			[self setFlavor:[[properties objectForKey:@"flavor"] intValue]];
		else if ([key isEqualToString:@"isWindowKey"])
			[self setIsWindowKey:[[properties objectForKey:@"isWindowKey"] boolValue]];
		else if ([key isEqualToString:@"isAppHDRSuppressed"])
			[self setIsAppHDRSuppressed:[[properties objectForKey:@"isAppHDRSuppressed"] boolValue]];
		else if ([key isEqualToString:@"previewStatus"])
			[self setPreviewStatus:[[properties objectForKey:@"previewStatus"] intValue]];
		else
			[[self displayBundle] setValue:value forKey:key];
	}];
	NSDictionary *updated = [self updatedProperties];
	[self setPropertiesBeingUpdated:nil];
	[self setUpdatedProperties:nil];
	[self setUpdatingPropertiesFromHost:NO];
	return updated;
}

- (void)_consumeSandboxToken
{
	if (![self sandboxToken])
		return;
	QLLog(_os_log_debug_impl, 12, QL_LOG_TYPE_DEBUG, "Consuming token for file %@", [[self displayBundle] URL]);
	if ([self sandboxHandle])
		QLSandboxReleaseHandle([self sandboxHandle]);
	[self setSandboxHandle:sandbox_extension_consume([[self sandboxToken] UTF8String])];
	if ([self sandboxHandle] <= 0)
		QLLog(_os_log_error_impl, 12, QL_LOG_TYPE_ERROR, "Error consuming sandbox token (%s) for preview request %@, it will probably fail",
		    strerror(errno), [[self displayBundle] URL]);
}

- (void)loadWithHints:(NSDictionary *)hints
{
	[self _consumeSandboxToken];
	[[self displayBundle] setQuickLookFrame:[self bounds]];
	int status = [(NSObject *)[self displayBundle] loadWithHints:hints];
	if (status == 0)
		[self displayBundleDidLoad:[self displayBundle]];
	else if (status == 1)
		[self displayBundleFailedToLoad:[self displayBundle] withError:nil];
	else if (status == 2)
		[self _displayBundleLoadingAsync:[self displayBundle]];
}

- (void)reloadWithHints:(NSDictionary *)hints
{
	[self _consumeSandboxToken];
	if ([(NSObject *)[self displayBundle] loadWithHints:hints] == 1)
		QLLog(_os_log_error_impl, 1, QL_LOG_TYPE_ERROR, "Reloading %@ failed, this case is not handled correctly", [self displayBundle]);
}

- (void)_cleanup
{
	int visibility = [[self displayBundle] visibility];
	if (visibility == 2)
		[[self displayBundle] setVisibility:4];
	if (visibility == 2 || visibility == 4)
		[[self displayBundle] setVisibility:8];
	if (visibility == 2 || visibility == 4 || visibility == 8)
		[[self displayBundle] setVisibility:1];
	if ([self state] == 2) {
		[self deactivate];
		return;
	}
	if ([self state] == 1) {
		[self discard];
		return;
	}
	if ([self sandboxHandle]) {
		QLSandboxReleaseHandle([self sandboxHandle]);
		[self setSandboxHandle:0];
	}
}

- (void)activate
{
	[self setState:2];
	[[self displayBundle] activate];
	[self _startObserving];
}

- (void)deactivate
{
	[self setState:4];
	[[self displayBundle] deactivate];
	[self _stopObserving];
}

- (void)discard
{
	[self setState:8];
	[[self displayBundle] discard];
}

- (void)setPreviewMode:(int)mode
{
	if (_previewMode == 3)
		[self _stopObservingForFullScreen];
	_previewMode = mode;
	if ([self previewMode] == 3 && [self state] == 2)
		[self _startObservingForFullScreen];
	[[self displayBundle] modeDidChange];
}

- (void)setPreviewStatus:(int)status
{
	if (_previewStatus == status)
		return;
	_previewStatus = status;
	[[self displayBundle] previewStatusDidChange];
}

- (void)setIsWindowKey:(BOOL)key
{
	if (_isWindowKey == key)
		return;
	_isWindowKey = key;
	[[self displayBundle] windowKeyDidChange];
}

- (void)setIsAppHDRSuppressed:(BOOL)suppressed
{
	if (_isAppHDRSuppressed == suppressed)
		return;
	_isAppHDRSuppressed = suppressed;
	[[self displayBundle] appHDRSuppressionDidChange];
}

/* ---- the display bundle's owner (QLDisplayBundleOwner) ---- */

- (CGRect)bounds
{
	double width = [self view] ? [[self view] frame].size.width : 0;
	double height = [self view] ? [[self view] frame].size.height : 0;
	return (CGRect){ { 0, 0 }, { width, height } };
}

- (NSEdgeInsets)visualMargins
{
	return (NSEdgeInsets){ 0, 0, 0, 0 };
}

- (double)backingScaleFactor
{
	return [[[self view] window] backingScaleFactor];
}

- (id)screen
{
	return [[[self view] window] screen];
}

- (id)window
{
	return [[self view] window];
}

- (BOOL)windowSupportsRemoteViews { return YES; }
- (id)currentURL { return nil; }
- (BOOL)allowsAlerts { return NO; }
- (BOOL)isRemote { return YES; }
- (BOOL)tracksMouseMovements { return NO; }
- (void)setTracksMouseMovements:(BOOL)tracks {}
- (void)startWatchingURL:(NSURL *)url {}
- (void)stopWatchingURL:(NSURL *)url {}
- (BOOL)shouldOpenURL:(NSURL *)url { return NO; }
- (void)openExternalURL:(NSURL *)url {}

- (NSView *)viewForEvent:(NSEvent *)event
{
	CGPoint at = [event locationInWindow];
	return [[[self displayBundle] quickLookView] hitTest:at];
}

- (CGPoint)locationForEvent:(NSEvent *)event
{
	return [event locationInWindow];
}

- (CGRect)convertRectToScreen:(CGRect)rect
{
	CGRect inWindow = [[self view] convertRect:rect toView:nil];
	return [[[self view] window] convertRectToScreen:inWindow];
}

- (CGPoint)convertPointToScreen:(CGPoint)point
{
	CGPoint inWindow = [[self view] convertPoint:point toView:nil];
	return [[[self view] window] convertRectToScreen:(CGRect){ inWindow, { 0, 0 } }].origin;
}

- (CGRect)convertRectFromScreen:(CGRect)rect
{
	CGRect inWindow = [[[self view] window] convertRectFromScreen:rect];
	return [[self view] convertRect:inWindow fromView:nil];
}

- (CGPoint)convertPointFromScreen:(CGPoint)point
{
	CGPoint inWindow = [[[self view] window] convertRectFromScreen:(CGRect){ point, { 0, 0 } }].origin;
	return [[self view] convertPoint:inWindow fromView:nil];
}

- (void)doubleClickOnPreviewContent
{
	[[self hostViewController] doubleClickOnPreviewContent];
}

- (void)updateFullScreenFromMagnification:(double)magnification
{
	[[self hostViewController] updateFullScreenFromMagnification:magnification];
}

- (void)displayBundleDidLoad:(QLDisplayBundle *)bundle
{
	[NSAnimationContext beginGrouping];
	__weak QLUIServiceViewController *weakSelf = self;
	[[NSAnimationContext currentContext] setCompletionHandler:^{
		QLUIServiceViewController *controller = weakSelf;
		NSDictionary *properties = [controller _displayBundlePropertiesToForward];
		id host = [controller uiServiceHostViewController];
		if (host)
			[host previewLoaded:properties];
		else
			QLLog(_os_log_error_impl, 5, QL_LOG_TYPE_ERROR, "cant get remote view proxy after loading display bundle %@", [controller displayBundle]);
	}];
	if ([(id)bundle markupSupported] && [self initialActivity] == 1) {
		[[(id)bundle quickLookViewController] enterMarkupWithSaveInPlace:[self saveMode] != 2];
	} else if ([(id)bundle trimmingSupported] && [self initialActivity] == 2) {
		dispatch_after(dispatch_time(0, 100000000), dispatch_get_main_queue(), ^{
			[(id)bundle beginTrim];
		});
	} else if ([self initialActivity] == 3) {
		[(id)bundle beginVisualSearch];
	}
	/* a view that is not in a window yet is put there; one that is only gets its frame */
	if ([[[self displayBundle] quickLookView] window])
		[self _updateDisplayBundleWithOptimalInitialFrame:bundle];
	else
		[self _addDisplayBundleViewToHeirarchy:bundle];
	[NSAnimationContext endGrouping];
}

- (void)_displayBundleLoadingAsync:(id)bundle
{
	if ([[bundle displayBundleID] isEqualToString:kQLDisplayBundleMovie])
		[self _addDisplayBundleViewToHeirarchy:bundle];
}

- (void)_updateDisplayBundleWithOptimalInitialFrame:(id)bundle
{
	if ([self previewMode] != 5 || ![self needsToGuessOptimalSize]) {
		[bundle setQuickLookFrame:[self bounds]];
		return;
	}
	CGSize current = [self view] ? [[self view] bounds].size : (CGSize){ 0, 0 };
	CGSize optimal = [NSClassFromString(@"QLPreviewSizingUtils") optimalContentSizeForDisplayable:bundle currentSize:current minSize:NSZeroSize
	    adaptToScreen:[self previewMode] == 5 screen:[[[self view] window] screen]];
	[[self displayBundle] setQuickLookFrame:(CGRect){ { 0, 0 }, optimal }];
	QLLog(_os_log_debug_impl, 1, QL_LOG_TYPE_DEBUG, "remote preview guessed optimal size %@ for preview of %@", NSStringFromSize(optimal), [[self preview] url]);
	[self setNeedsToGuessOptimalSize:NO];
}

- (void)_addDisplayBundleViewToHeirarchy:(id)bundle
{
	id layer = [bundle quickLookLayer];
	id controller = [bundle quickLookViewController];
	NSView *view;
	if (controller) {
		view = [controller view];
	} else if (layer) {
		view = [[NSView alloc] initWithFrame:[self bounds]];
		[view setWantsLayer:YES];
		[view setLayer:layer];
	} else {
		view = [bundle quickLookView];
	}
	[self _updateDisplayBundleWithOptimalInitialFrame:bundle];
	[self setContentView:view];
	[[self view] addSubview:view];
}

- (NSDictionary *)_displayBundlePropertiesToForward
{
	NSSet *keys = [self _propertiesToForward];
	NSMutableDictionary *properties = [[NSMutableDictionary alloc] initWithCapacity:[keys count]];
	for (NSString *key in keys) {
		id value = [[self displayBundle] valueForKey:key];
		if (value)
			[properties setObject:value forKey:key];
	}
	return properties;
}

- (void)_reloadWithDisplayBundleID:(NSString *)bundleID hints:(NSDictionary *)hints
{
	[[self displayBundle] setPreview:nil];
	id bundle = [[NSClassFromString(@"QLDisplayBundleLoader") sharedLoader] displayBundleForPreview:[self preview] owner:self forcedDisplayBundleID:bundleID];
	[[self displayBundle] discard];
	[self setDisplayBundle:bundle];
	[self loadWithHints:hints];
}

- (void)displayBundleDidMismatchLoading:(QLDisplayBundle *)bundle withHints:(NSDictionary *)hints expectedDisplayBundleID:(NSString *)expected
{
	dispatch_async(dispatch_get_main_queue(), ^{
		[self _reloadWithDisplayBundleID:expected hints:hints];
	});
}

- (void)displayBundleFailedToLoad:(QLDisplayBundle *)bundle withError:(NSError *)error
{
	if (error && [error code] == 1)
		[[self uiServiceHostViewController] previewNeedsPassword];
	else
		[self _desistWithExpectedDisplayBundleID:kQLDisplayBundleGeneric error:error];
}

- (void)_desistWithExpectedDisplayBundleID:(NSString *)expected error:(NSError *)error
{
	[[self uiServiceHostViewController] remoteDesisted:[self preview] displayBundle:expected error:error];
}

- (void)displayBundleDidDesistRemote:(QLDisplayBundle *)bundle expectedDisplayBundleID:(NSString *)expected
{
	[self _desistWithExpectedDisplayBundleID:expected error:nil];
}

- (void)displayBundle:(QLDisplayBundle *)bundle requestReloadAndFallbackWithError:(NSError *)error
{
	if (![NSClassFromString(@"QLDisplayBundle") errorShouldFallbackToGenericPreview:error])
		[[NSException exceptionWithName:NSInternalInconsistencyException reason:@"This can only happen in the client process" userInfo:nil] raise];
	[self _desistWithExpectedDisplayBundleID:kQLDisplayBundleGeneric error:error];
}

- (void)displayBundleSizingUpdated:(QLDisplayBundle *)bundle
{
	dispatch_async(dispatch_get_main_queue(), ^{
		[[self uiServiceHostViewController] sizingUpdated];
	});
}

- (void)displayBundleCustomTitleUpdated:(QLDisplayBundle *)bundle {}

/* where markup saves edits, made on first use */
- (NSURL *)savedCopyURL
{
	if (!_savedCopyURL) {
		NSError *error = nil;
		_savedCopyURL = [NSClassFromString(@"QLEditingUtils") temporaryUniqueFileForReplacingURL:[[self preview] url] error:&error];
		if (!_savedCopyURL || error)
			QLLog(_os_log_error_impl, 3, QL_LOG_TYPE_ERROR, "failed to create temporary url to save edits for %@: %@", [[self preview] url], error);
	}
	return _savedCopyURL;
}

- (void)rotate:(NSInteger)direction withSandboxToken:(NSString *)token
{
	[self setSandboxToken:token];
	[self _consumeSandboxToken];
	[[self displayBundle] rotate:direction];
}

- (void)shouldEnterMarkup:(void (^)(BOOL))reply
{
	[[[self displayBundle] quickLookViewController] shouldEnterMarkup:reply];
}

- (void)enterMarkupWithSandboxToken:(NSString *)token saveInPlace:(BOOL)saveInPlace
{
	[self setSandboxToken:token];
	[self _consumeSandboxToken];
	[[[self displayBundle] quickLookViewController] enterMarkupWithSaveInPlace:saveInPlace];
}

- (void)exitMarkup:(NSInteger)mode completion:(void (^)(BOOL))completion
{
	BOOL needsSave = NO;
	[[self displayBundle] teardownMarkup:mode needsSave:&needsSave];
	if (completion)
		completion(needsSave);
}

- (void)didEnterMarkup
{
	[[self displayBundle] didEnterMarkup];
}

- (void)displayBundleDidCancelMarkup:(QLDisplayBundle *)bundle
{
	[self exitMarkup:2 completion:^(BOOL needsSave) {
		[[self uiServiceHostViewController] serviceDidCancelMarkup];
	}];
}

- (void)displayBundle:(QLDisplayBundle *)bundle didSaveEdit:(BOOL)saved toURL:(NSURL *)url
{
	NSString *token = [self _createSandboxTokenForURL:url];
	NSSecurityScopedURLWrapper *wrapper = [[NSSecurityScopedURLWrapper alloc] initWithURL:url readonly:YES];
	if ([NSThread isMainThread])
		[[self uiServiceHostViewController] didSaveEdit:saved toURL:wrapper sandboxToken:token];
	else
		dispatch_async(dispatch_get_main_queue(), ^{
			[[self uiServiceHostViewController] didSaveEdit:saved toURL:wrapper sandboxToken:token];
		});
}

- (void)revertMarkup:(void (^)(void))completion
{
	[[[self displayBundle] quickLookViewController] revertMarkup];
	if (completion)
		completion();
}

- (void)promptSaveForClose
{
	[[[self displayBundle] quickLookViewController] promptSaveForCloseWithCloseHandler:^{
		[[self uiServiceHostViewController] closePanel:2];
	}];
}

- (void)displayBundleExitModalEditingSession:(QLDisplayBundle *)bundle
{
	[[self uiServiceHostViewController] closePanel:0];
}

- (void)displayBundle:(QLDisplayBundle *)bundle didEditPage:(NSInteger)page
{
	[[self uiServiceHostViewController] pageUpdatedContent:page];
}

- (void)beginTrimmingWithSandboxToken:(NSString *)token
{
	if ([self previewMode] != 5) {
		QLLog(_os_log_error_impl, 3, QL_LOG_TYPE_ERROR, "attempted to trim movie outside of panel mode");
		return;
	}
	[self setSandboxToken:token];
	[self _consumeSandboxToken];
	[[self displayBundle] beginTrim];
}

- (void)commitTrim
{
	[[self displayBundle] commitTrim];
}

- (void)revertTrim
{
	[[self displayBundle] revertTrim];
}

- (void)displayBundle:(QLDisplayBundle *)bundle didShowScreentimeLockout:(BOOL)shown
{
	[[self uiServiceHostViewController] didShowScreentimeLockout:shown withPolicy:[(id)bundle currentScreentimePolicy]];
}

- (void)beginVisualSearch
{
	[[self displayBundle] beginVisualSearch];
}

- (void)endVisualSearch
{
	[[self displayBundle] endVisualSearch];
}

- (void)setBundleAppearanceName:(NSString *)name
{
	[[self displayBundle] set_QLBundleAppearance:[NSAppearance appearanceNamed:name]];
}

- (void)magnifyWithEvent:(NSEvent *)event
{
	if (![[self displayBundle] hasDisplayFlag:1])
		return;
	double magnification = [event magnification];
	if (magnification * [self cumulativeMagnification] < 0)	/* the direction turned: start again */
		[self setCumulativeMagnification:0];
	[self setCumulativeMagnification:[self cumulativeMagnification] + magnification];
	double threshold = [NSEvent standardMagnificationThreshold];
	if ([self cumulativeMagnification] <= -threshold || [self cumulativeMagnification] >= threshold) {
		[[self hostViewController] updateFullScreenFromMagnification:magnification];
		[self setCumulativeMagnification:0];
	}
}

- (NSString *)_createSandboxTokenForURL:(NSURL *)url
{
	NSString *token = QLSandboxTokenCreateFileRead(url);
	if (token)
		QLLog(_os_log_debug_impl, 12, QL_LOG_TYPE_DEBUG, "Created did save token for file %@", url);
	return token;
}
@end
