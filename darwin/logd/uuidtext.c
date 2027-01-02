// SPDX-License-Identifier: BSD-2-Clause
// /var/db/uuidtext: the format strings of the programs, which tracepoints name by offset.
//   XX/YYY...  one per image: 0x66778899, 2, 1, count, {offset from the image base, size}, the bytes of __cstring and __oslogstring, path
//   dsc/UUID   the shared cache: "hcsd", 2.0, ranges {offset from the cache base u64, file offset u32, size u32, image u64},
//              images {offset u64, __TEXT size u32, uuid, path offset u32}, then the bytes and the paths
#include "logd.h"
#include <mach-o/loader.h>
#include <mach-o/fat.h>
#include <mach-o/dyld_priv.h>
#include <sys/mman.h>

struct range { uint64_t offset; const uint8_t *data; uint32_t size; };

static int write_file(const char *path, const struct buf *b)
{
	char tmp[1100];
	snprintf(tmp, sizeof tmp, "%s.%d", path, getpid());
	int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0) return -1;
	ssize_t n = write(fd, b->p, b->len);
	close(fd);
	if (n != (ssize_t)b->len || rename(tmp, path)) { unlink(tmp); return -1; }
	return 0;
}

// the x86_64 (or arm64) Mach-O of a mapped file; 0 when there is none
static const struct mach_header_64 *slice(const uint8_t *f, size_t size, size_t *len)
{
#ifdef __arm64__
	const uint32_t want = 0x0100000c;
#else
	const uint32_t want = 0x01000007;
#endif
	const uint8_t *p = f;
	size_t n = size;
	if (size > sizeof(struct fat_header) && __builtin_bswap32(*(const uint32_t *)f) == FAT_MAGIC) {
		uint32_t na = __builtin_bswap32(((const struct fat_header *)f)->nfat_arch);
		const struct fat_arch *a = (const void *)(f + sizeof(struct fat_header));
		p = NULL;
		for (uint32_t i = 0; i < na && i < 16; i++) {
			if (__builtin_bswap32(a[i].cputype) != want) continue;
			uint64_t off = __builtin_bswap32(a[i].offset), s = __builtin_bswap32(a[i].size);
			if (off + s <= size) { p = f + off; n = s; }
		}
	}
	if (!p || n < sizeof(struct mach_header_64)) return NULL;
	const struct mach_header_64 *mh = (const void *)p;
	if (mh->magic != MH_MAGIC_64 || sizeof *mh + mh->sizeofcmds > n) return NULL;
	*len = n;
	return mh;
}

// calls back for every load command
static void commands(const struct mach_header_64 *mh, void (^cb)(const struct load_command *lc))
{
	const uint8_t *p = (const void *)(mh + 1), *end = p + mh->sizeofcmds;
	for (uint32_t i = 0; i < mh->ncmds && p + sizeof(struct load_command) <= end; i++) {
		const struct load_command *lc = (const void *)p;
		if (lc->cmdsize < sizeof *lc || p + lc->cmdsize > end) break;
		cb(lc);
		p += lc->cmdsize;
	}
}

static int map_file(const char *path, const uint8_t **p, size_t *n)
{
	int fd = open(path, O_RDONLY);
	struct stat st;
	if (fd < 0) return -1;
	if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_size < 32) { close(fd); return -1; }
	void *m = mmap(NULL, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
	close(fd);
	if (m == MAP_FAILED) return -1;
	*p = m; *n = st.st_size;
	return 0;
}

int macho_uuid(const char *path, uint8_t uuid[16])
{
	const uint8_t *f; size_t size, len;
	if (map_file(path, &f, &size)) return -1;
	__block int r = -1;
	const struct mach_header_64 *mh = slice(f, size, &len);
	if (mh) commands(mh, ^(const struct load_command *lc) {
		if (lc->cmd == LC_UUID) { memcpy(uuid, ((const struct uuid_command *)lc)->uuid, 16); r = 0; }
	});
	munmap((void *)f, size);
	return r;
}

// the string sections of __TEXT of an image: at most two; data is found through `at` (the file, or the mapped cache)
static int string_sections(const struct mach_header_64 *mh, struct range out[2], const uint8_t *(^at)(uint64_t addr, uint64_t fileoff, uint64_t size))
{
	__block int n = 0;
	commands(mh, ^(const struct load_command *lc) {
		const struct segment_command_64 *seg = (const void *)lc;
		if (lc->cmd != LC_SEGMENT_64 || strncmp(seg->segname, "__TEXT", 16) || lc->cmdsize < sizeof *seg + seg->nsects * sizeof(struct section_64)) return;
		const struct section_64 *s = (const void *)(seg + 1);
		for (uint32_t i = 0; i < seg->nsects && n < 2; i++) {
			if (strncmp(s[i].sectname, "__cstring", 16) && strncmp(s[i].sectname, "__oslogstring", 16)) continue;
			const uint8_t *d = s[i].size && s[i].size < 0x10000000 ? at(s[i].addr, s[i].offset, s[i].size) : NULL;
			if (d) out[n++] = (struct range){ s[i].addr - seg->vmaddr, d, (uint32_t)s[i].size };
		}
	});
	return n;
}

static void uuid_path(const uint8_t u[16], char *out, size_t n, const char *fmt)
{
	char h[33];
	for (int i = 0; i < 16; i++) snprintf(h + 2 * i, 3, "%02X", u[i]);
	snprintf(out, n, fmt, h, h + 2);
}

