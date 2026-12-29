/* sharedfilelistd: the lists behind LSSharedFileList (recent items, the Finder sidebar, servers, projects), for the
 * user who runs it, as macOS 26.7.2's /System/Library/CoreServices/sharedfilelistd serves them: the Mach service
 * com.apple.coreservices.sharedfilelistd.xpc, the SFLServiceProtocol over NSXPC (SFLWire.h of CoreServices), the
 * .sfl4 files under ~/Library/Application Support/com.apple.sharedfilelist/ and the distributed notification
 * com.apple.sharedfilelist.change.  Behaviour read from Apple's daemon (research: docs
 * development/SHAREDFILELIST.md) and checked with both clients (test/). */
#import <Foundation/Foundation.h>
#include <signal.h>
#include <stdlib.h>
#import "SFLWire.h"
#import <objc/runtime.h>

#define P @"com.apple.LSSharedFileList."

@interface NSXPCConnection (PearAuditToken)
- (audit_token_t)auditToken;
@end
extern OSStatus LSOpenCFURLRef(CFURLRef url, CFURLRef *launched);

static NSString *StoreDir;

/* ---- what each list is (Apple's: Resources/ListConfigurations of the framework) ---- */
@interface Config : NSObject {
@public
	BOOL recent;                  /* newest kept, trimmed to MaxAmount */
	BOOL volumes;                 /* FavoriteVolumes */
	NSDictionary *defaults, *forced, *itemForced;
	NSArray *defaultItems;        /* { URL, CustomItemProperties } */
}
@end
@implementation Config
@end

static NSString *Folder(NSSearchPathDirectory d, NSSearchPathDomainMask m)
{
	NSString *p = NSSearchPathForDirectoriesInDomains(d, m, YES).firstObject;
	return p ? [NSURL fileURLWithPath:p isDirectory:YES].absoluteString : nil;
}

static NSDictionary *Default(NSString *url, NSString *special)
{
	return @{ @"URL": url, @"CustomItemProperties": special ? @{ SFLK_SPECIAL: [P stringByAppendingString:special] } : @{} };
}

static Config *ConfigFor(NSString *identifier)
{
	Config *c = [Config new];
	NSString *n = [identifier hasPrefix:P] ? [identifier substringFromIndex:P.length] : identifier;
	NSDictionary *templ = @{ P @"ForceTemplateIcons": @YES }, *noTempl = @{ P @"ForceTemplateIcons": @NO };
	NSDictionary *server = @{ P @"OverrideIcon.OSType": @"srvr" };
	if ([n isEqualToString:@"RecentDocuments"] || [n isEqualToString:@"RecentApplications"] || [n isEqualToString:@"RecentHosts"] ||
		[n isEqualToString:@"RecentServers"] || [n hasPrefix:@"ApplicationRecentDocuments/"]) {
		c->recent = YES;
		c->defaults = @{ SFLK_MAX: @10 };
		if ([n isEqualToString:@"RecentHosts"] || [n isEqualToString:@"RecentServers"]) c->itemForced = server;
	} else if ([n isEqualToString:@"FavoriteItems"]) {
		c->forced = templ;
		NSMutableArray *a = [NSMutableArray array];
		NSString *apps = Folder(NSApplicationDirectory, NSLocalDomainMask), *desk = Folder(NSDesktopDirectory, NSUserDomainMask),
			*docs = Folder(NSDocumentDirectory, NSUserDomainMask), *down = Folder(NSDownloadsDirectory, NSUserDomainMask);
		for (NSString *u in [NSArray arrayWithObjects:apps ?: @"", desk ?: @"", docs ?: @"", down ?: @"", nil])
			if (u.length) [a addObject:Default(u, nil)];
		c->defaultItems = a;
	} else if ([n isEqualToString:@"FavoriteServers"]) {
		c->forced = noTempl;
		c->itemForced = server;
	} else if ([n isEqualToString:@"SavedSearches"]) {
		c->forced = noTempl;
	} else if ([n isEqualToString:@"AutomountedServers"]) {
		c->forced = templ;
	} else if ([n isEqualToString:@"TopSidebarSection"]) {
		c->forced = templ;
		c->defaultItems = @[ Default(@"file:///System/Library/CoreServices/Finder.app/Contents/Resources/MyLibraries/myDocuments.cannedSearch", nil),
			Default(@"file:///System/Library/CoreServices/Finder.app/Contents/Resources/MyLibraries/SharedDocuments.cannedSearch", nil) ];
	} else if ([n isEqualToString:@"FavoriteVolumes"]) {
		c->volumes = YES;
		c->forced = templ;
		NSString *v = P @"FavoriteVolumes.";
		c->defaults = @{ [v stringByAppendingString:@"ComputerIsVisible"]: @YES, [v stringByAppendingString:@"ShowEjectableVolumes"]: @YES,
			[v stringByAppendingString:@"ShowHardDrives"]: @YES, [v stringByAppendingString:@"ShowHardDrivesExceptions"]: @YES,
			[v stringByAppendingString:@"ShowNetworkVolumes"]: @YES };
		c->defaultItems = @[ Default(@"nwnode://domain-AirDrop", @"IsMeetingRoom"), Default(@"com-apple-sfl://" P @"IsComputer", @"IsComputer"),
			Default(@"com-apple-sfl://" P @"IsICloudDrive", @"IsICloudDrive"), Default(@"file:///", nil),
			Default(@"com-apple-sfl://" P @"IsRemoteDisc", @"IsRemoteDisc"), Default(@"x-finder:Trash", @"IsTrash") ];
	}
	return c;
}

