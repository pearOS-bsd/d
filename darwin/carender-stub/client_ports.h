/* The client ports the render server knows, by pid.  A program registers more than once (the Finder: once more for every menu it opens) and the luma of a backdrop goes to one of those ports.
 * Freestanding: carender-stub.c includes it; test_client_ports.c builds it on any host. */
#ifndef CARENDER_CLIENT_PORTS_H
#define CARENDER_CLIENT_PORTS_H

#define NCLIENTS 256
typedef struct { unsigned int pid, port; } client_port_t;	/* port 0: free */
typedef struct { client_port_t c[NCLIENTS]; unsigned int n, ring; } client_ports_t;

/* a CASRegisterClient of pid: the port is added next to the others of that pid */
static void client_ports_add(client_ports_t *t, unsigned int pid, unsigned int port)
{
	unsigned int j, slot = NCLIENTS;

	for (j = 0; j < t->n; j++)
		if (t->c[j].pid == pid && t->c[j].port == port)
			return;
	for (j = 0; j < t->n && slot == NCLIENTS; j++)
		if (!t->c[j].port)
			slot = j;
	if (slot == NCLIENTS)
		slot = t->n < NCLIENTS ? t->n++ : t->ring++ % NCLIENTS;	/* full: the oldest go first */
	t->c[slot].pid = pid;
	t->c[slot].port = port;
}
#endif
