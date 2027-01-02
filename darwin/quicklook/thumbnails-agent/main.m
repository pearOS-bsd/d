/* com.apple.quicklook.ThumbnailsAgent, the thumbnail agent of pearOS: the XPC server of QLThumbnailGenerator.  Same classes, XPC interface and calls into
 * QuickLookThumbnailing / QuickLookThumbnailingDaemon as Apple's program of macOS 26.7.2 (docs: development/QUICKLOOK.md).  The thumbnails themselves are
 * made and cached by those frameworks.  BSD-2-Clause. */
#include "objc-min.h"

typedef struct { unsigned int val[8]; } audit_token_t;
typedef const void *CFTypeRef;

int _set_user_dir_suffix(const char *suffix);
int open(const char *path, int flags, ...);
int close(int fd);
int fcntl(int fd, int cmd, ...);
int access(const char *path, int mode);
int *__error(void);
#define errno (*__error())
char *strerror(int e);
char *sandbox_extension_issue_file(const char *extension_class, const char *path, uint32_t flags);
int sandbox_check_by_audit_token(audit_token_t token, const char *operation, int type, ...);
#define SANDBOX_FILTER_PATH 1
typedef void *dispatch_queue_attr_t;
dispatch_queue_attr_t dispatch_queue_attr_make_with_qos_class(dispatch_queue_attr_t attr, unsigned int qos, int relative_priority);
dispatch_queue_t dispatch_queue_create(const char *label, dispatch_queue_attr_t attr);
#define QOS_CLASS_UTILITY 0x11
#define QOS_CLASS_BACKGROUND 0x09
CFTypeRef SecTaskCreateWithAuditToken(CFTypeRef allocator, audit_token_t token);
NSString *SecTaskCopySigningIdentifier(CFTypeRef task, CFTypeRef *error) __attribute__((ns_returns_retained));
id SecTaskCopyValueForEntitlement(CFTypeRef task, NSString *entitlement, CFTypeRef *error) __attribute__((ns_returns_retained));
void CFRelease(CFTypeRef cf);

extern NSString *const NSPOSIXErrorDomain;

@interface NSRunLoop (Agent)
+ (NSRunLoop *)mainRunLoop;
@end
@interface NSArray (Literal)
+ (instancetype)arrayWithObjects:(const id __unsafe_unretained [])objects count:(NSUInteger)count;
@end
@interface NSDictionary (Literal)
+ (instancetype)dictionaryWithObjects:(const id __unsafe_unretained [])objects forKeys:(const id<NSCopying> __unsafe_unretained [])keys count:(NSUInteger)count;
@end
@interface NSObject (Kind)
- (BOOL)isKindOfClass:(Class)c;
@end
@interface NSMutableArray : NSArray
- (instancetype)initWithCapacity:(NSUInteger)n;
- (void)addObject:(id)o;
@end
@interface NSArray (Agent)
- (id)objectAtIndexedSubscript:(NSUInteger)i;
- (NSUInteger)countByEnumeratingWithState:(void *)state objects:(id __unsafe_unretained [])objects count:(NSUInteger)n;
@end
@interface NSNumber (Agent)
@property (readonly) int intValue;
@end
@interface NSURL : NSObject
+ (NSURL *)fileURLWithPath:(NSString *)path;
@property (readonly) BOOL isFileURL;
@property (readonly) const char *fileSystemRepresentation;
@end
@interface NSDate : NSObject
@end
@interface NSFileCoordinator : NSObject
- (void)coordinateReadingItemAtURL:(NSURL *)url options:(NSUInteger)options error:(NSError **)error byAccessor:(void (^)(NSURL *newURL))reader;
@end
#define NSFileCoordinatorReadingResolvesSymbolicLink 2
#define NSFileCoordinatorReadingImmediatelyAvailableMetadataOnly 4
NSURL *_CFURLPromiseCopyPhysicalURL(NSURL *url) __attribute__((ns_returns_retained));
@interface NSXPCConnection (Agent)
@property (readonly) audit_token_t auditToken;
@end
@interface UTType : NSObject
+ (UTType *)_typeWithIdentifier:(NSString *)identifier allowUndeclared:(BOOL)allow;
@end