/* ---- bookmarks ---- */
static NSData *Bookmark(NSURL *u)
{
	return [u bookmarkDataWithOptions:0 includingResourceValuesForKeys:nil relativeToURL:nil error:NULL];
}

/* what a bookmark points at, without touching the disk or the network: the same file inserted twice is one item */
static NSString *Target(NSData *b)
{
	if (!b) return nil;
	NSString *path = [NSURL resourceValuesForKeys:@[NSURLPathKey] fromBookmarkData:b][NSURLPathKey];
	if (path) return path;
	BOOL stale;
	return [NSURL URLByResolvingBookmarkData:b options:NSURLBookmarkResolutionWithoutUI | NSURLBookmarkResolutionWithoutMounting
		relativeToURL:nil bookmarkDataIsStale:&stale error:NULL].absoluteString;
}

/* ---- one list ---- */
@interface List : NSObject {
@public
	NSString *identifier;
	Config *config;
	NSMutableArray<_SFLItem *> *items;
	NSMutableDictionary<NSUUID *, NSDictionary *> *kept;     /* keys of a stored item we do not interpret */
	NSMutableDictionary *properties;
	unsigned long long seed;
	BOOL dirty;
}
@end
@implementation List
@end

static NSString *PathFor(List *l)
{
	return [[StoreDir stringByAppendingPathComponent:l->identifier] stringByAppendingPathExtension:@"sfl4"];
}

static _SFLItem *ItemFor(NSData *bookmark, NSString *name, NSDictionary *props, NSUUID *uuid)
{
	_SFLItem *i = SFLNewItem();
	i.identifier = uuid ?: [NSUUID UUID];
	i.name = name;
	i.bookmark = bookmark;
	i.properties = props ?: @{};
	i.seed = 1;
	return i;
}

static NSSet *StoreClasses(void)
{
	return [NSSet setWithObjects:[NSDictionary class], [NSArray class], [NSString class], [NSNumber class], [NSData class], [NSDate class], [NSURL class], [NSUUID class], nil];
}

