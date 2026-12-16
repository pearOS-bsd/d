/* WSUNStore against the format read from macOS 26: schema, record.data keys, delivered.list as 16-byte uuids */
#import "../WSUNStore.h"
#import <sqlite3.h>
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
static NSString *q(NSString *p, const char *sql, NSData **blob) { sqlite3 *d; sqlite3_open([p UTF8String], &d); sqlite3_stmt *s; NSString *r = nil; sqlite3_prepare_v2(d, sql, -1, &s, NULL); if (sqlite3_step(s) == SQLITE_ROW) { if (blob) *blob = [NSData dataWithBytes: sqlite3_column_blob(s, 0) length: sqlite3_column_bytes(s, 0)]; else r = @((const char *)sqlite3_column_text(s, 0)); } sqlite3_finalize(s); sqlite3_close(d); return r; }
int main(void)
{
	@autoreleasepool {
		NSString *dir = [NSTemporaryDirectory() stringByAppendingPathComponent: [NSString stringWithFormat: @"unstore%d", getpid()]];
		WSUNStore *st = [[WSUNStore alloc] initWithDirectory: dir]; CHECK(st);
		CHECK([[st path] hasSuffix: @"db2/db"]);
		CHECK([[q([st path], "SELECT value FROM dbinfo WHERE key='version'", NULL) description] isEqual: @"19"]);
		NSDate *d1 = [NSDate dateWithTimeIntervalSinceReferenceDate: 1000];
		[st add: @{ @"bundle": @"com.apple.finder", @"id": @"id-1", @"title": @"Hello title", @"subtitle": @"sub", @"body": @"Hello body", @"date": d1 }];
		[st add: @{ @"bundle": @"org.x.app", @"id": @"a", @"title": @"T2", @"date": [NSDate dateWithTimeIntervalSinceReferenceDate: 2000] }];
		NSArray *a = [st delivered]; CHECK(a.count == 2); CHECK([a[0][@"uid"] isEqual: @"org.x.app|a"]); CHECK([a[1][@"title"] isEqual: @"Hello title"]); CHECK([a[1][@"subtitle"] isEqual: @"sub"]); CHECK(fabs([a[1][@"date"] timeIntervalSinceReferenceDate] - 1000) < 1e-6);
		NSData *blob = nil; q([st path], "SELECT data FROM record WHERE rec_id=1", &blob); NSDictionary *rec = [NSPropertyListSerialization propertyListWithData: blob options: 0 format: NULL error: NULL];
		CHECK([rec[@"app"] isEqual: @"com.apple.finder"]); CHECK([rec[@"uuid"] length] == 16); CHECK([rec[@"req"][@"iden"] isEqual: @"id-1"]); CHECK([rec[@"req"][@"titl"] isEqual: @"Hello title"]); CHECK([rec[@"req"][@"body"] isEqual: @"Hello body"]);
		NSData *l = nil; q([st path], "SELECT list FROM delivered WHERE app_id=1", &l); CHECK([l length] == 16); CHECK([l isEqual: rec[@"uuid"]]);
		[st add: @{ @"bundle": @"com.apple.finder", @"id": @"id-1", @"title": @"again", @"date": [NSDate dateWithTimeIntervalSinceReferenceDate: 3000] }];   /* same id: replaced */
		a = [st delivered]; CHECK(a.count == 2); CHECK([a[0][@"title"] isEqual: @"again"]);
		WSUNStore *st2 = [[WSUNStore alloc] initWithDirectory: dir]; CHECK([[st2 delivered] count] == 2);                      /* persisted */
		[st removeUID: @"org.x.app|a"]; CHECK([[st delivered] count] == 1);
		[st removeAllOfBundle: @"com.apple.finder"]; CHECK([[st delivered] count] == 0); q([st path], "SELECT list FROM delivered WHERE app_id=1", &l); CHECK([l length] == 0);
		[st add: @{ @"bundle": @"b", @"id": @"1" }]; [st removeAllOfBundle: nil]; CHECK([[st delivered] count] == 0);
		[[NSFileManager defaultManager] removeItemAtPath: dir error: NULL];
	}
	printf(fails ? "%d FAILED\n" : "usernoted store: ok\n", fails); return fails != 0;
}