/* QuickLookThumbnailing */
extern NSString *const QLThumbnailsServiceErrorDomain;
void QLTSandboxSetProfile(const char *bundle_id, int flags);
@interface QLThumbnailServiceProxy : NSObject
+ (NSXPCInterface *)interface;
@end
@interface QLThumbnailAddition : NSObject
- (instancetype)initWithAdditionsPresentOnURL:(NSURL *)url error:(NSError **)error;
+ (BOOL)removeAdditionsOnURL:(NSURL *)url error:(NSError **)error;
@property (readonly) NSURL *additionURL;
@property (readonly) NSDictionary *metadata;
@end

/* QuickLookThumbnailingDaemon */
@interface QLThumbnailAdditionIndex : NSObject
+ (instancetype)sharedInstance;
+ (void)setUpCleanupXPCActivitySynchronously:(BOOL)synchronously;
- (void)hasThumbnailForURLWrapper:(id)wrapper updateLastHitDate:(BOOL)update andSize:(unsigned long long)size completion:(id)completion;
@end
@interface QLCacheDeleteHandler : NSObject
+ (void)setUpCacheDeleteWithThumbnailAdditionIndex:(QLThumbnailAdditionIndex *)index;
@end
@interface QLTGeneratorThumbnailRequest : NSObject
- (instancetype)initWithRequest:(id)request generationHandler:(id)handler;
@property (copy) NSString *clientApplicationIdentifier;
@end
@interface QLPreviewThumbnailGenerator : NSObject
+ (BOOL)canGenerateThumbnailForContentType:(UTType *)type atSize:(CGSize)size;
@end
@interface QLCacheThread : NSObject
- (NSArray *)allThumbnailsInfo;
- (NSDictionary *)cacheInfo;
- (NSArray *)allThumbnailsForIno:(unsigned long long)ino fsid:(unsigned long long)fsid;
- (NSArray *)allThumbnailsForFPItemID:(id)item;
@end
@interface QLServerThread : NSObject
+ (instancetype)sharedInstance;
+ (void)setupGeneratorPluginMappping; /* Apple's spelling */
- (void)generateSuccessiveThumbnailRepresentationsForGeneratorRequests:(NSArray *)requests completionHandler:(void (^)(void))handler;
- (void)cancelThumbnailRequests:(id)requests;
- (void)removeCachedThumbnailsFromUninstalledFileProvidersWithRemainingFileProviderIdentifiers:(id)identifiers completionHandler:(id)handler;
- (void)removeCachedThumbnailsFromUninstalledFileProvidersWithIdentifiers:(id)identifiers completionHandler:(id)handler;
- (void)setLastHitDateOfAllCachedThumbnailsToDate:(NSDate *)date;
- (void)reset;
- (QLCacheThread *)cacheThreadForVolume:(NSURL *)url;
- (QLCacheThread *)cacheThreadForProviderDomainID:(id)domain;
- (NSArray *)allKnownDataSeparatedVolumes;
@end
extern QLServerThread *__unsafe_unretained QLServerThreadInstance;
@interface NSObject (FPItemID)
@property (readonly) id providerDomainID;
@end

#define LOG(...) dprintf(2, "ThumbnailsAgent: " __VA_ARGS__)

