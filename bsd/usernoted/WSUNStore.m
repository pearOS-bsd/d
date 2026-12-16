#import "WSUNStore.h"
#import <sqlite3.h>

@implementation WSUNStore { sqlite3 *_db; NSString *_path; NSLock *_lock; }
- (instancetype)initWithDirectory:(NSString *)dir
{
	if (!(self = [super init])) return nil; _lock = [NSLock new];
	NSString *d2 = [dir stringByAppendingPathComponent: @"db2"]; [[NSFileManager defaultManager] createDirectoryAtPath: d2 withIntermediateDirectories: YES attributes: nil error: NULL];
	_path = [d2 stringByAppendingPathComponent: @"db"];
	if (sqlite3_open([_path fileSystemRepresentation], &_db) != SQLITE_OK) return nil;
	sqlite3_busy_timeout(_db, 3000); [self _exec: @"PRAGMA journal_mode=WAL"];
	[self _exec: @"CREATE TABLE IF NOT EXISTS dbinfo (key TEXT, value TEXT)"
	  "; CREATE TABLE IF NOT EXISTS app (app_id INTEGER PRIMARY KEY, identifier TEXT, badge INTEGER)"
	  "; CREATE TABLE IF NOT EXISTS record (rec_id INTEGER PRIMARY KEY, app_id INTEGER, uuid BLOB, data BLOB, request_date REAL, request_last_date REAL, delivered_date REAL, presented BOOL, style INTEGER, snooze_fire_date REAL)"
	  "; CREATE TABLE IF NOT EXISTS requests (app_id INTEGER PRIMARY KEY, list BLOB)"
	  "; CREATE TABLE IF NOT EXISTS delivered (app_id INTEGER PRIMARY KEY, list BLOB)"
	  "; CREATE TABLE IF NOT EXISTS displayed (app_id INTEGER PRIMARY KEY, list BLOB)"
	  "; CREATE TABLE IF NOT EXISTS categories (app_id INTEGER PRIMARY KEY, categories BLOB)"
	  "; CREATE TRIGGER IF NOT EXISTS app_deleted AFTER DELETE ON app BEGIN DELETE FROM record WHERE app_id=OLD.app_id; DELETE FROM requests WHERE app_id=OLD.app_id; DELETE FROM delivered WHERE app_id=OLD.app_id; DELETE FROM displayed WHERE app_id=OLD.app_id; DELETE FROM categories WHERE app_id=OLD.app_id; END"];
	if (![[self _text: @"SELECT value FROM dbinfo WHERE key='version'"] length]) [self _exec: @"INSERT INTO dbinfo VALUES ('compatibleVersion','17'),('version','19')"];
	return self;
}
- (void)dealloc { if (_db) sqlite3_close(_db); }
- (NSString *)path { return _path; }
- (void)_exec:(NSString *)sql { sqlite3_exec(_db, [sql UTF8String], NULL, NULL, NULL); }
- (NSString *)_text:(NSString *)sql { sqlite3_stmt *s = NULL; NSString *r = nil; if (sqlite3_prepare_v2(_db, [sql UTF8String], -1, &s, NULL) == SQLITE_OK && sqlite3_step(s) == SQLITE_ROW && sqlite3_column_text(s, 0)) r = @((const char *)sqlite3_column_text(s, 0)); sqlite3_finalize(s); return r; }
- (sqlite3_int64)_appID:(NSString *)bundle create:(BOOL)create
{
	sqlite3_stmt *s = NULL; sqlite3_int64 r = 0;
	sqlite3_prepare_v2(_db, "SELECT app_id FROM app WHERE identifier=?", -1, &s, NULL); sqlite3_bind_text(s, 1, [bundle UTF8String], -1, SQLITE_TRANSIENT); if (sqlite3_step(s) == SQLITE_ROW) r = sqlite3_column_int64(s, 0); sqlite3_finalize(s);
	if (!r && create) {
		sqlite3_prepare_v2(_db, "INSERT INTO app (identifier, badge) VALUES (?, 0)", -1, &s, NULL); sqlite3_bind_text(s, 1, [bundle UTF8String], -1, SQLITE_TRANSIENT); sqlite3_step(s); sqlite3_finalize(s); r = sqlite3_last_insert_rowid(_db);
		sqlite3_prepare_v2(_db, "INSERT INTO delivered (app_id, list) VALUES (?, ?)", -1, &s, NULL); sqlite3_bind_int64(s, 1, r); sqlite3_bind_zeroblob(s, 2, 0); sqlite3_step(s); sqlite3_finalize(s);
	}
	return r;
}
/* delivered.list = the 16-byte uuids of the delivered records of the application, in the order they were delivered */
- (void)_syncList:(sqlite3_int64)app
{
	NSMutableData *l = [NSMutableData data]; sqlite3_stmt *s = NULL;
	sqlite3_prepare_v2(_db, "SELECT uuid FROM record WHERE app_id=? ORDER BY delivered_date, rec_id", -1, &s, NULL); sqlite3_bind_int64(s, 1, app);
	while (sqlite3_step(s) == SQLITE_ROW) [l appendBytes: sqlite3_column_blob(s, 0) length: sqlite3_column_bytes(s, 0)]; sqlite3_finalize(s);
	sqlite3_prepare_v2(_db, "UPDATE delivered SET list=? WHERE app_id=?", -1, &s, NULL); sqlite3_bind_blob(s, 1, [l bytes], (int)[l length], SQLITE_TRANSIENT); sqlite3_bind_int64(s, 2, app); sqlite3_step(s); sqlite3_finalize(s);
}
- (void)add:(NSDictionary *)n
{
	NSString *b = n[@"bundle"] ?: @"", *iden = n[@"id"] ?: @""; NSDate *date = n[@"date"] ?: [NSDate date]; double t = [date timeIntervalSinceReferenceDate];
	unsigned char u[16]; NSUUID *nu = [NSUUID UUID]; [nu getUUIDBytes: u]; NSData *ud = [NSData dataWithBytes: u length: 16];
	NSMutableDictionary *req = [NSMutableDictionary dictionaryWithObject: iden forKey: @"iden"];
	if ([n[@"title"] length]) req[@"titl"] = n[@"title"]; if ([n[@"subtitle"] length]) req[@"subt"] = n[@"subtitle"]; if ([n[@"body"] length]) req[@"body"] = n[@"body"]; req[@"dest"] = @15;
	NSDictionary *rec = @{ @"styl": @1, @"app": b, @"uuid": ud, @"date": @(t), @"srce": ud, @"orig": @2, @"req": req };
	NSData *blob = [NSPropertyListSerialization dataWithPropertyList: rec format: NSPropertyListBinaryFormat_v1_0 options: 0 error: NULL]; if (!blob) return;
	[_lock lock];
	[self _exec: @"BEGIN"]; sqlite3_int64 app = [self _appID: b create: YES]; [self _removeIDs: @[ iden ] app: app];
	sqlite3_stmt *s = NULL; sqlite3_prepare_v2(_db, "INSERT INTO record (app_id, uuid, data, request_date, request_last_date, delivered_date, presented, style, snooze_fire_date) VALUES (?,?,?,?,?,?,0,1,NULL)", -1, &s, NULL);
	sqlite3_bind_int64(s, 1, app); sqlite3_bind_blob(s, 2, u, 16, SQLITE_TRANSIENT); sqlite3_bind_blob(s, 3, [blob bytes], (int)[blob length], SQLITE_TRANSIENT); sqlite3_bind_double(s, 4, t); sqlite3_bind_double(s, 5, t); sqlite3_bind_double(s, 6, t); sqlite3_step(s); sqlite3_finalize(s);
	[self _syncList: app]; [self _exec: @"COMMIT"]; [_lock unlock];
}
- (NSArray *)delivered
{
	NSMutableArray *out = [NSMutableArray array]; [_lock lock]; sqlite3_stmt *s = NULL;
	sqlite3_prepare_v2(_db, "SELECT a.identifier, r.data, r.delivered_date FROM record r JOIN app a ON a.app_id=r.app_id ORDER BY r.delivered_date DESC, r.rec_id DESC", -1, &s, NULL);
	while (sqlite3_step(s) == SQLITE_ROW) {
		NSString *b = @((const char *)sqlite3_column_text(s, 0)); NSData *d = [NSData dataWithBytes: sqlite3_column_blob(s, 1) length: sqlite3_column_bytes(s, 1)];
		NSDictionary *rec = [NSPropertyListSerialization propertyListWithData: d options: 0 format: NULL error: NULL]; NSDictionary *req = [rec isKindOfClass: [NSDictionary class]] ? rec[@"req"] : nil; if (![req isKindOfClass: [NSDictionary class]]) continue;
		NSString *iden = req[@"iden"] ?: @""; NSMutableDictionary *n = [NSMutableDictionary dictionaryWithObjectsAndKeys: b, @"bundle", iden, @"id", [NSString stringWithFormat: @"%@|%@", b, iden], @"uid", [NSDate dateWithTimeIntervalSinceReferenceDate: sqlite3_column_double(s, 2)], @"date", nil];
		if (req[@"titl"]) n[@"title"] = req[@"titl"]; if (req[@"subt"]) n[@"subtitle"] = req[@"subt"]; if (req[@"body"]) n[@"body"] = req[@"body"]; [out addObject: n];
	}
	sqlite3_finalize(s); [_lock unlock]; return out;
}
/* inside a transaction */
- (void)_removeIDs:(NSArray *)ids app:(sqlite3_int64)app
{
	if (!app) return; sqlite3_stmt *s = NULL; sqlite3_prepare_v2(_db, "SELECT rec_id, data FROM record WHERE app_id=?", -1, &s, NULL); sqlite3_bind_int64(s, 1, app); NSMutableArray *kill = [NSMutableArray array];
	while (sqlite3_step(s) == SQLITE_ROW) { NSData *d = [NSData dataWithBytes: sqlite3_column_blob(s, 1) length: sqlite3_column_bytes(s, 1)]; NSDictionary *rec = [NSPropertyListSerialization propertyListWithData: d options: 0 format: NULL error: NULL]; if (!ids || [ids containsObject: [rec isKindOfClass: [NSDictionary class]] ? rec[@"req"][@"iden"] ?: @"" : @""]) [kill addObject: @(sqlite3_column_int64(s, 0))]; }
	sqlite3_finalize(s);
	for (NSNumber *k in kill) { sqlite3_prepare_v2(_db, "DELETE FROM record WHERE rec_id=?", -1, &s, NULL); sqlite3_bind_int64(s, 1, [k longLongValue]); sqlite3_step(s); sqlite3_finalize(s); }
	[self _syncList: app];
}
- (void)removeIDs:(NSArray *)ids bundle:(NSString *)bundle { [_lock lock]; [self _exec: @"BEGIN"]; [self _removeIDs: ids app: [self _appID: bundle create: NO]]; [self _exec: @"COMMIT"]; [_lock unlock]; }
- (void)removeUID:(NSString *)uid { NSRange r = [uid rangeOfString: @"|"]; if (r.location == NSNotFound) return; [self removeIDs: @[ [uid substringFromIndex: NSMaxRange(r)] ] bundle: [uid substringToIndex: r.location]]; }
- (void)removeAllOfBundle:(NSString *)bundle
{
	if (bundle) { [self removeIDs: nil bundle: bundle]; return; }
	[_lock lock]; [self _exec: @"BEGIN; DELETE FROM record; UPDATE delivered SET list=zeroblob(0); COMMIT"]; [_lock unlock];
}
@end