void uuidtext_write(const char *path, const uint8_t uuid[16])
{
	char dir[256], file[256];
	char h[33];
	for (int i = 0; i < 16; i++) snprintf(h + 2 * i, 3, "%02X", uuid[i]);
	snprintf(dir, sizeof dir, UUIDTEXT_ROOT "/%.2s", h);
	snprintf(file, sizeof file, "%s/%s", dir, h + 2);
	if (!access(file, F_OK)) return;
	const uint8_t *f; size_t size, len;
	if (map_file(path, &f, &size)) return;
	const struct mach_header_64 *mh = slice(f, size, &len);
	if (mh) {
		struct range r[2];
		const uint8_t *base = (const void *)mh;
		int n = string_sections(mh, r, ^const uint8_t *(uint64_t addr, uint64_t off, uint64_t sz) { (void)addr; return off + sz <= len ? base + off : NULL; });
		struct buf b = { 0 };
		buf_u32(&b, 0x66778899); buf_u32(&b, 2); buf_u32(&b, 1); buf_u32(&b, n);
		for (int i = 0; i < n; i++) { buf_u32(&b, (uint32_t)r[i].offset); buf_u32(&b, r[i].size); }
		for (int i = 0; i < n; i++) buf_add(&b, r[i].data, r[i].size);
		buf_add(&b, path, strlen(path) + 1);
		mkdir(dir, 0755);
		if (write_file(file, &b)) fprintf(stderr, "logd: cannot write %s\n", file);
		free(b.p);
	}
	munmap((void *)f, size);
}


static void dsc_write(const uint8_t uuid[16])
{
	uuid_t mine;
	size_t cache_size = 0;
	const uint8_t *base = _dyld_get_shared_cache_range(&cache_size);
	// logd reads the strings from its own mapping: only the cache it runs with
	if (!base || !_dyld_get_shared_cache_uuid(mine) || memcmp(mine, uuid, 16)) return;
	char file[256], h[33];
	for (int i = 0; i < 16; i++) snprintf(h + 2 * i, 3, "%02X", uuid[i]);
	snprintf(file, sizeof file, UUIDTEXT_ROOT "/dsc/%s", h);
	if (!access(file, F_OK)) return;
	__block struct buf ranges = { 0 }, images = { 0 }, data = { 0 }, paths = { 0 };
	__block uint64_t unslid = 0, nimages = 0, nranges = 0;
	// the cache header: offset of the mappings at 0x10, the first mapping's address is the unslid base
	uint32_t mapping_off; memcpy(&mapping_off, base + 0x10, 4);
	memcpy(&unslid, base + mapping_off, 8);
	int64_t slide = (int64_t)((uintptr_t)base - unslid);
	dyld_shared_cache_iterate_text(mine, ^(const dyld_shared_cache_dylib_text_info *ti) {
		const struct mach_header_64 *mh = (const void *)(uintptr_t)(ti->loadAddressUnslid + slide);
		if (mh->magic != MH_MAGIC_64) return;
		struct range r[2];
		int n = string_sections(mh, r, ^const uint8_t *(uint64_t addr, uint64_t off, uint64_t sz) {
			(void)off;
			uint64_t o = addr - unslid;
			return o + sz <= cache_size ? base + o : NULL;
		});
		for (int i = 0; i < n; i++) {
			// offsets relative to the cache: the section's address inside the image plus the image's
			uint64_t off = (uint64_t)(r[i].data - base);
			buf_u64(&ranges, off);
			buf_u32(&ranges, (uint32_t)data.len);		// fixed up below
			buf_u32(&ranges, r[i].size);
			buf_u64(&ranges, nimages);
			buf_add(&data, r[i].data, r[i].size);
			nranges++;
		}
		buf_u64(&images, ti->loadAddressUnslid - unslid);
		buf_u32(&images, (uint32_t)ti->textSegmentSize);
		buf_add(&images, ti->dylibUuid, 16);
		buf_u32(&images, (uint32_t)paths.len);			// fixed up below
		buf_add(&paths, ti->path, strlen(ti->path) + 1);
		nimages++;
	});
	struct buf b = { 0 };
	buf_u32(&b, 0x64736368); buf_u16(&b, 2); buf_u16(&b, 0); buf_u32(&b, (uint32_t)nranges); buf_u32(&b, (uint32_t)nimages);
	uint32_t data_at = (uint32_t)(16 + ranges.len + images.len), paths_at = data_at + (uint32_t)data.len;
	for (size_t i = 0; i < nranges; i++) { uint32_t v; memcpy(&v, ranges.p + i * 24 + 8, 4); v += data_at; memcpy(ranges.p + i * 24 + 8, &v, 4); }
	for (size_t i = 0; i < nimages; i++) { uint32_t v; memcpy(&v, images.p + i * 32 + 28, 4); v += paths_at; memcpy(images.p + i * 32 + 28, &v, 4); }
	buf_add(&b, ranges.p, ranges.len);
	buf_add(&b, images.p, images.len);
	buf_add(&b, data.p, data.len);
	buf_add(&b, paths.p, paths.len);
	mkdir(UUIDTEXT_ROOT "/dsc", 0755);
	if (nimages && write_file(file, &b)) fprintf(stderr, "logd: cannot write %s\n", file);
	free(ranges.p); free(images.p); free(data.p); free(paths.p); free(b.p);
}

void dsc_write_later(const uint8_t uuid[16])
{
	static dispatch_queue_t q;
	static dispatch_once_t once;
	dispatch_once(&once, ^{ q = dispatch_queue_create("com.apple.logd.uuidtext", NULL); });
	uint8_t *u = malloc(16);
	if (!u) return;
	memcpy(u, uuid, 16);
	dispatch_async(q, ^{ dsc_write(u); free(u); });
}
