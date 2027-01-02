// SPDX-License-Identifier: BSD-2-Clause
// logemit TAG [N [S]]: writes N rounds of os_log messages that `log show` must print (default, error, fault, info, debug, with and without a
// subsystem), then stays alive S seconds: its chunk is not pushed yet, only a snapshot shows it.
// Builds without Apple's headers: the calls are what <os/log.h> expands to.
typedef struct os_log_s *os_log_t;
typedef unsigned char u8;
extern struct os_log_s _os_log_default;
extern os_log_t os_log_create(const char *subsystem, const char *category);
extern void _os_log_impl(void *dso, os_log_t log, u8 type, const char *fmt, u8 *buf, unsigned size);
extern void _os_log_debug_impl(void *dso, os_log_t log, u8 type, const char *fmt, u8 *buf, unsigned size);
extern void _os_log_error_impl(void *dso, os_log_t log, u8 type, const char *fmt, u8 *buf, unsigned size);
extern void _os_log_fault_impl(void *dso, os_log_t log, u8 type, const char *fmt, u8 *buf, unsigned size);
extern char __dso_handle;
extern int atoi(const char *);
extern unsigned sleep(unsigned);
#define FMT __attribute__((section("__TEXT,__oslogstring,cstring_literals")))
#define LOG(fn, log, type, f, ...) do { static const char s[] FMT = f; u8 b[256]; \
	unsigned n = (unsigned)__builtin_os_log_format_buffer_size(f, ##__VA_ARGS__); __builtin_os_log_format(b, f, ##__VA_ARGS__); \
	fn(&__dso_handle, log, type, s, b, n); } while (0)

int main(int argc, char **argv)
{
	const char *tag = argc > 1 ? argv[1] : "tag";
	int rounds = argc > 2 ? atoi(argv[2]) : 1;
	os_log_t l = os_log_create("org.pearos.test", "emit");
	for (int i = 0; i < rounds; i++) {
		LOG(_os_log_impl, &_os_log_default, 0, "default log %{public}s round %d", tag, i);
		LOG(_os_log_impl, l, 0, "subsystem log %{public}s number %d hex %x private %s", tag, i, 0xbeef, "secretword");
		LOG(_os_log_error_impl, l, 16, "error %{public}s errno %{errno}d", tag, 2);
		LOG(_os_log_fault_impl, l, 17, "fault %{public}s", tag);
		LOG(_os_log_impl, l, 1, "info %{public}s", tag);
		LOG(_os_log_debug_impl, l, 2, "debug %{public}s", tag);
	}
	if (argc > 3) sleep((unsigned)atoi(argv[3]));
	return 0;
}
