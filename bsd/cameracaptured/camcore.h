/* cameracaptured, the core: the order of things and what happens when a part fails.  No system calls here: the parts are
 * behind cam_ops so that every row of the "fails closed" table (docs/development/PRIVACY-INDICATOR.md) can be tested.
 * The rule: the device is opened only after (1) the session may use the camera, (2) TCC allowed this client and (3) the
 * window server has shown the indicator.  Anything else means no camera. */
#ifndef CAMCORE_H
#define CAMCORE_H

#define CAM_MAXCLIENTS 32

enum { CAM_OK = 0, CAM_E_SESSION = 1, CAM_E_DENIED = 2, CAM_E_INDICATOR = 3, CAM_E_DEVICE = 4, CAM_E_BUSY = 5 };

struct cam_ops {
	void *ctx;
	int (*session_ok)(void *ctx, int pid);   /* 1: the client belongs to the active (console) session; anything else: no */
	int (*tcc_allowed)(void *ctx, int pid);  /* 1: TCC says allowed; 0, error, "unknown", daemon down: no */
	int (*indicator)(void *ctx, int on);     /* show (1) or withdraw (0) the dot; 0 when WindowServer confirmed, else an error */
	int (*dev_open)(void *ctx);              /* 0 when the device is open */
	void (*dev_close)(void *ctx);
};

struct cam {
	struct cam_ops ops;
	int pids[CAM_MAXCLIENTS], n;
	int dev_open, ind_on;
};

void cam_init(struct cam *c, const struct cam_ops *ops);
int cam_attach(struct cam *c, int pid);        /* CAM_OK, or the reason the client does not get the camera */
void cam_detach(struct cam *c, int pid);       /* the last client closes the device first, then withdraws the indicator */
/* the connection to the window server died (it crashed or restarted): the device is closed first and every client is
 * dropped; the dot is not shown any more, so nothing may stay open.  Returns the number of clients dropped. */
int cam_indicator_lost(struct cam *c);
/* run again for every open client the checks that were made at attach (session and TCC): a client that fails one (tccd was
 * killed or hangs, the user took the permission away, the session changed) loses the camera now, not at its next request.
 * Fails closed: "unknown" counts as no.  The pids dropped go to out[] (at most max); the number dropped is returned.
 * The device and the dot go with the last client. */
int cam_recheck(struct cam *c, int *out, int max);
#endif
