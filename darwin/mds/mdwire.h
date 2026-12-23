/* The wire between Spotlight's server and its importer worker (mdworker_shared), as Apple's: found by decompiling mdworker_shared (macOS 26.7.2, build 25G332) and by capturing
 * Apple's mds talking to it under lldb (docs/development/MDS.md 3.7).  Included by mds.c (the server side) and mdworker.c (the worker side).
 *   worker, at start:  bootstrap_look_up(com.apple.metadata.mds.legacy), mdsClientCheckin(port, 0, 9, ...), then bootstrap_check_in(com.apple.mdworker.shared)
 *   46000  mds -> worker, one way   start the importer thread: a send right of the server's session port, the settings plist, three names
 *   44000  worker -> mds, a call    the next file: the worker's temporary and cache directories; the reply carries the item plist (none: the worker exits)
 *   44001  worker -> mds, one way   what was imported: the attributes (md03 [null, {attributes}]) and the report plist
 * The plists of 46000, 44100 and the report of 44001 are MDPlistContainer bytes, made and read with MetadataUtilities' own functions. */
#define MDW_SERVICE "com.apple.mdworker.shared"
#define MDW_START 46000
#define MDW_NEXT 44000
#define MDW_RESULT 44001
extern void *dlopen(const char *, int); extern void *dlsym(void *, const char *);

typedef struct { u32 bits, size, remote, local, voucher; i32 id; } mdw_head;
typedef struct __attribute__((packed, aligned(4))) { u64 address; u8 deallocate, copy, pad, type; u32 size; } mdw_ool;	/* mach_msg_ool_descriptor_t */

/* 44100: the reply to "next file" (0x68 bytes) */
typedef struct __attribute__((packed, aligned(4))) { mdw_head h; u32 ndesc; mdw_ool plist; u8 ndr[8]; u32 a, b, c; u64 d; u32 count; u32 flags[7]; } mdw_next_reply;
/* 44001: the results (0x4c bytes) */
typedef struct __attribute__((packed, aligned(4))) { mdw_head h; u32 ndesc; mdw_ool attrs, report; u8 ndr[8]; u32 nattrs, nreport; } mdw_result;

/* MDPlistContainer (MetadataUtilities, a private framework of the Mac: in the shared cache) */
static struct {
	void *(*create)(const void *, u32); void (*begin)(void *, u32); void (*beginDict)(void *); void (*endDict)(void *, u32); void (*end)(void *);
	void (*addString)(void *, const char *, u64, u32); void (*addInt32)(void *, i32, u32); void (*addBool)(void *, int, u32); void (*addObject)(void *, const void *, u32);
	const void *(*bytes)(void *); u64 (*length)(void *); void *(*read)(const void *, const void *, u64, int, int); const void *(*copy)(const void *, void *, const char *);
} mp;
static int mp_load(void) {
	void *h; if (mp.copy) return 0; h = dlopen("/System/Library/PrivateFrameworks/MetadataUtilities.framework/Versions/A/MetadataUtilities", 2); if (!h) return -1;
	mp.create = dlsym(h, "_MDPlistContainerCreateMutable"); mp.begin = dlsym(h, "_MDPlistContainerBeginContainer"); mp.beginDict = dlsym(h, "_MDPlistContainerBeginDictionary");
	mp.endDict = dlsym(h, "_MDPlistContainerEndDictionary"); mp.end = dlsym(h, "_MDPlistContainerEndContainer"); mp.addString = dlsym(h, "_MDPlistContainerAddCString");
	mp.addInt32 = dlsym(h, "_MDPlistContainerAddInt32Value"); mp.addBool = dlsym(h, "_MDPlistContainerAddBooleanValue"); mp.addObject = dlsym(h, "_MDPlistContainerAddObject");
	mp.bytes = dlsym(h, "_MDPlistContainerGetBytes"); mp.length = dlsym(h, "_MDPlistContainerGetLength"); mp.read = dlsym(h, "_MDPlistContainerCreateWithBytes");
	mp.copy = dlsym(h, "_MDPlistContainerCopyObjectAtKeyPath");
	return mp.create && mp.begin && mp.beginDict && mp.endDict && mp.end && mp.addString && mp.addInt32 && mp.addBool && mp.addObject && mp.bytes && mp.length && mp.read && mp.copy ? 0 : -1;
}
static void mp_key(void *c, const char *k) { mp.addString(c, k, strlen(k), 0); }
static void *mp_dict(void) { void *c = mp.create(NULL, 0); if (c) { mp.begin(c, 0); mp.beginDict(c); } return c; }
static void mp_finish(void *c) { mp.endDict(c, 0); mp.end(c); }
