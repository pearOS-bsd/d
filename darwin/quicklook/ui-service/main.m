/* main of the Quick Look UI service (ViewBridge's application loop, which makes the view controllers the host asks for by class name), its XPC interfaces and the
 * toolbar controller of the markup mode.  See QLUIService.h.  BSD-2-Clause. */
#import "QLUIService.h"

static NSSet *QLExpectedClassesForPropertiesDictionaries(void)
{
	static NSSet *classes;
	static dispatch_once_t once;
	dispatch_once(&once, ^{
		classes = [NSSet setWithObjects:[NSDictionary class], [NSArray class], [NSNumber class], [NSValue class], [NSString class], [NSURL class],
		    [NSURLRequest class], [NSMutableURLRequest class], [NSNull class], nil];
	});
	return classes;
}

NSXPCInterface *QLUIServiceHostInterface(void)
{
	NSXPCInterface *i = [NSXPCInterface interfaceWithProtocol:@protocol(QLUIServiceHostViewControllerProtocol)];
	[i setClasses:QLExpectedClassesForPropertiesDictionaries() forSelector:@selector(previewLoaded:) argumentIndex:0 ofReply:NO];
	[i setClasses:QLExpectedClassesForPropertiesDictionaries() forSelector:@selector(updateProperties:) argumentIndex:0 ofReply:NO];
	return i;
}

NSXPCInterface *QLUIServiceInterface(void)
{
	NSXPCInterface *i = [NSXPCInterface interfaceWithProtocol:@protocol(QLUIServiceViewControllerProtocol)];
	SEL load = @selector(loadPreviewWithPreview:displayBundleID:size:sandboxToken:properties:hints:reply:);
	[i setClasses:QLExpectedClassesForPropertiesDictionaries() forSelector:load argumentIndex:0 ofReply:YES];
	[i setClasses:QLExpectedClassesForPropertiesDictionaries() forSelector:load argumentIndex:4 ofReply:NO];
	[i setClasses:QLExpectedClassesForPropertiesDictionaries() forSelector:load argumentIndex:5 ofReply:NO];
	[i setClasses:QLExpectedClassesForPropertiesDictionaries() forSelector:@selector(setRemoteProperties:updatedPropertiesReply:) argumentIndex:0 ofReply:YES];
	[i setClasses:QLExpectedClassesForPropertiesDictionaries() forSelector:@selector(getRemotePropertiesWithReply:) argumentIndex:0 ofReply:YES];
	[i setClasses:QLExpectedClassesForPropertiesDictionaries() forSelector:@selector(getRemotePropertiesAtSize:forPreviewMode:updatedPropertiesReply:) argumentIndex:0 ofReply:YES];
	return i;
}

NSXPCInterface *QLUIServiceEditToolbarInterface(void)
{
	return [NSXPCInterface interfaceWithProtocol:@protocol(QLUIServiceEditToolbarViewControllerProtocol)];
}

@implementation QLUIServiceEditToolbarViewController {
	BOOL _allowKeyForPopover;
}
@synthesize allowKeyForPopover = _allowKeyForPopover;

- (BOOL)canBecomeKey
{
	return self.allowKeyForPopover;
}

- (void)loadView
{
	CGSize size = [NSClassFromString(@"MarkupViewController") minimumToolbarSize];
	[self setView:[[NSView alloc] initWithFrame:(CGRect){ { 0, 0 }, size }]];
	[[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(popoverOpening:) name:NSPopoverWillShowNotification object:nil];
	[[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(popoverClosing:) name:NSPopoverWillCloseNotification object:nil];
}

- (void)popoverOpening:(NSNotification *)note
{
	id popover = [note object];
	if (![popover isKindOfClass:[NSPopover class]])
		return;
	if ([popover positioningWindow] == [[self view] window])
		[self setAllowKeyForPopover:YES];
}

- (void)popoverClosing:(NSNotification *)note
{
	[self setAllowKeyForPopover:NO];
}

- (void)viewDidLoad
{
	[super viewDidLoad];
}

- (void)setupMarkupToolbarFromServiceViewControllerWithID:(NSString *)identifier
{
	QLUIServiceViewController *preview = [QLUIServiceViewController serviceViewControllerFromID:identifier];
	id markup = [[preview.displayBundle quickLookViewController] markupController];
	NSView *toolbar = [[[markup markupViewController] annotationController] toolbarView];
	NSView *view = [self view];
	if (toolbar) {
		[view addSubview:toolbar];
		id constraints[2] = {
			[[toolbar centerYAnchor] constraintEqualToAnchor:[[self view] centerYAnchor]],
			[[toolbar widthAnchor] constraintEqualToAnchor:[[self view] widthAnchor]],
		};
		[NSLayoutConstraint activateConstraints:[NSArray arrayWithObjects:constraints count:2]];
	} else {
		[[[preview.displayBundle quickLookViewController] markupController] setToolbarParentViewNeedingUpdate:view];
	}
}

- (id)exportedInterface
{
	return QLUIServiceEditToolbarInterface();
}

- (void)dealloc
{
	[[NSNotificationCenter defaultCenter] removeObserver:self];
}
@end

int main(int argc, const char **argv)
{
	int status = 1;
	void *pool = objc_autoreleasePoolPush();
	@try {
		status = NSViewServiceApplicationMain(argc, argv);
	} @catch (NSException *e) {
		NSLog(@"caught %@: '%@' with user dictionary %@ and call stack %@", [e name], [e reason], [e userInfo], [e callStackSymbols]);
	}
	objc_autoreleasePoolPop(pool);
	return status;
}
