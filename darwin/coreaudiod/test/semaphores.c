/* semaphores: with DYLD_INSERT_LIBRARIES, the HAL client takes the feature flag AudioHAL/AMCP_Allow_Client_IO_Timeout_macOS as on (it is on on a Mac: FeatureComplete), so that it starts its IO with
 * semaphores (Start_With_Shmem_SemaphoreTimeout) instead of messages.  For tests on a system where the flag does not read as on.  BSD-2-Clause. */
extern _Bool _os_feature_enabled_simple_impl(const char *domain, const char *feature, _Bool fallback);
extern int strcmp(const char *a, const char *b);

static _Bool
my_enabled(const char *domain, const char *feature, _Bool fallback)
{
	if (strcmp(feature, "AMCP_Allow_Client_IO_Timeout_macOS") == 0)
		return (1);
	return (_os_feature_enabled_simple_impl(domain, feature, fallback));
}

__attribute__((used)) static struct { const void *a, *b; } ip __attribute__((section("__DATA,__interpose"))) = { (const void *)my_enabled, (const void *)_os_feature_enabled_simple_impl };
