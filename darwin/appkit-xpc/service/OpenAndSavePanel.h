/* com.apple.appkit.xpc.openAndSavePanelService of pearOS: the view service behind NSOpenPanel / NSSavePanel.  Written from what Apple's service of macOS 26.7.2 (x86_64) does, read with Zword and
 * otool (docs/development/OPEN-SAVE-PANELS.md); class, method, protocol and key names are the ones of that program because the host side (Apple's AppKit) and ViewBridge look for them.  The panel's
 * interface itself is AppKit's (NSRemoteSavePanel / NSRemoteOpenPanel) and FinderKit's, as it is there.  The declarations below are of private API of AppKit and ViewBridge; type encodings checked
 * with method_getTypeEncoding on macOS 26.7.2.  BSD-2-Clause. */
#ifndef PEAR_OPEN_AND_SAVE_PANEL_H
#define PEAR_OPEN_AND_SAVE_PANEL_H
#import "objc-more.h"

typedef struct { unsigned int val[8]; } audit_token_t;
typedef const struct __CFAllocator *CFAllocatorRef;
typedef const struct __CFString *CFStringRef;
typedef struct __CFRunLoop *CFRunLoopRef;
typedef struct __SecTask *SecTaskRef;
extern const CFAllocatorRef kCFAllocatorDefault;
extern const CFStringRef kCFRunLoopCommonModes;
void CFRelease(const void *);
CFRunLoopRef CFRunLoopGetMain(void);
void CFRunLoopPerformBlock(CFRunLoopRef, const void *mode, void (^block)(void));
SecTaskRef SecTaskCreateWithAuditToken(CFAllocatorRef, audit_token_t);
int sandbox_check_by_audit_token(audit_token_t, const char *operation, int type, ...);
extern const char *const APP_SANDBOX_READ;
extern const char *const APP_SANDBOX_READ_WRITE;
typedef long dispatch_once_t;
void dispatch_once(dispatch_once_t *, void (^)(void));
void *objc_autoreleasePoolPush(void);
void objc_autoreleasePoolPop(void *);

extern NSString *const NSInternalInconsistencyException;
extern NSString *const NSKeyValueChangeNewKey;
extern NSString *const _NSSavePanelInitOptionKeyService;
extern NSString *const _NSSavePanelInitOptionKeyPID;
extern NSString *const _NSSavePanelInitOptionKeyAuditToken;
extern const NSInteger NSSidebarTrackingAdapterNoSidebar;	/* an integer (-1): Apple converts it to double for the position */
void _NSSavePanelPAPerfOperation(long begin, long unused, NSString *category, NSString *operation, NSArray *intervals);
void _NSSavePanelPAPerfOperationMarkInterval(long begin, NSString *category, NSString *operation, NSString *interval);
int NSViewServiceApplicationMain(int argc, const char **argv);

@class UTType;

Class NSClassFromString(NSString *name);
@interface NSArray (Panel)
+ (instancetype)arrayWithObjects:(const id *)objects count:(NSUInteger)count;
@end

@interface NSString (Panel)
- (NSString *)stringByDeletingPathExtension;
- (NSInteger)caseInsensitiveCompare:(NSString *)s;
- (int)intValue;
@end
@interface NSNumber (Panel)
+ (NSNumber *)numberWithInt:(int)v;
+ (NSNumber *)numberWithDouble:(double)v;
- (NSInteger)integerValue;
@end
@interface NSNull : NSObject
+ (NSNull *)null;
@end
@interface NSException : NSObject
+ (instancetype)exceptionWithName:(NSString *)name reason:(NSString *)reason userInfo:(NSDictionary *)info;
- (void)raise __attribute__((noreturn));
@end
@interface NSDictionary (Panel)
+ (instancetype)dictionaryWithObjects:(const id *)objects forKeys:(const id *)keys count:(NSUInteger)count;
- (void)enumerateKeysAndObjectsUsingBlock:(void (^)(id key, id value, BOOL *stop))block;
@end

@interface NSObject (Panel)
- (BOOL)isKindOfClass:(Class)c;
- (BOOL)respondsToSelector:(SEL)s;
- (void)addObserver:(id)o forKeyPath:(NSString *)path options:(NSUInteger)options context:(void *)context;
- (void)removeObserver:(id)o forKeyPath:(NSString *)path context:(void *)context;
- (void)observeValueForKeyPath:(NSString *)path ofObject:(id)object change:(NSDictionary *)change context:(void *)context;
+ (NSSet *)keyPathsForValuesAffectingValueForKey:(NSString *)key;
@end

