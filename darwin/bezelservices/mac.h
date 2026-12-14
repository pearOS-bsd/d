/* the parts of the Mac's frameworks this program uses (built without an SDK) */
typedef unsigned int u32;
typedef unsigned long long u64;
typedef int OSStatus;
typedef const void *CFTypeRef;
typedef struct { u32 selector, scope, element; } AudioObjectPropertyAddress;
typedef void *CGEventRef;
typedef void *CFMachPortRef;
#define	FOURCC(a, b, c, d)	((u32)(a) << 24 | (u32)(b) << 16 | (u32)(c) << 8 | (u32)(d))

extern OSStatus AudioObjectGetPropertyData(u32, const AudioObjectPropertyAddress *, u32, const void *, u32 *, void *);
extern OSStatus AudioObjectSetPropertyData(u32, const AudioObjectPropertyAddress *, u32, const void *, u32, const void *);
extern OSStatus AudioServicesCreateSystemSoundID(CFTypeRef, u32 *);
extern void AudioServicesPlaySystemSound(u32);

extern CFTypeRef CFURLCreateFromFileSystemRepresentation(CFTypeRef, const unsigned char *, long, unsigned char);
extern CFTypeRef CFStringCreateWithCString(CFTypeRef, const char *, u32);
extern CFTypeRef CFPreferencesCopyAppValue(CFTypeRef, CFTypeRef);
extern unsigned char CFPreferencesAppSynchronize(CFTypeRef);
extern CFTypeRef kCFPreferencesAnyApplication;
extern unsigned long CFGetTypeID(CFTypeRef);
extern unsigned long CFBooleanGetTypeID(void), CFNumberGetTypeID(void);
extern unsigned char CFBooleanGetValue(CFTypeRef), CFNumberGetValue(CFTypeRef, long, void *);
extern void CFRelease(CFTypeRef);

extern long long CGEventGetIntegerValueField(CGEventRef, u32);
extern u64 CGEventGetFlags(CGEventRef);
extern u32 CGEventGetType(CGEventRef);

extern u32 CGMainDisplayID(void);
extern void *dlopen(const char *, int);
extern void *dlsym(void *, const char *);
#define	RTLD_DEFAULT	((void *)-2)

void bs_handle_event(CGEventRef);
