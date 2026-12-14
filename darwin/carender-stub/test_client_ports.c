/* cc -o test_client_ports test_client_ports.c && ./test_client_ports */
#include "client_ports.h"
#include <stdio.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %d %s\n", __LINE__, #c); fails++; } } while (0)

static int ports_of(const client_ports_t *t, unsigned int pid, unsigned int want)
{
	unsigned int j;
	int n = 0, has = 0;

	for (j = 0; j < t->n; j++)
		if (t->c[j].pid == pid && t->c[j].port) {
			n++;
			has |= t->c[j].port == want;
		}
	return has ? n : -n;
}

int main(void)
{
	static client_ports_t t;
	unsigned int i;

	client_ports_add(&t, 10, 0x100);	/* the program */
	client_ports_add(&t, 10, 0x200);	/* a menu: the first port stays */
	CHECK(ports_of(&t, 10, 0x100) == 2);
	client_ports_add(&t, 10, 0x200);
	CHECK(ports_of(&t, 10, 0x200) == 2);
	t.c[1].port = 0;			/* found dead by a send: the place is used again */
	client_ports_add(&t, 11, 0x300);
	CHECK(t.n == 2 && ports_of(&t, 11, 0x300) == 1 && ports_of(&t, 10, 0x100) == 1);
	for (i = 0; i < 3 * NCLIENTS; i++)
		client_ports_add(&t, 1000 + i, 0x1000 + i);
	CHECK(t.n == NCLIENTS && ports_of(&t, 1000 + 3 * NCLIENTS - 1, 0x1000 + 3 * NCLIENTS - 1) == 1);
	printf("test_client_ports: %s\n", fails ? "FAIL" : "ok");
	return fails != 0;
}
