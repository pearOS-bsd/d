/* thumbtest: asks the thumbnail agent for thumbnails and calls its XPC methods, to compare Apple's agent and ours.  Built on a Mac with Apple's
 * frameworks: clang -fobjc-arc -framework Foundation -framework AppKit -framework QuickLookThumbnailing -framework UniformTypeIdentifiers -o thumbtest thumbtest.m
 * Usage: thumbtest FILE...  The cache inspection calls answer only a client with the entitlement com.apple.private.quicklook.thumbnailcache.inspector
 * (ad hoc: codesign -f -s - --entitlements, AMFI relaxed).  BSD-2-Clause. */
#import <AppKit/AppKit.h>
#import <QuickLookThumbnailing/QuickLookThumbnailing.h>

@interface QLThumbnailServiceProxy : NSObject
+ (NSXPCInterface *)interface;
@end
@protocol Agent
- (void)canGenerateThumbnailsForContentType:(NSString *)type atSize:(CGSize)size completionHandler:(void (^)(BOOL))completion;
- (void)getCanGenerateThumbnailsForContentType:(NSString *)type completionHandler:(void (^)(BOOL))completion;
- (void)thumbnailsStoreURLForURL:(NSURL *)url completionBlock:(void (^)(NSURL *, NSDictionary *, NSString *, NSError *))completion;
- (void)getInfoForCacheAtURL:(NSURL *)url completionHandler:(void (^)(NSDictionary *))completion;
- (void)getAllThumbnailsInfoForCacheAtURL:(NSURL *)url completionHandler:(void (^)(NSArray *))completion;
- (void)fetchAllDataSeparatedVolumesWithCompletionHandler:(void (^)(NSArray *))completion;
- (void)getAllThumbnailsForIno:(NSNumber *)ino fsid:(NSArray *)fsid completionHandler:(void (^)(NSArray *))completion;
- (void)removeThumbnailAdditionsOnURL:(NSURL *)url completionBlock:(void (^)(BOOL, NSError *))completion;
@end

static int wait_for(dispatch_semaphore_t s, const char *what)
{
	if (dispatch_semaphore_wait(s, dispatch_time(DISPATCH_TIME_NOW, 30 * NSEC_PER_SEC)) == 0)
		return 1;
	printf("%s: timeout\n", what);
	return 0;
}