/* a sandbox extension for reading the store of a thumbnail addition, handed to the client with its URL */
static NSString *read_extension(NSURL *url)
{
	if (!url || !url.isFileURL)
		return nil;
	int fd = open(url.fileSystemRepresentation, 0x8000 /* O_EVTONLY */, 0);
	if (fd < 0) {
		LOG("failed to open path %s: %s\n", url.fileSystemRepresentation, strerror(errno));
		return nil;
	}
	char path[1024];
	if (fcntl(fd, 50 /* F_GETPATH */, path) == -1) {
		LOG("failed to get real path for %s: %s\n", url.fileSystemRepresentation, strerror(errno));
		close(fd);
		return nil;
	}
	close(fd);
	if (!path[0])
		return nil;
	char *token = sandbox_extension_issue_file("com.apple.app-sandbox.read", path, 0);
	if (!token)
		return nil;
	NSString *s = [NSString stringWithUTF8String:token];
	free(token);
	return s;
}

@protocol QLThumbnailsInterface
@end

@interface QLThumbnailsService : NSObject <QLThumbnailsInterface>
@property BOOL cacheInspectionAllowed;
@property int pid;
@property (nonatomic) dispatch_queue_t backgroundGenerationQueue;
@property (nonatomic) dispatch_queue_t utilityGenerationQueue;
@property audit_token_t auditToken;
@property (copy) NSString *clientApplicationIdentifier;
- (instancetype)initWithClientProcessIdentifier:(int)pid auditToken:(audit_token_t)token;
@end

@implementation QLThumbnailsService
- (instancetype)initWithClientProcessIdentifier:(int)pid auditToken:(audit_token_t)token
{
	if (!(self = [super init]))
		return nil;
	self.pid = pid;
	self.auditToken = token;
	self.cacheInspectionAllowed = NO;
	CFTypeRef task = SecTaskCreateWithAuditToken(0, token);
	if (task) {
		CFTypeRef error = 0;
		NSString *identifier = SecTaskCopySigningIdentifier(task, &error);
		if (identifier)
			self.clientApplicationIdentifier = identifier;
		else
			LOG("Could not find application identifier for pid %d\n", pid);
		id inspector = SecTaskCopyValueForEntitlement(task, @"com.apple.private.quicklook.thumbnailcache.inspector", 0);
		self.cacheInspectionAllowed = [inspector isKindOfClass:[NSNumber class]] && [inspector boolValue];
		CFRelease(task);
	}
	return self;
}

- (void)thumbnailsStoreURLForURL:(NSURL *)url completionBlock:(void (^)(NSURL *, NSDictionary *, NSString *, NSError *))completion
{
	__block NSError *error = nil;
	NSFileCoordinator *coordinator = [[NSFileCoordinator alloc] init];
	[coordinator coordinateReadingItemAtURL:url options:NSFileCoordinatorReadingImmediatelyAvailableMetadataOnly error:0 byAccessor:^(NSURL *newURL) {
		NSURL *physical = _CFURLPromiseCopyPhysicalURL(newURL);
		NSURL *file = physical ? physical : newURL;
		/* as Apple's: an error when access() succeeds, the sandbox check only when it does not */
		if (access(file.fileSystemRepresentation, 4 /* R_OK */) == 0) {
			error = [NSError errorWithDomain:NSPOSIXErrorDomain code:errno userInfo:nil];
		} else if (sandbox_check_by_audit_token(self.auditToken, "file-read-metadata", SANDBOX_FILTER_PATH, file.fileSystemRepresentation) != 0) {
			LOG("Client (pid %d) does not have sandbox access to %s\n", self.pid, file.fileSystemRepresentation);
			error = [NSError errorWithDomain:QLThumbnailsServiceErrorDomain code:1 userInfo:nil];
		}
	}];
	if (error)
		completion(nil, nil, nil, error);
	/* Apple's goes on after an error, with it as the out parameter, and may call the block twice */
	NSError *addition_error = error;
	QLThumbnailAddition *addition = [[QLThumbnailAddition alloc] initWithAdditionsPresentOnURL:url error:&addition_error];
	if (addition)
		completion(addition.additionURL, addition.metadata, read_extension(addition.additionURL), nil);
	else
		completion(nil, nil, nil, [NSError errorWithDomain:QLThumbnailsServiceErrorDomain code:0 userInfo:nil]);
}

