/* com.apple.quicklook.QuickLookUIService of pearOS: the view service behind QLPreviewPanel.  Class, method and XPC protocol names are the ones of Apple's program of
 * macOS 26.7.2 (x86_64), because the host (QuickLookUI), ViewBridge and the display bundles look for them; protocol type encodings were read at run time with
 * _protocol_getMethodTypeEncoding, method encodings with otool.  The panel's contents are made by QuickLookUI's display bundles, as on a Mac.  The declarations
 * below are of private API of QuickLook, QuickLookUI, ViewBridge and MarkupUI.  BSD-2-Clause. */
#ifndef PEAR_QL_UI_SERVICE_H
#define PEAR_QL_UI_SERVICE_H
#include "objc-min.h"

@class NSURL, NSValue, NSEvent, NSView, NSScreen, NSWindow, QLPreview, QLDisplayBundle, NSSecurityScopedURLWrapper, NSAppearance, NSLayoutAnchor, NSLayoutConstraint;

typedef struct CGImage *CGImageRef;
typedef const struct __CFDictionary *CFDictionaryRef;
typedef long dispatch_once_t;
Class NSClassFromString(NSString *name);
typedef unsigned long long dispatch_time_t;
void dispatch_once(dispatch_once_t *, void (^)(void));
void dispatch_async(dispatch_queue_t, void (^)(void));
void dispatch_after(dispatch_time_t, dispatch_queue_t, void (^)(void));
dispatch_time_t dispatch_time(dispatch_time_t, long long);
NSData *dispatch_data_create(const void *, size_t, dispatch_queue_t, void (^)(void)) __attribute__((ns_returns_retained));
extern void (^const _dispatch_data_destructor_vm_deallocate)(void);
void *objc_autoreleasePoolPush(void);
void objc_autoreleasePoolPop(void *);
long sandbox_extension_consume(const char *token);
int *__error(void);
#define errno (*__error())
char *strerror(int e);