static void Load(List *l)
{
	NSData *d = [NSData dataWithContentsOfFile:PathFor(l)];
	NSDictionary *root = d ? [NSKeyedUnarchiver unarchivedObjectOfClasses:StoreClasses() fromData:d error:NULL] : nil;
	if ([root isKindOfClass:[NSDictionary class]]) {
		if ([root[@"properties"] isKindOfClass:[NSDictionary class]]) [l->properties addEntriesFromDictionary:root[@"properties"]];
		for (NSDictionary *e in [root[@"items"] isKindOfClass:[NSArray class]] ? root[@"items"] : @[]) {
			if (![e isKindOfClass:[NSDictionary class]] || ![e[@"Bookmark"] isKindOfClass:[NSData class]]) continue;
			_SFLItem *i = ItemFor(e[@"Bookmark"], e[@"Name"], e[@"CustomItemProperties"], [[NSUUID alloc] initWithUUIDString:e[@"uuid"] ?: @""]);
			[l->items addObject:i];
			l->kept[i.identifier] = e;
		}
		return;
	}
	if (d) NSLog(@"sharedfilelistd: %@ is not a list file, started empty", PathFor(l));
	for (NSDictionary *e in l->config->defaultItems) {
		NSData *b = Bookmark([NSURL URLWithString:e[@"URL"]]);
		if (b) [l->items addObject:ItemFor(b, nil, e[@"CustomItemProperties"], nil)];
	}
}

/* FavoriteVolumes: the mounted volumes join the special places */
static void SyncVolumes(List *l)
{
	for (NSURL *u in [[NSFileManager defaultManager] mountedVolumeURLsIncludingResourceValuesForKeys:nil options:NSVolumeEnumerationSkipHiddenVolumes]) {
		NSString *path = u.path;
		BOOL have = NO;
		for (_SFLItem *i in l->items) if ([Target(i.bookmark) isEqualToString:path]) { have = YES; break; }
		NSData *b = have ? nil : Bookmark(u);
		if (b) { [l->items addObject:ItemFor(b, nil, nil, nil)]; l->dirty = YES; }
	}
}

static void Save(List *l)
{
	if (!l->dirty) return;
	NSMutableArray *a = [NSMutableArray array];
	for (_SFLItem *i in l->items) {
		NSMutableDictionary *e = [NSMutableDictionary dictionaryWithDictionary:l->kept[i.identifier] ?: @{ @"visibility": @0 }];
		e[@"uuid"] = i.identifier.UUIDString;
		e[@"Bookmark"] = i.bookmark;
		e[@"CustomItemProperties"] = [i.properties copy];
		if (i.name) e[@"Name"] = i.name; else [e removeObjectForKey:@"Name"];
		[a addObject:[NSDictionary dictionaryWithDictionary:e]];
	}
	NSError *err = nil;
	NSData *d = [NSKeyedArchiver archivedDataWithRootObject:@{ @"items": [NSArray arrayWithArray:a], @"properties": [NSDictionary dictionaryWithDictionary:l->properties] }
		requiringSecureCoding:YES error:&err];
	NSString *p = PathFor(l);
	[[NSFileManager defaultManager] createDirectoryAtPath:p.stringByDeletingLastPathComponent withIntermediateDirectories:YES attributes:nil error:NULL];
	if (![d writeToFile:p options:NSDataWritingAtomic error:&err]) NSLog(@"sharedfilelistd: cannot write %@: %@", p, err);
	else l->dirty = NO;
}

/* ---- the daemon's state, all on one queue ---- */
static dispatch_queue_t Queue;
static NSMutableDictionary<NSString *, List *> *Lists;

static List *ListFor(NSString *identifier)
{
	/* the identifier is a file name under the store: nothing that leaves it */
	if (![identifier isKindOfClass:[NSString class]] || !identifier.length || identifier.isAbsolutePath ||
		[identifier.pathComponents containsObject:@".."]) return nil;
	List *l = Lists[identifier];
	if (!l) {
		l = [List new];
		l->identifier = identifier;
		l->config = ConfigFor(identifier);
		l->items = [NSMutableArray array];
		l->kept = [NSMutableDictionary dictionary];
		l->properties = [NSMutableDictionary dictionaryWithDictionary:l->config->defaults ?: @{}];
		l->seed = arc4random();
		NSString *parent = identifier.stringByDeletingLastPathComponent;
		if ([parent hasSuffix:@"ApplicationRecentDocuments"]) l->properties[P @"AppIdentifier"] = identifier.lastPathComponent;
		Load(l);
		[l->properties addEntriesFromDictionary:l->config->forced ?: @{}];
		Lists[identifier] = l;
	}
	if (l->config->volumes) SyncVolumes(l);
	return l;
}