- (void)removeThumbnailAdditionsOnURL:(NSURL *)url completionBlock:(void (^)(BOOL, NSError *))completion
{
	NSError *error = nil;
	BOOL ok = [QLThumbnailAddition removeAdditionsOnURL:url error:&error];
	completion(ok, error);
}

- (void)hasThumbnailForURLWrapper:(id)wrapper updateLastHitDate:(BOOL)update andSize:(unsigned long long)size completion:(id)completion
{
	[[QLThumbnailAdditionIndex sharedInstance] hasThumbnailForURLWrapper:wrapper updateLastHitDate:update andSize:size completion:completion];
}

- (void)askThumbnailAdditionIndex:(void (^)(id))completion
{
	completion([QLThumbnailAdditionIndex sharedInstance]);
}

- (dispatch_queue_t)makeQueueWithBackgroundPriority:(BOOL)background
{
	dispatch_queue_attr_t attr = dispatch_queue_attr_make_with_qos_class(0, background ? QOS_CLASS_BACKGROUND : QOS_CLASS_UTILITY, 0);
	if (background) {
		_backgroundGenerationQueue = dispatch_queue_create("com.apple.quicklook.thumbnailGeneration.background", attr);
		return _backgroundGenerationQueue;
	}
	_utilityGenerationQueue = dispatch_queue_create("com.apple.quicklook.thumbnailGeneration.utility", attr);
	return _utilityGenerationQueue;
}

- (void)removeCachedThumbnailsFromUninstalledFileProvidersWithRemainingFileProviderIdentifiers:(id)identifiers completionHandler:(id)handler
{
	[[QLServerThread sharedInstance] removeCachedThumbnailsFromUninstalledFileProvidersWithRemainingFileProviderIdentifiers:identifiers completionHandler:handler];
}

- (void)removeCachedThumbnailsFromUninstalledFileProvidersWithIdentifiers:(id)identifiers completionHandler:(id)handler
{
	[[QLServerThread sharedInstance] removeCachedThumbnailsFromUninstalledFileProvidersWithIdentifiers:identifiers completionHandler:handler];
}

- (void)generateSuccessiveThumbnailRepresentationsForRequests:(NSArray *)requests generationHandler:(id)handler completionHandler:(void (^)(void))completion
{
	NSMutableArray *generator_requests = [[NSMutableArray alloc] initWithCapacity:requests.count];
	for (id request in requests) {
		QLTGeneratorThumbnailRequest *r = [[QLTGeneratorThumbnailRequest alloc] initWithRequest:request generationHandler:handler];
		r.clientApplicationIdentifier = self.clientApplicationIdentifier;
		[generator_requests addObject:r];
	}
	[[QLServerThread sharedInstance] generateSuccessiveThumbnailRepresentationsForGeneratorRequests:generator_requests completionHandler:^{
		if (completion)
			completion();
	}];
}

- (void)cancelThumbnailRequests:(id)requests
{
	[[QLServerThread sharedInstance] cancelThumbnailRequests:requests];
}

- (void)setLastHitDateOfAllCachedThumbnailsToDate:(NSDate *)date withCompletionHandler:(void (^)(void))completion
{
	[[QLServerThread sharedInstance] setLastHitDateOfAllCachedThumbnailsToDate:date];
	if (completion)
		completion();
}

- (void)reset
{
	[[QLServerThread sharedInstance] reset];
}

- (void)getCanGenerateThumbnailsForContentType:(NSString *)type completionHandler:(void (^)(BOOL))completion
{
	CGSize zero = { 0, 0 };
	[self canGenerateThumbnailsForContentType:type atSize:zero completionHandler:completion];
}

