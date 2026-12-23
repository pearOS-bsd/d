/* SPDX-License-Identifier: BSD-2-Clause */
/* host test of the table parser of emptyshelld (the XPC part needs a Mach system): includes the source with main renamed. */
#define main shell_main
#include "../emptyshelld.c"
#undef main
#include <stdio.h>
#include <string.h>
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)
int
main(void)
{
	static char t[] = "# comment\ncom.a.one\treply\tstate=s:signed-out count=i:-3  signedIn=b:1\n\n  com.a.two none\r\ncom.a.three\treply\nbad.kv\treply\tx=q:1 y=s:ok\n";

	CHECK(parse(t, t + sizeof(t) - 1) == 4);
	CHECK(strcmp(svcs[0].name, "com.a.one") == 0 && svcs[0].mode == 1 && svcs[0].nkv == 3);
	CHECK(strcmp(svcs[0].kv[0].key, "state") == 0 && svcs[0].kv[0].type == 's' && strcmp(svcs[0].kv[0].sval, "signed-out") == 0);
	CHECK(svcs[0].kv[1].type == 'i' && svcs[0].kv[1].ival == -3);
	CHECK(svcs[0].kv[2].type == 'b' && svcs[0].kv[2].ival == 1);
	CHECK(strcmp(svcs[1].name, "com.a.two") == 0 && svcs[1].mode == 0 && svcs[1].nkv == 0);
	CHECK(strcmp(svcs[2].name, "com.a.three") == 0 && svcs[2].mode == 1 && svcs[2].nkv == 0);
	CHECK(strcmp(svcs[3].name, "bad.kv") == 0 && svcs[3].nkv == 1 && strcmp(svcs[3].kv[0].key, "y") == 0);	/* a pair with an unknown type letter is skipped */
	printf("PASS 4 services\n");
	return 0;
}