static _SFLList *Wire(List *l)
{
	_SFLList *w = [[objc_getClass("_SFLList") alloc] initWithIdentifier:l->identifier items:[[NSArray alloc] initWithArray:l->items copyItems:YES]
		properties:[NSDictionary dictionaryWithDictionary:l->properties]];
	w.seed = l->seed;
	return w;
}

static void Changed(List *l, NSData *originator)
{
	l->seed = arc4random();
	l->dirty = YES;
	[[NSDistributedNotificationCenter defaultCenter] postNotificationName:SFL_CHANGE object:l->identifier
		userInfo:originator ? @{ @"originatorAuditToken": originator } : @{} deliverImmediately:YES];
	dispatch_after(dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC), Queue, ^{ Save(l); });
}

static NSUInteger IndexOf(List *l, _SFLItem *item)
{
	for (NSUInteger k = 0; k < l->items.count; k++)
		if ([l->items[k].identifier isEqual:item.identifier]) return k;
	NSString *t = Target(item.bookmark);
	if (t)
		for (NSUInteger k = 0; k < l->items.count; k++)
			if ([Target(l->items[k].bookmark) isEqualToString:t]) return k;
	return NSNotFound;
}

/* the item `from` changes the stored `to`: properties are merged (NSNull removes one), name and bookmark replaced */
static void Merge(_SFLItem *to, _SFLItem *from)
{
	NSMutableDictionary *p = [NSMutableDictionary dictionaryWithDictionary:to.properties ?: @{}];
	[p addEntriesFromDictionary:from.properties ?: @{}];
	for (id k in p.allKeys) if (p[k] == [NSNull null]) [p removeObjectForKey:k];
	to.properties = p;
	to.name = from.name;
	if (from.bookmark) to.bookmark = from.bookmark;
	to.seed = to.seed + 1;
}

static void Trim(List *l)
{
	NSInteger max = [l->properties[SFLK_MAX] integerValue];
	if (l->config->recent && max > 0)
		while (l->items.count > (NSUInteger)max) [l->items removeLastObject];
}

static _SFLItem *InsertItem(List *l, _SFLItem *item, NSUInteger index)
{
	NSUInteger old = IndexOf(l, item);
	_SFLItem *stored = item;
	if (old != NSNotFound) {
		if (index != NSNotFound && old < index && index > 0) index--;
		stored = l->items[old];
		[l->items removeObjectAtIndex:old];
		Merge(stored, item);
	} else {
		stored.seed = 1;
		NSMutableDictionary *p = [NSMutableDictionary dictionaryWithDictionary:item.properties ?: @{}];
		for (id k in p.allKeys) if (p[k] == [NSNull null]) [p removeObjectForKey:k];
		stored.properties = p;
	}
	if (l->config->itemForced) {
		NSMutableDictionary *p = [NSMutableDictionary dictionaryWithDictionary:stored.properties ?: @{}];
		[p addEntriesFromDictionary:l->config->itemForced];
		stored.properties = p;
	}
	[l->items insertObject:stored atIndex:MIN(index, l->items.count)];
	Trim(l);
	return stored;
}

/* ---- a client ---- */
static NSError *Fail(NSInteger code) { return [NSError errorWithDomain:NSOSStatusErrorDomain code:code userInfo:nil]; }

@interface Client : NSObject <SFLServiceProtocol> {
@public
	__weak NSXPCConnection *connection;
}
@end

