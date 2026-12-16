#import <Foundation/Foundation.h>
/* usernoted's store in Apple's format: <dir>/db2/db, SQLite, the schema and the record.data property list read from macOS 26 (docs/development/USERNOTED-OBSERVED.md).
   A notification is a dictionary: bundle, id, title, subtitle, body, date (NSDate); uid = "bundle|id" is added when read. */
@interface WSUNStore : NSObject
- (instancetype)initWithDirectory:(NSString *)dir;
- (NSString *)path;
- (void)add:(NSDictionary *)n;                       /* replaces the delivered one with the same bundle and id */
- (NSArray *)delivered;                              /* newest first */
- (void)removeUID:(NSString *)uid;
- (void)removeIDs:(NSArray *)ids bundle:(NSString *)bundle;
- (void)removeAllOfBundle:(NSString *)bundle;        /* nil: all */
@end