/* the mean colour of the picture, coarse: equal pictures give equal numbers */
static void describe(CGImageRef image)
{
	size_t w = CGImageGetWidth(image), h = CGImageGetHeight(image);
	unsigned char *p = calloc(w * h, 4);
	CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
	CGContextRef c = CGBitmapContextCreate(p, w, h, 8, w * 4, space, (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
	CGContextDrawImage(c, CGRectMake(0, 0, w, h), image);
	unsigned long long sum[4] = { 0 };
	for (size_t i = 0; i < w * h * 4; i++)
		sum[i & 3] += p[i];
	printf("%zux%zu mean %llu %llu %llu %llu", w, h, sum[0] / (w * h), sum[1] / (w * h), sum[2] / (w * h), sum[3] / (w * h));
	CGContextRelease(c);
	CGColorSpaceRelease(space);
	free(p);
}

int main(int argc, const char **argv)
{
	@autoreleasepool {
		NSXPCConnection *connection = [[NSXPCConnection alloc] initWithMachServiceName:@"com.apple.quicklook.ThumbnailsAgent" options:0];
		connection.remoteObjectInterface = [QLThumbnailServiceProxy interface];
		[connection resume];
		id<Agent> agent = [connection remoteObjectProxyWithErrorHandler:^(NSError *error) {
			printf("xpc error: %s %ld\n", error.domain.UTF8String, (long)error.code);
		}];
		dispatch_semaphore_t s = dispatch_semaphore_create(0);
		for (NSString *type in @[ @"public.plain-text", @"public.png", @"com.adobe.pdf", @"public.item", @"com.example.nothing" ]) {
			[agent canGenerateThumbnailsForContentType:type atSize:CGSizeMake(128, 128) completionHandler:^(BOOL yes) {
				printf("canGenerate %s %d\n", type.UTF8String, yes);
				dispatch_semaphore_signal(s);
			}];
			wait_for(s, "canGenerate");
			[agent getCanGenerateThumbnailsForContentType:type completionHandler:^(BOOL yes) {
				printf("canGenerate(no size) %s %d\n", type.UTF8String, yes);
				dispatch_semaphore_signal(s);
			}];
			wait_for(s, "getCanGenerate");
		}
		[agent getInfoForCacheAtURL:[NSURL fileURLWithPath:@"/"] completionHandler:^(NSDictionary *info) {
			printf("cacheInfo without entitlement: %lu keys\n", (unsigned long)info.count);
			dispatch_semaphore_signal(s);
		}];
		wait_for(s, "getInfo");
		[agent getAllThumbnailsInfoForCacheAtURL:[NSURL fileURLWithPath:@"/"] completionHandler:^(NSArray *all) {
			printf("allThumbnailsInfo without entitlement: %lu\n", (unsigned long)all.count);
			dispatch_semaphore_signal(s);
		}];
		wait_for(s, "getAll");
		[agent fetchAllDataSeparatedVolumesWithCompletionHandler:^(NSArray *all) {
			printf("dataSeparatedVolumes without entitlement: %lu\n", (unsigned long)all.count);
			dispatch_semaphore_signal(s);
		}];
		wait_for(s, "volumes");
		[agent getAllThumbnailsForIno:@2 fsid:@[ @0, @0 ] completionHandler:^(NSArray *all) {
			printf("thumbnailsForIno: %lu\n", (unsigned long)all.count);
			dispatch_semaphore_signal(s);
		}];
		wait_for(s, "ino");
		[agent removeThumbnailAdditionsOnURL:[NSURL fileURLWithPath:@"/nonexistent"] completionBlock:^(BOOL ok, NSError *error) {
			printf("removeAdditions: %d error %s %ld\n", ok, error ? error.domain.UTF8String : "none", (long)error.code);
			dispatch_semaphore_signal(s);
		}];
		wait_for(s, "remove");

		for (int i = 1; i < argc; i++) {
			NSURL *url = [NSURL fileURLWithPath:@(argv[i])];
			__block int replies = 0;
			[agent thumbnailsStoreURLForURL:url completionBlock:^(NSURL *store, NSDictionary *metadata, NSString *extension, NSError *error) {
				printf("storeURL %s: url %d metadata %d extension %d error %s %ld\n", url.lastPathComponent.UTF8String, store != nil, metadata != nil,
				       extension != nil, error ? error.domain.UTF8String : "none", (long)error.code);
				replies++;
				dispatch_semaphore_signal(s);
			}];
			wait_for(s, "storeURL");

			QLThumbnailGenerationRequest *request = [[QLThumbnailGenerationRequest alloc] initWithFileAtURL:url size:CGSizeMake(128, 128) scale:1
				representationTypes:QLThumbnailGenerationRequestRepresentationTypeAll];
			[[QLThumbnailGenerator sharedGenerator] generateRepresentationsForRequest:request updateHandler:
				^(QLThumbnailRepresentation *r, QLThumbnailRepresentationType type, NSError *error) {
				printf("thumbnail %s type %ld: ", url.lastPathComponent.UTF8String, (long)type);
				if (r.CGImage)
					describe(r.CGImage);
				else
					printf("error %s %ld", error.domain.UTF8String, (long)error.code);
				printf("\n");
				if (type == QLThumbnailRepresentationTypeThumbnail)
					dispatch_semaphore_signal(s);
			}];
			wait_for(s, "generate");
			fflush(stdout);
		}
		[connection invalidate];
	}
	return 0;
}