- (void)canGenerateThumbnailsForContentType:(NSString *)identifier atSize:(CGSize)size completionHandler:(void (^)(BOOL))completion
{
	UTType *type = identifier ? [UTType _typeWithIdentifier:identifier allowUndeclared:YES] : nil;
	completion(type ? [QLPreviewThumbnailGenerator canGenerateThumbnailForContentType:type atSize:size] : NO);
}

- (void)getAllThumbnailsInfoForCacheAtURL:(NSURL *)url completionHandler:(void (^)(NSArray *))completion
{
	if (self.cacheInspectionAllowed)
		completion([[QLServerThreadInstance cacheThreadForVolume:url] allThumbnailsInfo]);
	else
		completion(@[]);
}

- (void)getInfoForCacheAtURL:(NSURL *)url completionHandler:(void (^)(NSDictionary *))completion
{
	if (self.cacheInspectionAllowed)
		completion([[QLServerThreadInstance cacheThreadForVolume:url] cacheInfo]);
	else
		completion(@{});
}

- (void)getAllThumbnailsForIno:(NSNumber *)ino fsid:(NSArray *)fsid completionHandler:(void (^)(NSArray *))completion
{
	if (!self.cacheInspectionAllowed) {
		completion(@[]);
		return;
	}
	unsigned long long id64 = 0;
	if (fsid && fsid.count == 2)
		id64 = (uint32_t)[fsid[0] intValue] | (unsigned long long)(uint32_t)[fsid[1] intValue] << 32;
	QLCacheThread *thread = [QLServerThreadInstance cacheThreadForVolume:[NSURL fileURLWithPath:@"/"]];
	completion([thread allThumbnailsForIno:ino.unsignedLongLongValue fsid:id64]);
}

- (void)getAllThumbnailsForFPItemID:(id)item completionHandler:(void (^)(NSArray *))completion
{
	if (self.cacheInspectionAllowed)
		completion([[QLServerThreadInstance cacheThreadForProviderDomainID:[item providerDomainID]] allThumbnailsForFPItemID:item]);
	else
		completion(@[]);
}

- (void)fetchAllDataSeparatedVolumesWithCompletionHandler:(void (^)(NSArray *))completion
{
	if (self.cacheInspectionAllowed)
		completion([QLServerThreadInstance allKnownDataSeparatedVolumes]);
	else
		completion(@[]);
}
@end

@interface QLThumbnailsServiceDelegate : NSObject <NSXPCListenerDelegate>
@end
@implementation QLThumbnailsServiceDelegate
- (BOOL)listener:(NSXPCListener *)listener shouldAcceptNewConnection:(NSXPCConnection *)connection
{
	connection.exportedInterface = [QLThumbnailServiceProxy interface];
	connection.exportedObject = [[QLThumbnailsService alloc] initWithClientProcessIdentifier:connection.processIdentifier auditToken:connection.auditToken];
	[connection resume];
	return YES;
}
@end

static NSXPCListener *gListener;
static QLThumbnailsServiceDelegate *gDelegate;
static QLServerThread *gServerThread;

int main(void)
{
	_set_user_dir_suffix("com.apple.quicklook.ThumbnailsAgent");
	QLTSandboxSetProfile("com.apple.quicklook.ThumbnailsAgent", 1);
	@autoreleasepool {
		[QLServerThread setupGeneratorPluginMappping];
		gListener = [[NSXPCListener alloc] initWithMachServiceName:@"com.apple.quicklook.ThumbnailsAgent"];
		gDelegate = [[QLThumbnailsServiceDelegate alloc] init];
		gListener.delegate = gDelegate;
		[gListener resume];
		[QLThumbnailAdditionIndex setUpCleanupXPCActivitySynchronously:YES];
		gServerThread = [QLServerThread sharedInstance];
		[QLCacheDeleteHandler setUpCacheDeleteWithThumbnailAdditionIndex:[QLThumbnailAdditionIndex sharedInstance]];
	}
	[[NSRunLoop mainRunLoop] run];
	LOG("The main run loop should never exit!\n");
	return 0;
}