@implementation Client
- (NSData *)token
{
	audit_token_t t = connection.auditToken;
	return [NSData dataWithBytes:&t length:sizeof t];
}
- (void)getListWithIdentifier:(NSString *)identifier reply:(void (^)(_SFLList *, NSError *))reply
{
	dispatch_sync(Queue, ^{
		List *l = ListFor(identifier);
		reply(l ? Wire(l) : nil, l ? nil : Fail(-50));
		if (l && l->dirty) Save(l);
	});
}
- (void)insertItem:(_SFLItem *)item atIndex:(NSUInteger)index listIdentifier:(NSString *)identifier reply:(void (^)(_SFLList *, _SFLItem *, NSError *))reply
{
	NSData *from = self.token;
	dispatch_sync(Queue, ^{
		List *l = ListFor(identifier);
		if (!l || !item.bookmark) { reply(nil, nil, Fail(-50)); return; }
		if (!item.identifier) item.identifier = [NSUUID UUID];
		_SFLItem *stored = InsertItem(l, item, index);
		Changed(l, from);
		reply(Wire(l), [stored copy], nil);
	});
}
- (void)change:(NSString *)identifier reply:(void (^)(_SFLList *, NSError *))reply with:(BOOL (^)(List *))change
{
	NSData *from = self.token;
	dispatch_sync(Queue, ^{
		List *l = ListFor(identifier);
		if (!l || !change(l)) { reply(nil, Fail(-50)); return; }
		Changed(l, from);
		reply(Wire(l), nil);
	});
}
- (void)updateItem:(_SFLItem *)item listIdentifier:(NSString *)identifier reply:(void (^)(_SFLList *, NSError *))reply
{
	[self change:identifier reply:reply with:^BOOL(List *l) {
		NSUInteger k = IndexOf(l, item);
		if (k == NSNotFound) return NO;
		Merge(l->items[k], item);
		return YES;
	}];
}
- (void)removeItem:(_SFLItem *)item listIdentifier:(NSString *)identifier reply:(void (^)(_SFLList *, NSError *))reply
{
	[self change:identifier reply:reply with:^BOOL(List *l) {
		NSUInteger k = IndexOf(l, item);
		if (k == NSNotFound) return NO;
		[l->items removeObjectAtIndex:k];
		return YES;
	}];
}
- (void)removeItemsWithIdentifiers:(NSArray *)identifiers listIdentifier:(NSString *)identifier reply:(void (^)(_SFLList *, NSError *))reply
{
	[self change:identifier reply:reply with:^BOOL(List *l) {
		for (NSUInteger k = l->items.count; k-- > 0;)
			if ([identifiers containsObject:l->items[k].identifier]) [l->items removeObjectAtIndex:k];
		return YES;
	}];
}
- (void)updateProperties:(NSDictionary *)props listIdentifier:(NSString *)identifier reply:(void (^)(_SFLList *, NSError *))reply
{
	[self change:identifier reply:reply with:^BOOL(List *l) {
		if (![props isKindOfClass:[NSDictionary class]]) return NO;
		[l->properties addEntriesFromDictionary:props];
		for (id k in l->properties.allKeys) if (l->properties[k] == [NSNull null]) [l->properties removeObjectForKey:k];
		Trim(l);
		return YES;
	}];
}
- (NSData *)bookmarkOf:(NSUUID *)item list:(NSString *)identifier
{
	__block NSData *b = nil;
	dispatch_sync(Queue, ^{
		for (_SFLItem *i in ListFor(identifier)->items) if ([i.identifier isEqual:item]) b = i.bookmark;
	});
	return b;
}
- (void)resolveItemWithIdentifier:(NSUUID *)item listIdentifier:(NSString *)identifier options:(NSUInteger)options reply:(void (^)(NSURL *, NSString *, BOOL, NSError *))reply
{
	NSData *b = [self bookmarkOf:item list:identifier];
	NSError *e = nil;
	BOOL stale = NO;
	NSURL *u = b ? [NSURL URLByResolvingBookmarkData:b options:options relativeToURL:nil bookmarkDataIsStale:&stale error:&e] : nil;
	NSString *name = nil;
	[u getResourceValue:&name forKey:NSURLLocalizedNameKey error:NULL];
	reply(u, name, stale, u ? nil : e ?: Fail(-50));
}
- (void)openItemWithIdentifier:(NSUUID *)item listIdentifier:(NSString *)identifier reply:(void (^)(NSError *))reply
{
	NSData *b = [self bookmarkOf:item list:identifier];
	BOOL stale;
	NSURL *u = b ? [NSURL URLByResolvingBookmarkData:b options:0 relativeToURL:nil bookmarkDataIsStale:&stale error:NULL] : nil;
	OSStatus st = u ? LSOpenCFURLRef((__bridge CFURLRef)u, NULL) : -43;
	reply(st ? Fail(st) : nil);
}
- (void)clearList:(NSString *)identifier authorization:(id)authorization reply:(void (^)(NSError *))reply
{
	[self change:identifier reply:^(_SFLList *l, NSError *e) { reply(e); } with:^BOOL(List *l) { [l->items removeAllObjects]; return YES; }];
}
- (void)resetList:(NSString *)identifier authorization:(id)authorization reply:(void (^)(NSError *))reply
{
	dispatch_sync(Queue, ^{
		List *l = ListFor(identifier);
		if (!l) { reply(Fail(-50)); return; }
		[[NSFileManager defaultManager] removeItemAtPath:PathFor(l) error:NULL];
		[Lists removeObjectForKey:identifier];
		Changed(ListFor(identifier), nil);
		reply(nil);
	});
}
- (void)exportStoreToPath:(NSString *)path authorization:(id)authorization reply:(void (^)(NSString *, NSError *))reply
{
	/* Apple's asks for an entitlement that only its sfltool has */
	reply(nil, Fail(-5000));
}
@end

