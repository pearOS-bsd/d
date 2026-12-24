/* filecoordinationd for pearOS: the progress registry com.apple.ProgressReporting of macOS 26.7.2 (/usr/sbin/filecoordinationd, job
 * com.apple.FileCoordination, which also serves com.apple.FileCoordination: not here).  Foundation's NSProgress talks to it with NSXPC:
 *
 *   client -> registry   NSProgressRegistrar
 *     addPublisher:forID:acknowledgementAppBundleIDs:category:fileURL:initialValues:completionHandler:   (-[NSProgress publish])
 *     addSubscriber:forID:appBundleID:fileURL:completionHandler:     (+[NSProgress addSubscriberForFileURL:withPublishingHandler:], the Dock's
 *     addSubscriber:forID:appBundleID:category:completionHandler:     Downloads stack: synchronous, the Dock waits for the completion)
 *     observePublisherForID:values:forKeys:  observePublisherUserInfoForID:value:forKey:   (a publisher's changes)
 *     removePublisherForID:  removeSubscriberForID:
 *   registry -> subscriber   NSProgressSubscriber: addPublisher:forID:withValues:isOld:, the two observe messages, removePublisherForID:
 *   registry -> publisher    NSProgressPublisher: appWithBundleID:didAcknowledgeWithSuccess:   (and the subscribers' cancel/pause/resume/
 *                            prioritize, which go straight to the publisher's proxy handed to them)
 * Captured on the Mac (research/docs/DOCK-SERVICES-2.md 3): a subscriber's completion is answered at once with no arguments, a publisher's
 * with a nil set; a publisher whose file is the subscriber's URL or an item directly in that directory (or whose category is the
 * subscriber's) goes to the subscriber with the publisher's own proxy and its NSProgressValues, isOld NO when it came after the subscriber,
 * YES for the publishers that were there before; every change of the publisher is forwarded as the same message; the publisher is told
 * appWithBundleID:<the subscriber's application> didAcknowledgeWithSuccess:<whether it listed that application>.
 *
 *   filecoordinationd [service-name]     (default com.apple.ProgressReporting; FC_LOG=1 logs to stderr)
 * Our own code (BSD-2-Clause). */
#import "../common/objc-more.h"