/* os_log: the logging handles are QuickLook's (qlLogHandles, made by QLInitLogging), the format buffer is the compiler's */
typedef struct os_log_s *os_log_t;
extern char __dso_handle;
extern os_log_t qlLogHandles[];
void QLInitLogging(void);
BOOL os_log_type_enabled(os_log_t, uint8_t);
void _os_log_impl(void *, os_log_t, uint8_t, const char *, uint8_t *, uint32_t);
void _os_log_debug_impl(void *, os_log_t, uint8_t, const char *, uint8_t *, uint32_t);
void _os_log_error_impl(void *, os_log_t, uint8_t, const char *, uint8_t *, uint32_t);
#define QL_LOG_TYPE_DEFAULT 0
#define QL_LOG_TYPE_INFO 1
#define QL_LOG_TYPE_DEBUG 2
#define QL_LOG_TYPE_ERROR 16
#define QLLog(impl, handle, type, format, ...) do { \
	os_log_t _h = qlLogHandles[handle]; \
	if (!_h) { QLInitLogging(); _h = qlLogHandles[handle]; } \
	if (os_log_type_enabled(_h, type)) { \
		__attribute__((section("__TEXT,__oslogstring,cstring_literals"))) static const char _f[] = format; \
		uint8_t _b[__builtin_os_log_format_buffer_size(format, ##__VA_ARGS__)]; \
		__builtin_os_log_format(_b, format, ##__VA_ARGS__); \
		impl(&__dso_handle, _h, type, _f, _b, (uint32_t)sizeof(_b)); \
	} } while (0)

/* QuickLook / QuickLookUI */
extern NSString *const QLDisplayBundleHintActivity;
extern NSString *const QLDisplayBundleHintSaveMode;
extern NSString *const QLDisplayBundleHintGuessOptimalSize;
extern NSString *const kQLDisplayBundleGeneric;
extern NSString *const kQLDisplayBundleMovie;
extern NSString *const NSViewFrameDidChangeNotification;
extern NSString *const NSPopoverWillShowNotification;
extern NSString *const NSPopoverWillCloseNotification;
extern NSString *const NSKeyValueChangeNewKey;
extern NSString *const NSInternalInconsistencyException;
extern const CGSize NSZeroSize;
BOOL QLPreviewTestBehavior(int mode, int behavior);
NSString *QLSandboxTokenCreateFileRead(NSURL *url) __attribute__((ns_returns_retained));
void QLSandboxReleaseHandle(long handle);
const void *_QLCreateImageDataFromCGImageForXPC(CGImageRef image, CFDictionaryRef *properties, size_t *length);
void NSLog(NSString *format, ...);
NSString *NSStringFromSize(CGSize size);
BOOL NSEqualRects(CGRect a, CGRect b);
int NSViewServiceApplicationMain(int argc, const char **argv);

/* ---- XPC protocols, as Apple's program has them ---- */
@protocol QLUIServiceBaseViewControllerProtocol
- (void)copy:(id)sender;
- (void)selectAll:(id)sender;
- (void)forwardTextSelectionModification:(NSString *)selector;
@end
@protocol QLUIServiceViewControllerProtocol <QLUIServiceBaseViewControllerProtocol>
- (void)startAttachment:(NSURL *)url withMimeType:(NSString *)mimeType encoding:(NSString *)encoding;
- (void)refreshSynchronously;
- (void)animateEDRToMatchViewSize:(CGSize)size duration:(double)duration;
- (void)willOpen;
- (void)didOpen;
- (void)endVisualSearch;
- (void)zoomWithAction:(NSInteger)action;
- (void)beginTrimmingWithSandboxToken:(NSString *)token;
- (void)beginVisualSearch;
- (void)changeActivationState:(int)state;
- (void)commitTrim;
- (void)didEnterMarkup;
- (void)disableHDRUpdates;
- (void)enterMarkupWithSandboxToken:(NSString *)token saveInPlace:(BOOL)saveInPlace;
- (void)exitMarkup:(NSInteger)mode completion:(void (^)(BOOL))completion;
- (void)generateThumbnailForPage:(NSInteger)page withMaxSize:(NSValue *)size resultReply:(void (^)(NSData *, NSDictionary *))reply;
- (void)getImageRepresentation:(NSValue *)frame reply:(void (^)(NSData *, NSDictionary *, NSValue *))reply;
- (void)getRemotePropertiesAtSize:(NSValue *)size forPreviewMode:(NSNumber *)mode updatedPropertiesReply:(void (^)(NSDictionary *))reply;
- (void)getRemotePropertiesWithReply:(void (^)(NSDictionary *))reply;
- (void)loadPreviewWithPreview:(QLPreview *)preview displayBundleID:(NSString *)bundleID size:(NSValue *)size sandboxToken:(NSString *)token properties:(NSDictionary *)properties hints:(NSDictionary *)hints reply:(void (^)(NSDictionary *))reply;
- (void)promptSaveForClose;
- (void)receivedDataFromExtension:(NSData *)data attachmentURL:(NSURL *)url hasMoreData:(BOOL)more;
- (void)reenableHDRUpdatesWithAnimationDuration:(double)duration;
- (void)reloadPreview:(QLPreview *)preview sandboxToken:(NSString *)token hints:(NSDictionary *)hints;
- (void)revertMarkup:(void (^)(void))completion;
- (void)revertTrim;
- (void)rotate:(NSInteger)direction withSandboxToken:(NSString *)token;
- (void)setBundleAppearanceName:(NSString *)name;
- (void)setOverlayControlOverlayFrame:(NSValue *)overlay rollOverFrame:(NSValue *)rollOver;
- (void)setRemoteProperties:(NSDictionary *)properties updatedPropertiesReply:(void (^)(NSDictionary *))reply;
- (void)shouldEnterMarkup:(void (^)(BOOL))reply;
- (void)showOverlayControls:(BOOL)show;
@end
@protocol QLUIServiceBaseHostViewControllerProtocol
- (void)doubleClickOnPreviewContent;
- (void)updateFullScreenFromMagnification:(double)magnification;
@end
@protocol QLUIServiceHostViewControllerProtocol <QLUIServiceBaseHostViewControllerProtocol>
- (void)updateProperties:(NSDictionary *)properties;
- (void)didSaveEdit:(BOOL)saved toURL:(NSSecurityScopedURLWrapper *)url sandboxToken:(NSString *)token;
- (void)closePanel:(NSInteger)reason;
- (void)didShowScreentimeLockout:(BOOL)shown withPolicy:(NSInteger)policy;
- (void)pageUpdatedContent:(NSInteger)page;
- (void)previewLoaded:(NSDictionary *)properties;
- (void)previewNeedsPassword;
- (void)remoteDesisted:(QLPreview *)preview displayBundle:(NSString *)bundleID error:(NSError *)error;
- (void)serviceDidCancelMarkup;
- (void)sizingUpdated;
@end
@protocol QLUIServiceEditToolbarViewControllerProtocol
- (void)setupMarkupToolbarFromServiceViewControllerWithID:(NSString *)identifier;
@end

/* ---- what the program calls ---- */
@interface NSObject (QLUI)
- (BOOL)isKindOfClass:(Class)c;
- (void)dealloc;
- (void)addObserver:(id)o forKeyPath:(NSString *)path options:(NSUInteger)options context:(void *)context;
- (void)removeObserver:(id)o forKeyPath:(NSString *)path;
- (void)observeValueForKeyPath:(NSString *)path ofObject:(id)object change:(NSDictionary *)change context:(void *)context;
+ (void)initialize;
+ (void)cancelPreviousPerformRequestsWithTarget:(id)t selector:(SEL)s object:(id)o;
- (void)performSelector:(SEL)s withObject:(id)o afterDelay:(double)delay;
@end
@interface NSArray (QLUI)
+ (instancetype)arrayWithObjects:(const id __unsafe_unretained [])objects count:(NSUInteger)count;
- (NSUInteger)countByEnumeratingWithState:(void *)state objects:(id __unsafe_unretained [])objects count:(NSUInteger)n;
@end
@interface NSDictionary (QLUI)
+ (instancetype)dictionaryWithObjects:(const id __unsafe_unretained [])objects forKeys:(const id __unsafe_unretained [])keys count:(NSUInteger)count;
- (id)objectForKeyedSubscript:(id)key;
- (void)enumerateKeysAndObjectsUsingBlock:(void (^)(id key, id value, BOOL *stop))block;
@end
@interface NSMutableDictionary (QLUI)
- (instancetype)initWithCapacity:(NSUInteger)n;
@end
@interface NSMutableArray : NSArray
- (void)addObjectsFromArray:(NSArray *)a;
@end
@interface NSSet (QLUI)
+ (instancetype)setWithObject:(id)o;
- (BOOL)containsObject:(id)o;
- (NSUInteger)count;
- (NSUInteger)countByEnumeratingWithState:(void *)state objects:(id __unsafe_unretained [])objects count:(NSUInteger)n;
@end
@interface NSNull : NSObject
@end
@interface NSURL : NSObject <NSCopying, NSSecureCoding>
@end
@interface NSURLRequest : NSObject
@end
@interface NSMutableURLRequest : NSURLRequest
@end
@interface NSValue : NSObject <NSCopying, NSSecureCoding>
+ (NSValue *)valueWithRect:(CGRect)r;
- (CGSize)sizeValue;
- (CGRect)rectValue;
@end
@interface NSNumber (QLUI)
- (int)intValue;
- (NSInteger)integerValue;
@end
@interface NSError (QLUI)
- (NSInteger)code;
@end
@interface NSException : NSObject
+ (instancetype)exceptionWithName:(NSString *)name reason:(NSString *)reason userInfo:(NSDictionary *)info;
- (void)raise __attribute__((noreturn));
- (NSString *)name;
- (NSString *)reason;
- (NSDictionary *)userInfo;
- (NSArray *)callStackSymbols;
@end
@interface NSThread : NSObject
+ (BOOL)isMainThread;
@end
@interface NSFileManager : NSObject
+ (NSFileManager *)defaultManager;
- (BOOL)removeItemAtURL:(NSURL *)url error:(NSError **)error;
@end
@interface NSNotificationCenter : NSObject
+ (NSNotificationCenter *)defaultCenter;
- (void)addObserver:(id)o selector:(SEL)s name:(NSString *)name object:(id)object;
- (void)removeObserver:(id)o;
@end
@interface NSNotification : NSObject
- (id)object;
@end
@interface NSMapTable : NSObject
- (instancetype)initWithKeyOptions:(NSUInteger)k valueOptions:(NSUInteger)v capacity:(NSUInteger)c;
- (id)objectForKey:(id)k;
- (void)setObject:(id)o forKey:(id)k;
- (void)removeObjectForKey:(id)k;
@end
@interface NSView : NSObject
- (instancetype)initWithFrame:(CGRect)frame;
- (CGRect)frame;
- (CGRect)bounds;
- (void)setFrame:(CGRect)frame;
- (NSWindow *)window;
- (void)setWantsLayer:(BOOL)wants;
- (void)setLayer:(id)layer;
- (void)addSubview:(NSView *)view;
- (void)addConstraints:(NSArray *)constraints;
- (void)removeConstraints:(NSArray *)constraints;
- (void)setTranslatesAutoresizingMaskIntoConstraints:(BOOL)flag;
- (NSView *)hitTest:(CGPoint)point;
- (CGPoint)convertPoint:(CGPoint)p fromView:(NSView *)view;
- (CGPoint)convertPoint:(CGPoint)p toView:(NSView *)view;
- (CGRect)convertRect:(CGRect)r fromView:(NSView *)view;
- (CGRect)convertRect:(CGRect)r toView:(NSView *)view;
- (NSLayoutAnchor *)widthAnchor;
- (NSLayoutAnchor *)heightAnchor;
- (NSLayoutAnchor *)centerYAnchor;
@end
@interface NSWindow : NSObject
- (double)backingScaleFactor;
- (NSScreen *)screen;
- (CGRect)convertRectToScreen:(CGRect)r;
- (CGRect)convertRectFromScreen:(CGRect)r;
@end
@interface NSLayoutAnchor : NSObject
- (NSLayoutConstraint *)constraintEqualToConstant:(double)c;
- (NSLayoutConstraint *)constraintEqualToAnchor:(NSLayoutAnchor *)a;
@end
@interface NSLayoutConstraint : NSObject
- (void)setActive:(BOOL)active;
+ (NSArray *)constraintsWithVisualFormat:(NSString *)format options:(NSUInteger)options metrics:(NSDictionary *)metrics views:(NSDictionary *)views;
+ (void)activateConstraints:(NSArray *)constraints;
@end
@interface NSEvent : NSObject
+ (double)standardMagnificationThreshold;
- (NSUInteger)type;
- (double)magnification;
- (CGPoint)locationInWindow;
@end
@interface NSGestureRecognizer : NSObject
- (CGPoint)locationInView:(NSView *)view;
@end
@interface NSPopover : NSObject
- (NSWindow *)positioningWindow;
@end
@interface NSAppearance : NSObject
+ (NSAppearance *)appearanceNamed:(NSString *)name;
@end
@interface NSAnimationContext : NSObject
+ (void)beginGrouping;
+ (void)endGrouping;
+ (NSAnimationContext *)currentContext;
- (void)setCompletionHandler:(void (^)(void))handler;
@end
@interface CATransaction : NSObject
+ (void)begin;
+ (void)commit;
+ (void)setDisableActions:(BOOL)flag;
@end
@interface NSXPCInterface (QLUI)
@end
@interface NSSecurityScopedURLWrapper : NSObject <NSSecureCoding>
- (instancetype)initWithURL:(NSURL *)url readonly:(BOOL)readonly;
@end

/* ViewBridge */
@interface NSServiceViewController : NSObject
- (instancetype)initWithNibName:(NSString *)name bundle:(id)bundle;
- (NSView *)view;
- (void)setView:(NSView *)view;
- (void)loadView;
- (void)viewDidLoad;
- (NSUInteger)awakeFromRemoteView;
- (void)invalidate;
- (id)remoteViewIdentifier;
@end

/* QuickLookUI: the view controller class the service's own one is a subclass of */
@interface QLUIServiceBaseViewController : NSServiceViewController
- (id)hostViewController;
- (NSGestureRecognizer *)dragRecognizer;
- (NSGestureRecognizer *)doubleClickRecognizer;
@end

@interface NSObject (QLDisplayBundle)	/* QLDisplayBundle, QLPreview and what they hold */
- (void)setOwner:(id)owner;
- (NSView *)quickLookView;
- (id)quickLookViewController;
- (id)quickLookLayer;
- (CGRect)quickLookFrame;
- (void)setQuickLookFrame:(CGRect)frame;
- (CGRect)contentFrame;
- (CGRect)opaqueFrame;
- (CGRect)borderFrame;
- (BOOL)mustHandleDragAtLocation:(CGPoint)p;
- (BOOL)mustHandleDoubleClickAtLocation:(CGPoint)p;
- (BOOL)canSelectText;
- (BOOL)hasOverlayControlAtPoint:(CGPoint)p;
- (BOOL)hasTimeControlsAtLocation:(CGPoint)p;
- (void)getImageRepresentationWithFrame:(CGRect)frame completion:(void (^)(CGImageRef, CGRect))completion;
- (void)disableHDRUpdates;
- (void)reenableHDRUpdatesWithAnimationDuration:(double)d;
- (void)animateEDRToMatchViewSize:(CGSize)s duration:(double)d;
- (id)touchBar;
- (NSURL *)url;
- (NSURL *)URL;
- (void)updateWithPreview:(id)preview;
- (void)setPreview:(id)preview;
- (void)willOpen;
- (void)didOpen;
- (void)refreshSynchronously;
- (void)showOverlayControls:(BOOL)show withOverlayController:(id)controller;
- (void)setOverlayControlOverlayFrame:(CGRect)overlay rollOverFrame:(CGRect)rollOver;
- (void)generateThumbnailForPage:(NSInteger)page maxSize:(CGSize)size completionBlock:(void (^)(CGImageRef))block;
- (void)zoomWithAction:(NSInteger)action;
- (void)copy:(id)sender;
- (void)selectAll:(id)sender;
- (id)sizingConstraints;
- (int)loadWithHints:(NSDictionary *)hints;
- (int)visibility;
- (void)setVisibility:(int)visibility;
- (void)activate;
- (void)deactivate;
- (void)discard;
- (void)modeDidChange;
- (void)previewStatusDidChange;
- (void)windowKeyDidChange;
- (void)appHDRSuppressionDidChange;
- (BOOL)markupSupported;
- (BOOL)trimmingSupported;
- (void)beginVisualSearch;
- (void)endVisualSearch;
- (void)enterMarkupWithSaveInPlace:(BOOL)inPlace;
- (void)beginTrim;
- (void)commitTrim;
- (void)revertTrim;
- (NSString *)displayBundleID;
- (void)rotate:(NSInteger)direction;
- (void)shouldEnterMarkup:(void (^)(BOOL))reply;
- (void)teardownMarkup:(NSInteger)mode needsSave:(BOOL *)needsSave;
- (void)didEnterMarkup;
- (void)revertMarkup;
- (void)promptSaveForCloseWithCloseHandler:(void (^)(void))handler;
- (NSInteger)currentScreentimePolicy;
- (void)set_QLBundleAppearance:(NSAppearance *)appearance;
- (BOOL)hasDisplayFlag:(int)flag;
- (id)markupController;
- (id)markupViewController;
- (id)annotationController;
- (NSView *)toolbarView;
- (void)setToolbarParentViewNeedingUpdate:(NSView *)view;
+ (CGSize)minimumToolbarSize;
+ (BOOL)useBlankDisplayBundleForPerformanceTesting;
+ (id)sharedLoader;
- (id)displayBundleForPreview:(id)preview owner:(id)owner forcedDisplayBundleID:(NSString *)bundleID;
+ (BOOL)errorShouldFallbackToGenericPreview:(NSError *)error;
+ (NSURL *)temporaryUniqueFileForReplacingURL:(NSURL *)url error:(NSError **)error;
+ (CGSize)optimalContentSizeForDisplayable:(id)displayable currentSize:(CGSize)current minSize:(CGSize)min adaptToScreen:(BOOL)adapt screen:(NSScreen *)screen;
@end
@interface QLDisplayBundle : NSObject
@end

/* ---- the program's classes ---- */
@interface QLUIServiceViewController : QLUIServiceBaseViewController <QLUIServiceViewControllerProtocol>
+ (instancetype)serviceViewControllerFromID:(NSString *)identifier;
@property (retain) id displayBundle;
@end
@interface QLUIServiceEditToolbarViewController : NSServiceViewController <QLUIServiceEditToolbarViewControllerProtocol>
@property BOOL allowKeyForPopover;
@end

NSXPCInterface *QLUIServiceInterface(void);
NSXPCInterface *QLUIServiceHostInterface(void);
NSXPCInterface *QLUIServiceEditToolbarInterface(void);
#endif