@interface NSXPCListener (Panel)
+ (NSXPCListener *)anonymousListener;
@end
@interface NSXPCSharedListener : NSObject
+ (instancetype)sharedServiceListener;
- (void)addListener:(NSXPCListener *)listener withName:(NSString *)name;
@end

/* ViewBridge */
@interface NSCFRunLoopSemaphore : NSObject
- (instancetype)initWithMode:(CFStringRef)mode;
- (void)wait;
- (BOOL)wait:(double)timeout;
- (void)signal;
@end
@interface NSEventLoopSemaphore : NSCFRunLoopSemaphore
- (instancetype)initWithMode:(CFStringRef)mode andEventMask:(NSUInteger)mask;
@end
@interface NSViewBridge : NSObject
- (audit_token_t)auditToken;
- (int)processIdentifier;
- (void)registerKey:(NSString *)key defaultObject:(id)object owner:(unsigned char)owner;
- (id)objectForKey:(NSString *)key;
- (void)setObject:(id)object forKey:(NSString *)key;
- (BOOL)changeOriginatesLocally:(NSString *)key;
@end
@interface NSViewServiceAccessoryView : NSObject
- (instancetype)initWithFrame:(CGRect)frame;
@end
@interface NSServiceViewController : NSObject
- (NSViewBridge *)bridge;
- (BOOL)invalid;
- (void)invalidate;
- (NSUInteger)awakeFromRemoteView;
- (void)advanceToRunPhase;
- (void)retreatToConfigPhase;
- (void)remoteViewControllerProxy:(void (^)(NSError *error, id proxy))block;
- (void)setView:(id)view;
- (id)view;
+ (CFStringRef)privateRunLoopMode;
@end
@interface NSObject (PanelViews)
- (void)setWantsLayer:(BOOL)flag;
- (void)setHandleClientSideWindowDragEvents:(BOOL)flag;
- (CGRect)frame;
- (void)removeFromSuperview;
- (void)disclose:(BOOL)flag withAnimation:(unsigned char)animation;
- (CGFloat)sidebarDividerPosition;
- (NSString *)identifier;
@end

/* AppKit */
@interface NSSavePanel : NSObject
+ (BOOL)_clientWithSecurityTaskRef:(SecTaskRef)task hasEntitlement:(const char *)entitlement sandboxPermissions:(const char **)permissions;
@end
@interface NSRemoteSavePanel : NSSavePanel
- (instancetype)initWithOptions:(NSDictionary *)options;
- (void)_setClientPID:(int)pid;
- (void)_setSandboxPermissions:(const char *)permissions;
- (void)_setIsExpanded:(BOOL)expanded andStoreState:(BOOL)store;
- (id)_finderKitView;
- (BOOL)isExpanded;
- (void)_setRunningAsASheet:(BOOL)sheet;
- (void)beginWithCompletionHandler:(void (^)(NSInteger result))handler;
- (void)orderOut:(id)sender;
- (void)cancel:(id)sender;
- (id)contentView;
- (id)accessoryView;
- (void)setAccessoryView:(id)view;
- (id)URL;
- (NSArray *)URLs;
- (void)validateVisibleColumns;
- (void)setCurrentContentType:(UTType *)type;
- (void)setRemoteAccessoryViewDesiredSize:(CGSize)size;
- (void)setSpi_customActions:(NSArray *)actions;
- (void)_retryAfterPresentingError;
- (BOOL)_replyToFinderKitShouldEnableURL:(id)url isDirectory:(BOOL)directory isPackage:(BOOL)package pathExtension:(NSString *)extension itemHFSType:(unsigned int)type typeIdentifier:(NSString *)uti delegateRepliedWith:(BOOL)enabled;
- (audit_token_t)_clientAuditToken;
- (BOOL)_issueSandboxExtensionsToHostForURLs:(NSArray *)urls;
- (void)_registerKVOWithViewBridgeService:(id)service onBridge:(id)bridge;
- (void)_unregisterKVOWithViewBridgeService:(id)service onBridge:(id)bridge;
- (void)_actuallyDiscloseAccessoryView:(BOOL)flag;
- (void)_beginDiscloseAccessoryView:(BOOL)flag;
- (void)_endDiscloseAccessoryView:(BOOL)flag;
- (void)_finalConfigurationBeforeOrderIn;
- (void)orderWindow:(NSInteger)place relativeTo:(NSInteger)other;
- (void)scheduleURLEnableTestForItems:(NSArray *)items callDelegate:(BOOL)call completionHandler:(void (^)(NSArray *states))handler;
- (BOOL)respondsToAction:(SEL)action fromTask:(audit_token_t)token;
- (BOOL)_enableSeamlessOpening;
@end
@interface NSRemoteOpenPanel : NSRemoteSavePanel
@end