@interface Listener : NSObject <NSXPCListenerDelegate>
@end
@implementation Listener
- (BOOL)listener:(NSXPCListener *)listener shouldAcceptNewConnection:(NSXPCConnection *)c
{
	if (c.effectiveUserIdentifier != getuid()) return NO;     /* a user's lists are that user's */
	Client *client = [Client new];
	client->connection = c;
	c.exportedInterface = SFLServiceInterface();
	c.exportedObject = client;
	[c resume];
	return YES;
}
@end

static void Flush(void)
{
	dispatch_sync(Queue, ^{ for (List *l in Lists.allValues) Save(l); });
}

int main(int argc, char **argv)
{
	@autoreleasepool {
		/* SFL_TEST_SERVICE and SFL_TEST_STORE: the tests run it beside Apple's daemon */
		const char *service = getenv("SFL_TEST_SERVICE"), *store = getenv("SFL_TEST_STORE");
		StoreDir = store ? @(store) : [NSHomeDirectory() stringByAppendingPathComponent:@"Library/Application Support/com.apple.sharedfilelist"];
		Queue = dispatch_queue_create("com.apple.sharedfilelist", DISPATCH_QUEUE_SERIAL);
		Lists = [NSMutableDictionary dictionary];
		signal(SIGTERM, SIG_IGN);
		dispatch_source_t term = dispatch_source_create(DISPATCH_SOURCE_TYPE_SIGNAL, SIGTERM, 0, dispatch_get_main_queue());
		dispatch_source_set_event_handler(term, ^{ Flush(); exit(0); });
		dispatch_resume(term);
		NSXPCListener *l = [[NSXPCListener alloc] initWithMachServiceName:service ? @(service) : SFL_SERVICE];
		static Listener *delegate;
		delegate = [Listener new];
		l.delegate = delegate;
		[l resume];
		[[NSDistributedNotificationCenter defaultCenter] postNotificationName:SFL_LAUNCH object:nil userInfo:@{} deliverImmediately:YES];
		dispatch_main();
	}
}
