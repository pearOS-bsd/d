/* Stands in for <Foundation/Foundation.h> so that bsd/usernoted/WSUNStore.m (the store in Apple's db2 format) builds in this SDK-less daemon:
 * only what the store and the service use; prototypes are Apple's, the symbols bind at run time to the Foundation dyld finds.  BSD-2-Clause. */
#ifndef USERNOTIFICATIONSD_FOUNDATION_H
#define USERNOTIFICATIONSD_FOUNDATION_H
#include "../../../common/objc-more.h"
typedef struct _NSRange { NSUInteger location, length; } NSRange;
#define NSNotFound ((NSInteger)0x7fffffffffffffffL)
static inline NSUInteger NSMaxRange(NSRange r) { return r.location + r.length; }
extern NSString *const NSInvalidArgumentException;
extern void NSLog(NSString *format, ...);
typedef unsigned long long dispatch_time_t;
dispatch_time_t dispatch_time(dispatch_time_t when, long long delta);
dispatch_queue_t dispatch_get_global_queue(long identifier, unsigned long flags);
void dispatch_after(dispatch_time_t when, dispatch_queue_t queue, void (^block)(void));
int strcmp(const char *, const char *);
@class NSLock, NSFileManager, NSPropertyListSerialization, NSException;
@interface NSObject (UN)
- (BOOL)isKindOfClass:(Class)c;
- (id)retain;
@end
@interface NSString (UN)
- (NSString *)stringByAppendingPathComponent:(NSString *)s;
- (NSString *)substringFromIndex:(NSUInteger)i;
- (NSString *)substringToIndex:(NSUInteger)i;
- (NSRange)rangeOfString:(NSString *)s;
- (const char *)fileSystemRepresentation;
- (NSString *)stringByAppendingString:(NSString *)s;
@end
@interface NSNumber (UN)
+ (NSNumber *)numberWithInt:(int)v;
+ (NSNumber *)numberWithDouble:(double)v;
+ (NSNumber *)numberWithUnsignedInteger:(NSUInteger)v;
@property (readonly) NSInteger integerValue;
@property (readonly) NSUInteger unsignedIntegerValue;
@property (readonly) double doubleValue;
@end
@interface NSArray (UN)
+ (instancetype)arrayWithObjects:(const id *)objects count:(NSUInteger)cnt;
@end
@interface NSMutableArray (UN)
- (void)addObjectsFromArray:(NSArray *)a;
@end
@interface NSDictionary (UN)
+ (instancetype)dictionaryWithObjects:(const id *)objects forKeys:(const id *)keys count:(NSUInteger)cnt;
+ (instancetype)dictionaryWithObjectsAndKeys:(id)first, ...;
+ (instancetype)dictionaryWithContentsOfFile:(NSString *)path;
- (BOOL)writeToFile:(NSString *)path atomically:(BOOL)flag;
@end
@interface NSDate (UN)
+ (instancetype)dateWithTimeIntervalSinceReferenceDate:(double)t;
@property (readonly) double timeIntervalSinceReferenceDate;
@end
@interface NSUUID (UN)
- (void)getUUIDBytes:(unsigned char *)bytes;
@end
@interface NSData (UN)
+ (instancetype)data;
@end
@interface NSMutableData : NSData
- (void)appendBytes:(const void *)bytes length:(NSUInteger)length;
@end
@interface NSCoder (UN)
- (id)decodeObjectOfClasses:(NSSet *)classes forKey:(NSString *)k;
- (BOOL)decodeBoolForKey:(NSString *)k;
- (NSInteger)decodeIntegerForKey:(NSString *)k;
- (double)decodeDoubleForKey:(NSString *)k;
- (void)encodeBool:(BOOL)v forKey:(NSString *)k;
- (void)encodeInteger:(NSInteger)v forKey:(NSString *)k;
- (void)encodeDouble:(double)v forKey:(NSString *)k;
@end
@interface NSFileManager : NSObject
+ (NSFileManager *)defaultManager;
- (BOOL)createDirectoryAtPath:(NSString *)path withIntermediateDirectories:(BOOL)c attributes:(NSDictionary *)a error:(NSError **)e;
@end
@interface NSLock : NSObject
- (void)lock;
- (void)unlock;
@end
@interface NSPropertyListSerialization : NSObject
+ (NSData *)dataWithPropertyList:(id)plist format:(NSUInteger)format options:(NSUInteger)opt error:(NSError **)error;
+ (id)propertyListWithData:(NSData *)data options:(NSUInteger)opt format:(NSUInteger *)format error:(NSError **)error;
@end
#define NSPropertyListBinaryFormat_v1_0 200
#endif
