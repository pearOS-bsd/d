/*
 * The one launchd: ../launchd.c serves the Mach bootstrap and the jobs with MachServices, pid1/pid1.c (built into it) has the duties of process 1.
 * License: BSD-2-Clause.
 */
#ifndef SUP_H
#define SUP_H

/* pid1.c, called by launchd.c */
void	sup_init(int argc, char **argv);	/* process 1: signals, console, the boot plist */
void	sup_boot(void);				/* the boot tasks (served meanwhile), then the daemons */
void	sup_tick(void);				/* signals, timers, restarts; once for every turn of the loop */
void	sup_exited(int pid, int status);

/* launchd.c, called by pid1.c */
void	launchd_serve(void);			/* one turn: a message or a second */
void	launchd_daemon(const char *path);	/* a property list with MachServices */
void	launchd_exited(int pid, int status);	/* a child that pid1.c waited for */
void	launchd_stopping(int stopping);		/* a shutdown: nothing is started again */

#endif
