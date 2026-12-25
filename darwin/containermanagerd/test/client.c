/*
 * SPDX-License-Identifier: BSD-2-Clause
 * A client of containermanagerd through Apple's libsystem_containermanager: queries, lookups, app groups and personas.  mac.sh runs it against Apple's
 * daemon and against ours and compares the lines.
 */
#include <dlfcn.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <xpc/xpc.h>

static void *lib;
#define F(ret, name, ...) ret (*name)(__VA_ARGS__) = dlsym(lib, #name)

int
main(void)
{
	lib = dlopen("/usr/lib/system/libsystem_containermanager.dylib", RTLD_NOW);
	F(void *, container_query_create, void);
	F(void, container_query_set_class, void *, uint64_t);
	F(void, container_query_set_identifiers, void *, xpc_object_t);
	F(void, container_query_operation_set_flags, void *, uint64_t);
	F(long long, container_query_count_results, void *);
	F(void *, container_query_get_single_result, void *);
	F(void *, container_query_get_last_error, void *);
	F(uint64_t, container_error_get_type, void *);
	F(const char *, container_object_get_identifier, void *);
	F(const char *, container_object_get_path, void *);
	F(uint64_t, container_object_get_class, void *);
	F(const char *, container_object_get_sandbox_token, void *);
	F(char *, container_create_or_lookup_path_for_current_user, uint64_t, const char *, bool, bool, bool *, uint64_t *);
	F(char *, container_create_or_lookup_app_group_path_by_app_group_identifier, const char *, uint64_t *);
	F(xpc_object_t, container_copy_persona_unique_strings, uint64_t *);
	const char *home = getenv("HOME");
	static const char *const ids[] = { "org.pearos.cmtest-client", "org.pearos.other" };

	for (uint64_t c = 1; c <= 14; c++)
		for (int i = 0; i < 2; i++) {
			void *q = container_query_create(), *o;
			xpc_object_t s = xpc_string_create(ids[i]);
			long long n;

			container_query_set_class(q, c);
			container_query_set_identifiers(q, s);
			container_query_operation_set_flags(q, 0x900000000ull | (c == 2 && i == 0));
			n = container_query_count_results(q);
			printf("class %llu %s: %lld results, error %llu\n", (unsigned long long)c, ids[i], n,
			    (unsigned long long)container_error_get_type(container_query_get_last_error(q)));
			if (n == 1 && (o = container_query_get_single_result(q)) != NULL)
				printf("  %s %llu %s token %d\n", container_object_get_identifier(o), (unsigned long long)container_object_get_class(o),
				    container_object_get_path(o) + strlen(home), container_object_get_sandbox_token(o) != NULL);
		}
	{
		uint64_t why = 0;
		bool existed = false;
		char *p = container_create_or_lookup_path_for_current_user(2, ids[0], true, false, &existed, &why);

		printf("data %s existed %d %llu\n", p ? p + strlen(home) : "-", existed, (unsigned long long)why);
		why = 0;
		p = container_create_or_lookup_path_for_current_user(7, "group.org.pearos.cmtest", true, false, &existed, &why);
		printf("group %s %llu\n", p ? p + strlen(home) : "-", (unsigned long long)why);
		why = 0;
		p = container_create_or_lookup_path_for_current_user(7, "group.org.pearos.not-mine", true, false, &existed, &why);
		printf("other group %s %llu\n", p ? p + strlen(home) : "-", (unsigned long long)why);
		why = 0;
		p = container_create_or_lookup_app_group_path_by_app_group_identifier("group.org.pearos.cmtest", &why);
		printf("app group %s %llu\n", p ? p + strlen(home) : "-", (unsigned long long)why);
		why = 0;
		xpc_object_t a = container_copy_persona_unique_strings(&why);
		printf("personas %zu %s %llu\n", a ? xpc_array_get_count(a) : 0, a && xpc_array_get_count(a) ? xpc_array_get_string(a, 0) : "-",
		    (unsigned long long)why);
	}
	return 0;
}