static int logging;
static void L(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void L(const char *fmt, ...)
{
	va_list a;

	if (!logging) return;
	va_start(a, fmt); dprintf(2, "filecoordinationd: "); vdprintf(2, fmt, a); dprintf(2, "\n"); va_end(a);
}

@class NSProgressValues;	/* Foundation's own class (NSSecureCoding), carried as it is */
@protocol PRPublisher
- (oneway void)resume;
- (oneway void)cancel;
- (oneway void)pause;
- (oneway void)appWithBundleID:(NSString *)bundleID didAcknowledgeWithSuccess:(BOOL)success;
- (oneway void)prioritize;
@end
@protocol PRSubscriber
- (oneway void)addPublisher:(id <PRPublisher>)publisher forID:(NSString *)i withValues:(NSProgressValues *)values isOld:(BOOL)old;
- (oneway void)observePublisherForID:(NSString *)i values:(NSArray *)values forKeys:(NSArray *)keys;
- (oneway void)observePublisherUserInfoForID:(NSString *)i value:(id)value forKey:(NSString *)key;
- (oneway void)removePublisherForID:(NSString *)i;
@end
@protocol PRRegistrar
- (oneway void)addPublisher:(id <PRPublisher>)publisher forID:(NSString *)i acknowledgementAppBundleIDs:(NSSet *)ack category:(NSString *)category fileURL:(NSURL *)url initialValues:(NSProgressValues *)values completionHandler:(void (^)(NSSet *))done;
- (oneway void)addSubscriber:(id <PRSubscriber>)subscriber forID:(NSString *)i appBundleID:(NSString *)app category:(NSString *)category completionHandler:(void (^)(void))done;
- (oneway void)addSubscriber:(id <PRSubscriber>)subscriber forID:(NSString *)i appBundleID:(NSString *)app fileURL:(NSURL *)url completionHandler:(void (^)(void))done;
- (oneway void)observePublisherForID:(NSString *)i values:(NSArray *)values forKeys:(NSArray *)keys;
- (oneway void)observePublisherUserInfoForID:(NSString *)i value:(id)value forKey:(NSString *)key;
- (oneway void)removePublisherForID:(NSString *)i;
- (oneway void)removeSubscriberForID:(NSString *)i;
@end

/* What a subscriber gets for a publisher: an object of the registry that passes the subscriber's calls on to the publisher's proxy (a proxy
 * cannot be sent over another connection; on the Mac the subscriber also gets a registry-side object: proxy number 2 of its own connection) */
@interface PRForwarder : NSObject <PRPublisher>
@property (strong) id <PRPublisher> target;
@end
@implementation PRForwarder
- (oneway void)resume { [_target resume]; }
- (oneway void)cancel { [_target cancel]; }
- (oneway void)pause { [_target pause]; }
- (oneway void)prioritize { [_target prioritize]; }
- (oneway void)appWithBundleID:(NSString *)b didAcknowledgeWithSuccess:(BOOL)ok { [_target appWithBundleID:b didAcknowledgeWithSuccess:ok]; }
@end

@interface PRPublisherRecord : NSObject
@property (strong) id <PRPublisher> proxy;
@property (strong) PRForwarder *forwarder;
@property (copy) NSString *ident, *category, *path;
@property (strong) NSSet *ack;
@property (strong) id values;		/* NSProgressValues: the initial values (later changes are forwarded, not merged) */
@property (strong) NSXPCConnection *connection;
@end
@implementation PRPublisherRecord @end
@interface PRSubscriberRecord : NSObject
@property (strong) id <PRSubscriber> proxy;
@property (copy) NSString *ident, *app, *category, *path;
@property (strong) NSXPCConnection *connection;
@end
@implementation PRSubscriberRecord @end

static NSMutableDictionary *publishers, *subscribers;	/* id -> record */

static BOOL
matches(PRSubscriberRecord *s, PRPublisherRecord *p)
{
	if (s.category) return p.category && [s.category isEqualToString:p.category];
	if (!s.path || !p.path) return NO;
	return [p.path isEqualToString:s.path] || [p.path.stringByDeletingLastPathComponent isEqualToString:s.path];
}
static void
deliver(PRSubscriberRecord *s, PRPublisherRecord *p, BOOL old)
{
	L("publisher %s -> subscriber %s%s", p.ident.UTF8String, s.ident.UTF8String, old ? " (old)" : "");
	[s.proxy addPublisher:p.forwarder forID:p.ident withValues:p.values isOld:old];
	if (s.app) [p.proxy appWithBundleID:s.app didAcknowledgeWithSuccess:p.ack && [p.ack containsObject:s.app]];
}
static NSString *
standard(NSURL *u)
{
	return u.isFileURL ? u.path.stringByStandardizingPath : nil;
}

@interface PRRegistry : NSObject <PRRegistrar, NSXPCListenerDelegate>
@property (strong) NSXPCConnection *connection;		/* the client this object serves (one per connection) */
@property (strong) NSMutableArray *mine;			/* ids published / subscribed through this connection */
@end
@implementation PRRegistry
- (oneway void)addPublisher:(id <PRPublisher>)publisher forID:(NSString *)i acknowledgementAppBundleIDs:(NSSet *)ack category:(NSString *)category fileURL:(NSURL *)url initialValues:(id)values completionHandler:(void (^)(NSSet *))done
{
	@synchronized (publishers) {
		PRPublisherRecord *p = [PRPublisherRecord new];
	
		p.proxy = publisher; p.forwarder = [PRForwarder new]; p.forwarder.target = publisher; p.ident = i; p.ack = ack; p.category = category; p.path = standard(url); p.values = values; p.connection = _connection;
		L("addPublisher %s file %s category %s", i.UTF8String, p.path ? p.path.UTF8String : "-", category ? category.UTF8String : "-");
		if (done) done(nil);
		if (!i) return;
		[publishers setObject:p forKey:i];
		[_mine addObject:i];
		for (PRSubscriberRecord *s in subscribers.allValues) if (matches(s, p)) deliver(s, p, NO);
	}
}
- (void)addSubscriber:(id <PRSubscriber>)subscriber forID:(NSString *)i appBundleID:(NSString *)app path:(NSString *)path category:(NSString *)category completion:(void (^)(void))done
{
	@synchronized (publishers) {
		PRSubscriberRecord *s = [PRSubscriberRecord new];
	
		s.proxy = subscriber; s.ident = i; s.app = app; s.path = path; s.category = category; s.connection = _connection;
		L("addSubscriber %s app %s file %s category %s", i.UTF8String, app ? app.UTF8String : "-", path ? path.UTF8String : "-", category ? category.UTF8String : "-");
		if (done) done();
		if (!i) return;
		[subscribers setObject:s forKey:i];
		[_mine addObject:i];
		for (PRPublisherRecord *p in publishers.allValues) if (matches(s, p)) deliver(s, p, YES);
	}
}
- (oneway void)addSubscriber:(id <PRSubscriber>)subscriber forID:(NSString *)i appBundleID:(NSString *)app category:(NSString *)category completionHandler:(void (^)(void))done
{
	[self addSubscriber:subscriber forID:i appBundleID:app path:nil category:category completion:done];
}
- (oneway void)addSubscriber:(id <PRSubscriber>)subscriber forID:(NSString *)i appBundleID:(NSString *)app fileURL:(NSURL *)url completionHandler:(void (^)(void))done
{
	[self addSubscriber:subscriber forID:i appBundleID:app path:standard(url) category:nil completion:done];
}
- (oneway void)observePublisherForID:(NSString *)i values:(NSArray *)values forKeys:(NSArray *)keys
{
	@synchronized (publishers) {
		PRPublisherRecord *p = [publishers objectForKey:i];
	
		if (!p) return;
		for (PRSubscriberRecord *s in subscribers.allValues) if (matches(s, p)) [s.proxy observePublisherForID:i values:values forKeys:keys];
	}
}
- (oneway void)observePublisherUserInfoForID:(NSString *)i value:(id)value forKey:(NSString *)key
{
	@synchronized (publishers) {
		PRPublisherRecord *p = [publishers objectForKey:i];
	
		if (!p) return;
		for (PRSubscriberRecord *s in subscribers.allValues) if (matches(s, p)) [s.proxy observePublisherUserInfoForID:i value:value forKey:key];
	}
}
- (oneway void)removePublisherForID:(NSString *)i
{
	@synchronized (publishers) {
		PRPublisherRecord *p = i ? [publishers objectForKey:i] : nil;
	
		if (!p) return;
		L("removePublisher %s", i.UTF8String);
		[publishers removeObjectForKey:i];
		for (PRSubscriberRecord *s in subscribers.allValues) if (matches(s, p)) [s.proxy removePublisherForID:i];
	}
}
- (oneway void)removeSubscriberForID:(NSString *)i
{
	@synchronized (publishers) {
		if (!i) return;
		L("removeSubscriber %s", i.UTF8String);
		[subscribers removeObjectForKey:i];
	}
}
/* the connection went away: its publishers are removed (the subscribers are told), its subscribers dropped */
- (void)clientGone
{
	for (NSString *i in _mine) {
		if ([publishers objectForKey:i]) [self removePublisherForID:i];
		else [subscribers removeObjectForKey:i];
	}
	_mine = nil;
}
- (BOOL)listener:(NSXPCListener *)listener shouldAcceptNewConnection:(NSXPCConnection *)c
{
	NSXPCInterface *pub = [NSXPCInterface interfaceWithProtocol:@protocol(PRPublisher)];
	NSXPCInterface *sub = [NSXPCInterface interfaceWithProtocol:@protocol(PRSubscriber)];
	NSXPCInterface *reg = [NSXPCInterface interfaceWithProtocol:@protocol(PRRegistrar)];
	PRRegistry *r = [PRRegistry new];
	int pid = c.processIdentifier;

	[sub setInterface:pub forSelector:@selector(addPublisher:forID:withValues:isOld:) argumentIndex:0 ofReply:NO];
	[reg setInterface:pub forSelector:@selector(addPublisher:forID:acknowledgementAppBundleIDs:category:fileURL:initialValues:completionHandler:) argumentIndex:0 ofReply:NO];
	[reg setInterface:sub forSelector:@selector(addSubscriber:forID:appBundleID:category:completionHandler:) argumentIndex:0 ofReply:NO];
	[reg setInterface:sub forSelector:@selector(addSubscriber:forID:appBundleID:fileURL:completionHandler:) argumentIndex:0 ofReply:NO];
	r.connection = c;
	r.mine = [NSMutableArray new];
	c.exportedInterface = reg;
	c.exportedObject = r;
	c.invalidationHandler = ^{ L("pid %d gone", pid); @synchronized (publishers) { [r clientGone]; r.connection = nil; } };
	L("connection from pid %d", pid);
	[c resume];
	return YES;
}
@end

/* The file coordination arbiter.  Apple's /usr/sbin/filecoordinationd (Foundation-5026.6.7.5, FCMain.o, decompiled with Ghidra, evidence in
 * docs development/APPS-ON-PEAROS.md, section File coordination) is a host: its entry point makes an NSXPCListener for com.apple.FileCoordination on the main queue and gives
 * it to Foundation's own NSFileAccessArbiter (initWithQueue:isSubarbiter:listener:), which is the listener's delegate and does ALL the work (claims,
 * conflicts, presenters: protocol NSFileAccessArbiterXPCInterface); a second listener, com.apple.ProgressReporting, goes to Foundation's
 * NSProgressRegistrar (initWithQueue:rootFileAccessNode:, the arbiter's rootNode: a progress is matched against the same file tree).  The rest of
 * Apple's main is the MIG server of the kernel's dataless-file upcalls (nspace.c below).  We do the same with the Foundation that runs on pearOS. */
@interface NSObject (FCHost)
+ (void)_setFileNameLocalizationEnabled:(BOOL)on;
- (id)initWithQueue:(dispatch_queue_t)q isSubarbiter:(BOOL)sub listener:(NSXPCListener *)l;
- (id)initWithQueue:(dispatch_queue_t)q rootFileAccessNode:(id)node;
- (id)rootNode;
- (void)_setQueue:(dispatch_queue_t)q;
@end

static id mainArbiter, progressRegistrar;	/* the objects live as long as the process */

/* FC_LOG=1: log the clients of the arbiter (the arbiter itself is the listener's delegate; this one only looks and passes the call on) */
@interface FCLogDelegate : NSObject <NSXPCListenerDelegate>
@end
@implementation FCLogDelegate
- (BOOL)listener:(NSXPCListener *)listener shouldAcceptNewConnection:(NSXPCConnection *)c
{
	BOOL ok = [(id <NSXPCListenerDelegate>)mainArbiter listener:listener shouldAcceptNewConnection:c];

	L("arbiter connection from pid %d: %s", c.processIdentifier, ok ? "accepted" : "refused");
	return ok;
}
@end
static FCLogDelegate *logDelegate;

/* The kernel's side of Apple's daemon (FCMain.o: init_mig_server, vfs_nspace_server and the receive_* routines, decompiled with Ghidra): the MIG server of
 * vfs_nspace (subsystem 867800, xnu osfmk/mach/vfs_nspace.defs) on com.apple.FileCoordination.kernel.ipc = host special port 30.  An I/O on a dataless file
 * or directory asks to materialize it; the arbiter does it with the File Provider of the item, and the answer goes back with sysctl vfs.nspace.complete
 * {request id, errno[, generation count[, sync root]]}.  Messages from anything but the kernel are refused (the audit token of the trailer). */
typedef struct { unsigned val[8]; } fc_audit_token_t;
typedef struct { unsigned bits, size, remote, local, voucher; int id; unsigned char ndr[8]; unsigned req_id, a, b; } fc_msg_t;	/* a, b: the first arguments */

@interface NSObject (FCMaterialize)
+ (id)fileMaterializationInfoWithOperation:(unsigned)op size:(long long)size offset:(long long)offset;
+ (id)kernelMaterializationInfoWithOperation:(unsigned)op;
+ (id)partialFolderMaterializationInfoWithOperation:(unsigned)op fileName:(const char *)name;
+ (id)fileURLWithFileSystemRepresentation:(const char *)path isDirectory:(BOOL)dir relativeToURL:(id)base;
+ (id)numberWithUnsignedInt:(unsigned)n;
- (void)makeProviderMaterializeFileAtURL:(id)url kernelInfo:(id)info withRequestID:(id)rid fromProcess:(fc_audit_token_t)who completionHandler:(void (^)(unsigned long long, id))done;
- (void)resolveReparentRequestOfFileAtURL:(id)url toDestinationDirectory:(id)dir withRequestID:(id)rid operation:(unsigned)op fromProcess:(fc_audit_token_t)who completionHandler:(void (^)(unsigned long long, unsigned long long, id))done;
- (void)cancelMaterializationWithRequestID:(id)rid;
- (long)code;
- (id)domain;
@end

extern int sysctlbyname(const char *, void *, unsigned long *, void *, unsigned long);
extern unsigned bootstrap_port;
extern int bootstrap_check_in(unsigned bp, const char *name, unsigned *port);
typedef struct dispatch_source_s *dispatch_source_t;
extern dispatch_queue_t dispatch_queue_create(const char *, void *);
extern dispatch_source_t dispatch_source_create(const void *type, unsigned long handle, unsigned long mask, dispatch_queue_t q);
extern void dispatch_source_set_event_handler(dispatch_source_t, void (^)(void));
extern void dispatch_resume(void *);
extern long dispatch_mig_server(dispatch_source_t ds, unsigned long maxmsgsz, int (*demux)(void *, void *));
extern char _dispatch_source_type_mach_recv;

static void
nspace_complete(unsigned req, unsigned long long gencount, unsigned long long syncroot, int err)
{
	struct { unsigned id; int error; unsigned long long gencount, syncroot; } c = { req, err, gencount, syncroot };

	L("nspace response %u: errno %d", req, err);
	sysctlbyname("vfs.nspace.complete", 0, 0, &c, syncroot ? 24 : gencount ? 16 : 8);
}

/* the errno of an NSError (nspaceErrnoFromNSError) */
static int
nspace_errno(id error)
{
	long code = [(NSObject *)error code];
	NSString *domain = [(NSObject *)error domain];

	if (code == -1005) return 70;		/* ESTALE */
	if (code == -1000) return 81;		/* ENEEDAUTH */
	if (code == 1) return [domain isEqualToString:@"NSPOSIXErrorDomain"] ? 1 : 60;
	if (code == 3072 && [domain isEqualToString:@"NSCocoaErrorDomain"]) return 89;	/* NSUserCancelledError: ECANCELED */
	return 60;				/* ETIMEDOUT */
}

static void
nspace_materialize(unsigned req, const char *path, id info, fc_audit_token_t who)
{
	id url = [objc_getClass("NSURL") fileURLWithFileSystemRepresentation:path isDirectory:NO relativeToURL:nil];

	if (!url) { nspace_complete(req, 0, 0, 12 /* ENOMEM */); return; }
	[(NSObject *)mainArbiter makeProviderMaterializeFileAtURL:url kernelInfo:info withRequestID:[objc_getClass("NSNumber") numberWithUnsignedInt:req] fromProcess:who
	    completionHandler:^(unsigned long long gencount, id error) { nspace_complete(req, gencount, 0, error ? nspace_errno(error) : 0); }];
}

static void
nspace_reparent(unsigned req, unsigned op, const char *from, const char *to, fc_audit_token_t who)
{
	id url = [objc_getClass("NSURL") fileURLWithFileSystemRepresentation:from isDirectory:NO relativeToURL:nil];
	id dir = [objc_getClass("NSURL") fileURLWithFileSystemRepresentation:to isDirectory:YES relativeToURL:nil];

	if (!url || !dir) { nspace_complete(req, 0, 0, 12); return; }
	[(NSObject *)mainArbiter resolveReparentRequestOfFileAtURL:url toDestinationDirectory:dir withRequestID:[objc_getClass("NSNumber") numberWithUnsignedInt:req]
	    operation:op fromProcess:who completionHandler:^(unsigned long long syncroot, unsigned long long gencount, id error) {
		nspace_complete(req, gencount, syncroot, error ? nspace_errno(error) : 0); }];
}

static int
terminated(const unsigned char *p, unsigned long max)
{
	unsigned long i;

	for (i = 0; i < max; i++) if (!p[i]) return 1;
	return 0;
}

#define	NS_PATH	8192
/* the demultiplexer: 1 when the message was one of ours.  reply: header, NDR, return code (and the out value of the deprecated calls) */
static int
nspace_demux(void *request, void *reply)
{
	fc_msg_t *m = request;
	unsigned char *p = request, *r = reply;
	unsigned *rh = reply;
	const unsigned *trailer = (const unsigned *)(p + ((m->size + 3) & ~3u));
	int code = 0, fromKernel = trailer[1] >= 52, i;
	fc_audit_token_t who = { { 0 } };

	rh[0] = m->bits & 0x1f; rh[1] = 36; rh[2] = m->remote; rh[3] = 0; rh[4] = 0; rh[5] = m->id + 100;
	for (i = 0; i < 8; i++) r[24 + i] = m->ndr[i];
	for (i = 0; fromKernel && i < 8; i++) if (trailer[5 + i]) fromKernel = 0;

	@autoreleasepool {
		switch (m->id) {
		case 867800:				/* nspace_handle(pid, path): deprecated, EIO */
			if (m->size != 4132 || !terminated(p + 36, 4096)) { code = -304; break; }
			L("nspace_handle (deprecated)");
			code = 5;				/* KERN_FAILURE, as Apple answers */
			break;
		case 867801:				/* nspace_resolve_cancel(req_id) */
			if (m->size != 36) { code = -304; break; }
			L("nspace cancel %u", m->req_id);
			[(NSObject *)mainArbiter cancelMaterializationWithRequestID:[objc_getClass("NSNumber") numberWithUnsignedInt:m->req_id]];
			break;
		case 867802:				/* nspace_resolve_path(req_id, pid, op, path) */
			if (m->size != 44 + NS_PATH || !terminated(p + 44, NS_PATH)) { code = -304; break; }
			nspace_materialize(m->req_id, (const char *)p + 44, [objc_getClass("NSFileProviderKernelMaterializationInfo") kernelMaterializationInfoWithOperation:m->b], who);
			rh[1] = 40; rh[9] = 0;		/* out resolve_error */
			break;
		case 867803:				/* vfs_resolve_file(req_id, pid, op, offset, size, path) */
			if (m->size != 60 + NS_PATH || !terminated(p + 60, NS_PATH)) { code = -304; break; }
			nspace_materialize(m->req_id, (const char *)p + 60, [objc_getClass("NSFileProviderKernelMaterializationInfo")
			    fileMaterializationInfoWithOperation:m->b size:*(long long *)(p + 52) offset:*(long long *)(p + 44)], who);
			break;
		case 867804:				/* vfs_resolve_dir(req_id, pid, op, file_name, path) */
			if (m->size != 44 + 2 * NS_PATH || !terminated(p + 44, NS_PATH) || !terminated(p + 44 + NS_PATH, NS_PATH)) { code = -304; break; }
			nspace_materialize(m->req_id, (const char *)p + 44 + NS_PATH, m->b == 0x4000 ?
			    [objc_getClass("NSFileProviderKernelMaterializationInfo") partialFolderMaterializationInfoWithOperation:0x4000 fileName:(const char *)p + 44] :
			    [objc_getClass("NSFileProviderKernelMaterializationInfo") kernelMaterializationInfoWithOperation:m->b], who);
			break;
		case 867805:				/* vfs_resolve_file_with_audit_token(req_id, op, offset, size, path, req_atoken) */
		case 867806:				/* vfs_resolve_dir_with_audit_token(req_id, op, file_name, path, req_atoken) */
		case 867807: {				/* vfs_resolve_reparent_with_audit_token(req_id, op, path, dest_path, req_atoken) */
			unsigned long size = m->id == 867805 ? 88 + NS_PATH : 72 + 2 * NS_PATH;
			const unsigned char *s1 = p + (m->id == 867805 ? 56 : 40), *s2 = s1 + NS_PATH;

			if (m->size != size || !terminated(s1, NS_PATH) || (m->id != 867805 && !terminated(s2, NS_PATH))) { code = -304; break; }
			if (trailer[0] != 0 || trailer[1] < 52) { code = -309; break; }
			for (i = 0; i < 8; i++) who.val[i] = ((const unsigned *)(p + size - 32))[i];
			if (!fromKernel) { nspace_complete(m->req_id, 0, 0, 1 /* EPERM */); break; }
			if (m->id == 867807) { nspace_reparent(m->req_id, m->a, (const char *)s1, (const char *)s2, who); break; }
			if (m->id == 867805) {
				L("nspace request %u from pid %u: file %s", m->req_id, who.val[5], s1);
				nspace_materialize(m->req_id, (const char *)s1, [objc_getClass("NSFileProviderKernelMaterializationInfo")
				    fileMaterializationInfoWithOperation:m->a size:*(long long *)(p + 48) offset:*(long long *)(p + 40)], who);
				break;
			}
			L("nspace request %u from pid %u: directory %s %s", m->req_id, who.val[5], s2, s1);
			nspace_materialize(m->req_id, (const char *)s2, m->a == 0x4000 ?
			    [objc_getClass("NSFileProviderKernelMaterializationInfo") partialFolderMaterializationInfoWithOperation:0x4000 fileName:(const char *)s1] :
			    [objc_getClass("NSFileProviderKernelMaterializationInfo") kernelMaterializationInfoWithOperation:m->a], who);
			break;
		}
		default:
			*(int *)(r + 32) = -303;	/* MIG_BAD_ID */
			return 0;
		}
	}
	*(int *)(r + 32) = code;
	return 1;
}

static void
serve_nspace(void)
{
	static unsigned port;
	static dispatch_source_t source;
	int one = 1;

	if (sysctlbyname("vfs.nspace.resolver", 0, 0, &one, sizeof(one)) != 0) {
		dprintf(2, "filecoordinationd is unable to mark itself as an nspace resolver\n");
		return;
	}
	if (bootstrap_check_in(bootstrap_port, "com.apple.FileCoordination.kernel.ipc", &port) != 0) {
		dprintf(2, "filecoordinationd: no com.apple.FileCoordination.kernel.ipc\n");
		return;
	}
	source = dispatch_source_create(&_dispatch_source_type_mach_recv, port, 0, dispatch_queue_create("com.apple.FileCoordination.fault-mig", 0));
	dispatch_source_set_event_handler(source, ^{ dispatch_mig_server(source, 0x4048, nspace_demux); });
	dispatch_resume(source);
	L("serving com.apple.FileCoordination.kernel.ipc");
}

static int
serve_arbiter(void)
{
	Class arbiterClass = objc_getClass("NSFileAccessArbiter"), registrarClass = objc_getClass("NSProgressRegistrar");
	NSXPCListener *l;

	if (!arbiterClass) return 0;
	[objc_getClass("NSError") _setFileNameLocalizationEnabled:NO];
	l = [[NSXPCListener alloc] initWithMachServiceName:@"com.apple.FileCoordination"];
	[(id)l _setQueue:dispatch_get_main_queue()];
	mainArbiter = [[arbiterClass alloc] initWithQueue:dispatch_get_main_queue() isSubarbiter:NO listener:l];
	if (logging) { logDelegate = [FCLogDelegate new]; l.delegate = logDelegate; } else l.delegate = mainArbiter;
	[l resume];
	L("serving com.apple.FileCoordination with Foundation's NSFileAccessArbiter");
	if (registrarClass) {
		NSXPCListener *p = [[NSXPCListener alloc] initWithMachServiceName:@"com.apple.ProgressReporting"];

		progressRegistrar = [[registrarClass alloc] initWithQueue:dispatch_get_main_queue() rootFileAccessNode:[mainArbiter rootNode]];
		p.delegate = progressRegistrar;
		[p resume];
		L("serving com.apple.ProgressReporting with Foundation's NSProgressRegistrar");
	} else {
		/* a Foundation without the registrar class: our own registry (same wire, see above) */
		publishers = [NSMutableDictionary new];
		subscribers = [NSMutableDictionary new];
		PRRegistry *d = [PRRegistry new];
		NSXPCListener *q = [[NSXPCListener alloc] initWithMachServiceName:@"com.apple.ProgressReporting"];

		progressRegistrar = d;
		q.delegate = d;
		[q resume];
		L("serving com.apple.ProgressReporting with our registry");
	}
	serve_nspace();
	return 1;
}

int main(int argc, char **argv)
{
	@autoreleasepool {
		logging = getenv("FC_LOG") != 0;
		/* no argument: the arbiter and the registrar as Apple's daemon; a service name: only our own progress registry on that name (tests) */
		if (argc <= 1 && !getenv("FC_OWN_PROGRESS_ONLY") && serve_arbiter()) {
			extern void dispatch_main(void);
			dispatch_main();
		}
		const char *name = argc > 1 ? argv[1] : "com.apple.ProgressReporting";
		publishers = [NSMutableDictionary new];
		subscribers = [NSMutableDictionary new];
		PRRegistry *d = [PRRegistry new];
		NSXPCListener *l = [[NSXPCListener alloc] initWithMachServiceName:[NSString stringWithUTF8String:name]];
		l.delegate = d;
		[l resume];
		L("serving %s", name);
		[[NSRunLoop currentRunLoop] run];
	}
	return 0;
}