/* the XPC interfaces between the service and NSRemoteOpenPanel / NSRemoteSavePanel of the program */
@protocol NSOSPServiceExportedToHostProtocol
- (void)validateVisibleColumns;
- (void)setCurrentContentType:(UTType *)type;
- (void)setRemoteAccessoryViewDesiredSize:(CGSize)size;
- (void)spi_setCustomActions:(NSArray *)actions;
- (void)retryAfterPresentingError;
- (void)cancel;
- (void)getRemoteContentSizeValue:(void (^)(CGSize size))reply;
@end
@protocol NSOSPHostExportedToServiceProtocol
- (void)_documentWindowFrameForPanelRunningAsASheetInService:(void (^)(CGRect frame))reply;
- (void)_serviceDidChangeContentType:(UTType *)type;
- (void)requestAppEnabledStateForItems:(NSArray *)items replyBlock:(void (^)(NSArray *states))reply;
- (void)delegateRequestNewDocumentNameWithReply:(void (^)(NSString *name))reply;
- (void)delegateShouldCreateNewDocumentAtURL:(NSURL *)url;
- (void)delegateCustomActionInvoked:(NSString *)identifier forURLs:(NSArray *)urls;
- (void)delegateValidateURLs:(NSArray *)urls withReply:(void (^)(BOOL valid))reply;
@end
@protocol NSOpenSavePanelProxyProtocol <NSObject>
- (void)sendMethodInvocation:(id)invocation key:(NSString *)key expectReply:(BOOL)reply;
- (CGRect)_documentWindowFrameForPanelRunningAsASheet:(id)panel;
- (void)requestAppEnabledStateForItems:(NSArray *)items completionHandler:(void (^)(NSArray *states))handler;
- (void)_getRemoteHostProxyAndCall:(void (^)(id<NSOSPHostExportedToServiceProtocol> host))block onError:(void (^)(NSError *error))errorBlock;
- (unsigned int)hostSDKVersion;
@end
@protocol NSOpenSaveServicePanelProtocol
- (id<NSOpenSavePanelProxyProtocol>)remoteProxy;
- (void)setRemoteProxy:(id<NSOpenSavePanelProxyProtocol>)proxy;
- (NSUInteger)uniqueDelegateInvocationID;
- (void)setUniqueDelegateInvocationID:(NSUInteger)value;
- (NSMutableDictionary *)delegateMethodReply;
- (BOOL)remotePanelIs_RunningAsASheet;
- (void)setRemotePanelIs_RunningAsASheet:(BOOL)sheet;
- (BOOL)isExpanded;
@end
@protocol OpenAndSaveMarshal
@end

/* keys of the dictionaries that go over the ViewBridge bridge; values as in Apple's service */
extern NSString *const _NSOpenAndSavePanelsServiceBridgeKeMostRecentCompletion;	/* "Ke" as there */
extern NSString *const _NSOpenAndSavePanelsServiceBridgeKeMostRecentCompletionKeyResult;
extern NSString *const _NSOpenAndSavePanelsServiceBridgeKeMostRecentCompletionKeyIndex;
extern NSString *const _NSOpenAndSavePanelsServiceBridgeKeyRemoteDelegateInvocation;
extern NSString *const _NSOpenAndSavePanelsServiceBridgeKeyRemoteIBActionInvocation;
extern NSString *const _NSOpenAndSavePanelsServiceBridgeKeyRemoteMethodInvocation;
extern NSString *const _NSOpenAndSavePanelsServiceBridgeKeySendDelegateDirectoryURLChanged;
extern NSString *const _NSOpenAndSavePanelsServiceBridgeKeySendDelegateDirectoryChanged;
extern NSString *const _NSOpenAndSavePanelsServiceBridgeKeySendDelegateSelectionDidChange;
extern NSString *const _NSOpenAndSavePanelsServiceBridgeKeySendDelegatePanelWillExpand;
extern NSString *const _NSOpenAndSavePanelsServiceBridgeKeySendDelegatePanelUserEnteredFilename;
extern NSString *const _NSOpenAndSavePanelsServiceBridgeKeyRemoteIBActionNewDocument;
extern NSString *const _NSOpenAndSavePanelsServiceBridgeKeySendDelegatePanelShouldEnableURL;
extern NSString *const _NSOpenAndSavePanelsServiceBridgeKeyUniqueID;
extern NSString *const _NSOpenAndSavePanelsServiceBridgeKeyBOOL;
extern NSString *const _NSOpenAndSavePanelsServiceBridgeKeyNSError;
extern NSString *const _NSOpenAndSavePanelsServiceBridgeKeyQueryFilenameOK;
extern NSString *const _NSOpenAndSavePanelServiceRequestsOrderWindow;
extern NSString *const _NSOpenAndSavePanelServiceRequestsUpdateSidebarTrackingPosition;

