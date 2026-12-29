/* csd-comp: Apple's own CarbonCore (Component Manager) against the coreservicesd of CORESERVICESD_SERVICE_NAME: every component FindNextComponent gives, and
 * whether the AppleScript and JavaScript components open (the client then asks for the file references).  test/comp-mac.sh runs it against Apple's and ours. */
/* no headers: build.sh cross-builds it for the VM against the text stubs */
typedef unsigned int u32;
typedef void *Component;
typedef struct { u32 componentType, componentSubType, componentManufacturer, componentFlags, componentFlagsMask; } ComponentDescription;
extern Component FindNextComponent(Component previous, ComponentDescription *looking);
extern short GetComponentInfo(Component c, ComponentDescription *d, void *name, void *info, void *icon);
extern void *OpenDefaultComponent(u32 type, u32 subtype);
extern int printf(const char *format, ...);
static void fc(unsigned v) { printf("'%c%c%c%c'", v >> 24, v >> 16, v >> 8, v); }
int main(void)
{
	ComponentDescription any = { 0, 0, 0, 0, 0 };
	Component c = 0;
	int n = 0;
	while ((c = FindNextComponent(c, &any)) != 0) {
		ComponentDescription d;
		if (GetComponentInfo(c, &d, 0, 0, 0)) continue;
		fc(d.componentType); fc(d.componentSubType); fc(d.componentManufacturer);
		printf(" flags %08x\n", (unsigned)d.componentFlags);
		n++;
	}
	printf("count %d\n", n);
	printf("open ascr %s\n", OpenDefaultComponent(0x6f736120 /* 'osa ' */, 0x61736372 /* 'ascr' */) ? "yes" : "no");
	printf("open jscr %s\n", OpenDefaultComponent(0x6f736120, 0x6a736372 /* 'jscr' */) ? "yes" : "no");
	return 0;
}
