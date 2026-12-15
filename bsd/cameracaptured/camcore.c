#include "camcore.h"
#include <string.h>

void cam_init(struct cam *c, const struct cam_ops *ops) { memset(c, 0, sizeof *c); c->ops = *ops; }

static int has(const struct cam *c, int pid) { for (int i = 0; i < c->n; i++) if (c->pids[i] == pid) return 1; return 0; }

int cam_attach(struct cam *c, int pid)
{
	if (pid <= 0) return CAM_E_DENIED;
	if (has(c, pid)) return CAM_OK;
	if (c->n >= CAM_MAXCLIENTS) return CAM_E_BUSY;
	if (c->ops.session_ok(c->ops.ctx, pid) != 1) return CAM_E_SESSION;
	if (c->ops.tcc_allowed(c->ops.ctx, pid) != 1) return CAM_E_DENIED;
	if (!c->ind_on) {
		if (c->ops.indicator(c->ops.ctx, 1) != 0) return CAM_E_INDICATOR;       /* wait for the answer, then (and only then) the device */
		c->ind_on = 1;
	}
	if (!c->dev_open) {
		if (c->ops.dev_open(c->ops.ctx) != 0) {
			if (c->n == 0) { c->ops.indicator(c->ops.ctx, 0); c->ind_on = 0; }   /* nothing is open: no dot either */
			return CAM_E_DEVICE;
		}
		c->dev_open = 1;
	}
	c->pids[c->n++] = pid;
	return CAM_OK;
}

static void shutdown_all(struct cam *c)
{
	if (c->dev_open) { c->ops.dev_close(c->ops.ctx); c->dev_open = 0; }          /* the device first */
	if (c->ind_on) { c->ops.indicator(c->ops.ctx, 0); c->ind_on = 0; }           /* then the dot */
}

void cam_detach(struct cam *c, int pid)
{
	for (int i = 0; i < c->n; i++) if (c->pids[i] == pid) { c->pids[i] = c->pids[--c->n]; break; }
	if (c->n == 0) shutdown_all(c);
}

int cam_indicator_lost(struct cam *c)
{
	int dropped = c->n;
	if (c->dev_open) { c->ops.dev_close(c->ops.ctx); c->dev_open = 0; }
	c->ind_on = 0; c->n = 0;                                                      /* the registration is gone with the connection */
	return dropped;
}

int cam_recheck(struct cam *c, int *out, int max)
{
	int dropped = 0;
	for (int i = 0; i < c->n; ) {
		int pid = c->pids[i];
		if (c->ops.session_ok(c->ops.ctx, pid) == 1 && c->ops.tcc_allowed(c->ops.ctx, pid) == 1) { i++; continue; }
		if (dropped < max) out[dropped] = pid;
		dropped++;
		c->pids[i] = c->pids[--c->n];
	}
	if (dropped && c->n == 0) shutdown_all(c);
	return dropped;
}