/* set while a panel of the service orders a window: the Open panel cannot become key then */
extern long NSSaveServicePanelOrdering;

#define PANEL_LOG(...) dprintf(2, "openAndSavePanelService: " __VA_ARGS__)

@class NSSavePanelServiceSidebarTrackingProxy;
@interface NSOpenAndSavePanelService : NSServiceViewController <NSOSPServiceExportedToHostProtocol, NSOpenSavePanelProxyProtocol>
@property (nonatomic, strong) NSRemoteSavePanel<NSOpenSaveServicePanelProtocol> *panel;
+ (BOOL)remoteWarmUp;
+ (void)loadViewToService:(NSOpenAndSavePanelService *)service isOpenPanel:(BOOL)open;
@end

#define PANEL_SERVICE_PANEL_INTERFACE \
@property (nonatomic, weak) id<NSOpenSavePanelProxyProtocol> remoteProxy; \
@property (nonatomic) NSUInteger uniqueDelegateInvocationID; \
@property (nonatomic, readonly) NSMutableDictionary *delegateMethodReply; \
@property (nonatomic) BOOL remotePanelIs_RunningAsASheet; \
- (instancetype)initWithPID:(int)pid auditToken:(audit_token_t)token;

@interface NSSavePanelServicePanel : NSRemoteSavePanel <NSOpenSaveServicePanelProtocol>
PANEL_SERVICE_PANEL_INTERFACE
+ (void)_setDelegateMethodReply:(NSDictionary *)reply onPanel:(id<NSOpenSaveServicePanelProtocol>)panel;
+ (void)_sendDidChangeToDirectoryURL:(id)url toProxy:(id)proxy uniqueID:(NSString *)unique;
+ (void)_sendDirectoryDidChange:(id)directory toProxy:(id)proxy uniqueID:(NSString *)unique;
+ (void)_sendSelectionDidChangeToDelegateToProxy:(id)proxy uniqueID:(NSString *)unique;
+ (void)_sendPanelWillExpand:(BOOL)expand toProxy:(id)proxy uniqueID:(NSString *)unique;
+ (void)_sendNewDocumentActionToProxy:(id)proxy uniqueID:(NSString *)unique;
+ (void)_sendUserEnteredFilename:(NSString *)name toProxy:(id)proxy replyObserver:(id)observer confirmed:(BOOL)confirmed uniqueID:(NSString *)unique;
+ (void)_sendShouldEnableURL:(id)url orShowFilename:(BOOL)show toProxy:(id)proxy panel:(id)panel uniqueID:(NSString *)unique;
+ (NSString *)_panel:(NSRemoteSavePanel<NSOpenSaveServicePanelProtocol> *)panel sendToDelegateUserEnteredFileName:(NSString *)name confirmed:(BOOL)confirmed;
+ (BOOL)_panel:(NSRemoteSavePanel<NSOpenSaveServicePanelProtocol> *)panel sendToDelegateShouldEnableURL:(id)url orShowFilename:(BOOL)show;
+ (void)_orderRemoteWindowForPanel:(NSRemoteSavePanel<NSOpenSaveServicePanelProtocol> *)panel toPlace:(NSInteger)place;
+ (void)_updateSidebarDividerPositionForPanel:(NSRemoteSavePanel<NSOpenSaveServicePanelProtocol> *)panel toPosition:(double)position;
@end

@interface NSOpenPanelServicePanel : NSRemoteOpenPanel <NSOpenSaveServicePanelProtocol>
PANEL_SERVICE_PANEL_INTERFACE
@end

@interface NSSavePanelServiceSidebarTrackingProxy : NSObject
@property (nonatomic, strong) id sidebarTrackingAdapter;
@property (nonatomic, weak) NSRemoteSavePanel<NSOpenSaveServicePanelProtocol> *panel;
- (void)_noteNeedsSidebarPositionUpdate;
@end
#endif
