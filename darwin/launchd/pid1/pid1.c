/*
 * launchd of pearOS as process 1: a native FreeBSD program (static), so that it can start before the Mac's dyld and libraries are there.  As the launchd of a
 * Mac it runs its boot tasks (/System/Library/xpc/launchd.plist, key Boot), then the daemons of /System/Library/LaunchDaemons and /Library/LaunchDaemons;
 * it also owns the ttys, reaps the orphans and shuts the machine down.  Property lists with MachServices are left to the Mach bootstrap launchd (../launchd.c).
 * Design: docs development/LAUNCHD-PID1.md.  License: BSD-2-Clause.
 *
 * launchd -n [-r ROOT] [-t TIME]   reads the lists under ROOT, prints what would run (with the next calendar time after TIME) and exits (for the tests; no root)
 * launchd -T -r ROOT               runs the daemons of ROOT and nothing else, not as process 1 (for the tests)
 */
#include <sys/param.h>
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/reboot.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/wait.h>

#include <dirent.h>
#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <libutil.h>
#include <login_cap.h>
#include <pwd.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ttyent.h>
#include <unistd.h>

#include "../caltime.h"
#include "plist.h"

#define	BOOT_PLIST	"/System/Library/xpc/launchd.plist"
#define	LOGFILE		"/var/log/launchd-pid1.log"
#define	DEF_PATH	"/usr/bin:/bin:/usr/sbin:/sbin:/usr/local/bin:/usr/local/sbin"
#define	DEF_EXITTIMEOUT	20

struct job {
	struct job	*next;
	struct pl	*pl;
	const char	*label;
	pid_t		 pid;
	int		 keepalive;	/* 0 no, 1 always, 2 after a failed exit, 3 after a successful one */
	int		 throttle, interval;
	time_t		 started, due;	/* due: when to start again (KeepAlive, throttle; 0: not scheduled) */
	time_t		 fire;		/* StartCalendarInterval: the next time, wall clock (0: none) */
	time_t		 ifire;		/* StartInterval: the next time, uptime (0: not armed: the job runs) */
	struct cal_when	*cal;
	int		 ncal;
	const struct pl	*paths, *queues;	/* KeepAlive PathState, QueueDirectories */
	int		 loaded_from_tty;
	char		*tty;		/* a getty of /etc/ttys */
	char		*ttycmd;
};

static struct job	*jobs;
static int		 logfd = -1, confd = -1;
static int		 dryrun, stopping;
static int		 testing;	/* -T: only the jobs of the lists under the root, not as process 1 (the tests) */
static time_t		 drynow;	/* -t: the time of a dry run */
static const char	*root = "";

static void
logmsg(const char *fmt, ...)
{
	char line[1024], out[1100];
	struct timespec ts;
	va_list ap;
	int n;

	va_start(ap, fmt);
	vsnprintf(line, sizeof(line), fmt, ap);
	va_end(ap);
	if (dryrun || testing) {
		printf("%s\n", line);
		fflush(stdout);
		return;
	}
	clock_gettime(CLOCK_UPTIME, &ts);
	n = snprintf(out, sizeof(out), "launchd[%3ld.%03ld] %s\n", (long)ts.tv_sec, ts.tv_nsec / 1000000, line);
	if (n >= (int)sizeof(out))
		n = sizeof(out) - 1;
	if (confd >= 0)
		(void)write(confd, out, n);
	/* the file is opened again each time: /var is replaced by a memory file system during the boot */
	if ((logfd = open(LOGFILE, O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC | O_NONBLOCK, 0644)) >= 0) {
		(void)write(logfd, out, n);
		close(logfd);
	}
}

/* ---- processes ---- */

/*
 * The kernel drops a signal that would kill or stop process 1 while its action is the default one (and those that are ignored by default), also while it is
 * blocked: without a handler shutdown(8) (SIGINT, SIGUSR2 ...) and reboot(8) (SIGTSTP) are lost.  The handler never runs: the signals stay blocked and
 * next_signal() takes them.
 */
static void
caught(int sig __unused)
{
}

static void
catch_signals(void)
{
	static const int list[] = { SIGHUP, SIGINT, SIGTERM, SIGUSR1, SIGUSR2, SIGWINCH, SIGTSTP, SIGINFO, SIGCHLD, SIGALRM, SIGEMT };
	struct sigaction sa = { .sa_handler = caught };

	sigfillset(&sa.sa_mask);
	for (size_t i = 0; i < nitems(list); i++)
		sigaction(list[i], &sa, NULL);
}

/* in the child: signals as a program expects them, a session of its own */
static void
child_setup(void)
{
	sigset_t none;
	int i;

	for (i = 1; i < NSIG; i++)
		signal(i, SIG_DFL);
	sigemptyset(&none);
	sigprocmask(SIG_SETMASK, &none, NULL);
	setsid();
}

static void
redirect(const char *path, int fd, int flags)
{
	int n;

	if (path == NULL || (n = open(path, flags, 0644)) < 0)
		return;
	if (n != fd) {
		dup2(n, fd);
		close(n);
	}
}

/* argv of a job or a boot task: ProgramArguments, with Program as the file if both are there */
static char **
job_argv(const struct pl *d, const char **file)
{
	const struct pl *a = pl_get(d, "ProgramArguments"), *c;
	const char *prog = pl_str(d, "Program");
	char **argv;
	int n = 0;

	if (a != NULL && a->type == PL_ARRAY)
		for (c = a->child; c != NULL; c = c->next)
			n++;
	if (n == 0 && prog == NULL)
		return (NULL);
	if ((argv = calloc(n + 2, sizeof(*argv))) == NULL)
		return (NULL);
	if (n == 0)
		argv[0] = __DECONST(char *, prog);
	else {
		n = 0;
		for (c = a->child; c != NULL; c = c->next)
			argv[n++] = c->type == PL_STRING ? c->str : __DECONST(char *, "");
	}
	*file = prog != NULL ? prog : argv[0];
	return (argv);
}

/* the key of SoftResourceLimits / HardResourceLimits (launchd.plist(5)) and the limit it sets */
static const struct {
	const char	*key;
	int		 resource;
} limit_keys[] = {
	{ "Core", RLIMIT_CORE },
	{ "CPU", RLIMIT_CPU },
	{ "Data", RLIMIT_DATA },
	{ "FileSize", RLIMIT_FSIZE },
	{ "MemoryLock", RLIMIT_MEMLOCK },
	{ "NumberOfFiles", RLIMIT_NOFILE },
	{ "NumberOfProcesses", RLIMIT_NPROC },
	{ "ResidentSetSize", RLIMIT_RSS },
	{ "Stack", RLIMIT_STACK },
};

/* the job's own limits, on top of those of the login class */
static void
job_limits(const struct pl *d)
{
	const struct pl *soft = pl_get(d, "SoftResourceLimits"), *hard = pl_get(d, "HardResourceLimits");

	if (soft != NULL && soft->type != PL_DICT)
		soft = NULL;
	if (hard != NULL && hard->type != PL_DICT)
		hard = NULL;
	for (size_t i = 0; i < nitems(limit_keys); i++) {
		long s = soft != NULL ? pl_int(soft, limit_keys[i].key, -1) : -1;
		long h = hard != NULL ? pl_int(hard, limit_keys[i].key, -1) : -1;
		struct rlimit r;

		if ((s < 0 && h < 0) || getrlimit(limit_keys[i].resource, &r) != 0)
			continue;
		if (h >= 0)
			r.rlim_max = h;
		if (s >= 0)
			r.rlim_cur = s;
		if (r.rlim_cur > r.rlim_max)
			r.rlim_cur = r.rlim_max;
		if (setrlimit(limit_keys[i].resource, &r) != 0)
			fprintf(stderr, "launchd: %s: %s\n", limit_keys[i].key, strerror(errno));
	}
}

/*
 * The user of a job (root without UserName) with the limits, priority and umask of the login class "daemon" of /etc/login.conf, as rc(8) gave them to every
 * service (limits -C daemon); then what the property list itself says (Umask, Nice, *ResourceLimits).
 */
static void
job_context(const struct pl *d)
{
	unsigned int flags = LOGIN_SETRESOURCES | LOGIN_SETPRIORITY | LOGIN_SETUMASK;
	const char *user = pl_str(d, "UserName");
	struct passwd *pw;
	login_cap_t *lc;
	long v;

	pw = user != NULL ? getpwnam(user) : getpwuid(0);
	if (pw == NULL && user != NULL)
		_exit(78);		/* EX_CONFIG */
	lc = login_getclass("daemon");
	/* the limits of the plist may raise a hard limit: set them while still root */
	if (setusercontext(lc, pw, 0, flags) != 0)
		fprintf(stderr, "launchd: login class daemon: %s\n", strerror(errno));
	job_limits(d);
	if ((v = pl_int(d, "Umask", -1)) >= 0)
		umask(v);
	if ((v = pl_int(d, "Nice", 0)) != 0)
		(void)setpriority(PRIO_PROCESS, 0, v);
	if (user != NULL) {
		if (setusercontext(NULL, pw, pw->pw_uid, LOGIN_SETGROUP | LOGIN_SETLOGIN | LOGIN_SETUSER) != 0)
			_exit(78);
		setenv("HOME", pw->pw_dir, 1);
		setenv("USER", pw->pw_name, 1);
		setenv("LOGNAME", pw->pw_name, 1);
	}
	login_close(lc);
}

static pid_t
spawn(const struct pl *d, const char *label)
{
	const struct pl *env, *c;
	const char *file, *wd;
	char **argv;
	pid_t pid;

	if ((argv = job_argv(d, &file)) == NULL)
		return (-1);
	pid = fork();
	if (pid != 0) {
		if (pid < 0)
			logmsg("%s: fork: %s", label, strerror(errno));
		free(argv);
		return (pid);
	}
	child_setup();
	setenv("PATH", DEF_PATH, 1);
	setenv("HOME", "/", 1);
	setenv("XPC_SERVICE_NAME", label, 1);
	redirect("/dev/null", 0, O_RDONLY);
	redirect(LOGFILE, 1, O_WRONLY | O_APPEND | O_CREAT);
	dup2(1, 2);
	redirect(pl_str(d, "StandardInPath"), 0, O_RDONLY);
	redirect(pl_str(d, "StandardOutPath"), 1, O_WRONLY | O_APPEND | O_CREAT);
	redirect(pl_str(d, "StandardErrorPath"), 2, O_WRONLY | O_APPEND | O_CREAT);
	env = pl_get(d, "EnvironmentVariables");
	if (env != NULL && env->type == PL_DICT)
		for (c = env->child; c != NULL; c = c->next)
			if (c->key != NULL && c->type == PL_STRING)
				setenv(c->key, c->str, 1);
	job_context(d);
	wd = pl_str(d, "WorkingDirectory");
	(void)chdir(wd != NULL ? wd : "/");
	execv(file, argv);
	fprintf(stderr, "launchd: %s: %s: %s\n", label, file, strerror(errno));
	_exit(78);
}

static void
start_tty(struct job *j)
{
	char *argv[16], *cmd, *p, *w;
	int n = 0;

	if ((cmd = strdup(j->ttycmd)) == NULL)
		return;
	for (p = cmd; n < 14 && (w = strsep(&p, " \t")) != NULL;)
		if (*w != '\0') {
			if (*w == '"')
				w++;
			if (*w != '\0' && w[strlen(w) - 1] == '"')
				w[strlen(w) - 1] = '\0';
			argv[n++] = w;
		}
	argv[n++] = j->tty;
	argv[n] = NULL;
	j->started = time(NULL);
	if ((j->pid = fork()) == 0) {
		child_setup();
		execv(argv[0], argv);
		_exit(78);
	}
	free(cmd);
}

static void
job_start(struct job *j)
{
	j->due = 0;
	if (j->pid > 0 || stopping)
		return;
	if (j->tty != NULL) {
		start_tty(j);
		return;
	}
	j->started = time(NULL);
	j->pid = spawn(j->pl, j->label);
	if (j->pid > 0) {
		j->ifire = 0;
		logmsg("%s: pid %d", j->label, (int)j->pid);
	}
}

/* ---- when a job starts ---- */

static time_t
uptime(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_UPTIME, &ts);
	return (ts.tv_sec);
}

/* one dictionary of StartCalendarInterval; a value that is not a number or out of range leaves that key out, the others stay (caltime.h) */
static void
cal_add(struct job *j, const struct pl *d)
{
	struct cal_when w, *n;
	const struct pl *c;

	if (d->type != PL_DICT)
		return;
	cal_init(&w);
	for (c = d->child; c != NULL; c = c->next)
		if (c->key == NULL || c->type != PL_INTEGER || cal_set(&w, c->key, c->num) != 0)
			logmsg("%s: StartCalendarInterval: bad key %s left out", j->label, c->key != NULL ? c->key : "?");
	if ((n = realloc(j->cal, (j->ncal + 1) * sizeof(*n))) == NULL)
		return;
	j->cal = n;
	n[j->ncal++] = w;
}

/* the earliest of the entries after now */
static time_t
calendar_next(const struct job *j, time_t now)
{
	time_t best = 0, t;

	tzset();
	for (int i = 0; i < j->ncal; i++)
		if ((t = cal_next(&j->cal[i], now)) > now && (best == 0 || t < best))
			best = t;
	return (best);
}

static void
schedule(struct job *j)
{
	if (j->ncal > 0)
		j->fire = calendar_next(j, time(NULL));
	if (j->interval > 0)
		j->ifire = uptime() + j->interval;
}

static int
dir_has_entries(const char *path)
{
	struct dirent *e;
	DIR *d;
	int n = 0;

	if ((d = opendir(path)) == NULL)
		return (0);
	while (n == 0 && (e = readdir(d)) != NULL)
		n = strcmp(e->d_name, ".") != 0 && strcmp(e->d_name, "..") != 0;
	closedir(d);
	return (n);
}

/* KeepAlive PathState (a path exists, or does not) and QueueDirectories (a directory is not empty): any of them keeps the job alive */
static int
path_wanted(const struct job *j)
{
	const struct pl *c;
	struct stat st;
	char path[1024];

	for (c = j->paths != NULL ? j->paths->child : NULL; c != NULL; c = c->next)
		if (c->key != NULL) {
			snprintf(path, sizeof(path), "%s%s", root, c->key);
			if ((stat(path, &st) == 0) == (c->num != 0))
				return (1);
		}
	for (c = j->queues != NULL ? j->queues->child : NULL; c != NULL; c = c->next)
		if (c->type == PL_STRING) {
			snprintf(path, sizeof(path), "%s%s", root, c->str);
			if (dir_has_entries(path))
				return (1);
		}
	return (0);
}

/* ---- loading ---- */

static struct job *
job_find(const char *label)
{
	struct job *j;

	for (j = jobs; j != NULL; j = j->next)
		if (strcmp(j->label, label) == 0)
			return (j);
	return (NULL);
}

static void
job_add(struct job *j)
{
	struct job **p;

	for (p = &jobs; *p != NULL; p = &(*p)->next)
		;
	*p = j;
}

static void
load_file(const char *path)
{
	const struct pl *cal, *c;
	struct pl *d, *ka, *se;
	const char *label, *file;
	struct job *j;
	char **argv;

	if ((d = pl_read(path)) == NULL || d->type != PL_DICT || (label = pl_str(d, "Label")) == NULL) {
		logmsg("%s: not a property list of a job", path);
		pl_free(d);
		return;
	}
	if (pl_true(d, "Disabled") || pl_get(d, "MachServices") != NULL || job_find(label) != NULL) {
		if (dryrun && pl_get(d, "MachServices") != NULL)
			logmsg("job %s: MachServices, left to the Mach launchd", label);
		pl_free(d);
		return;
	}
	if ((argv = job_argv(d, &file)) == NULL || (j = calloc(1, sizeof(*j))) == NULL) {
		logmsg("%s: no program", label);
		pl_free(d);
		return;
	}
	free(argv);
	j->pl = d;
	j->label = label;
	j->throttle = (int)pl_int(d, "ThrottleInterval", 10);
	j->interval = (int)pl_int(d, "StartInterval", 0);
	if ((cal = pl_get(d, "StartCalendarInterval")) != NULL && cal->type == PL_ARRAY)
		for (c = cal->child; c != NULL; c = c->next)
			cal_add(j, c);
	else if (cal != NULL)
		cal_add(j, cal);
	ka = pl_get(d, "KeepAlive");
	if (ka != NULL && ka->type == PL_DICT) {
		se = pl_get(ka, "SuccessfulExit");
		j->paths = pl_get(ka, "PathState");
		j->keepalive = se != NULL ? (se->num ? 3 : 2) : j->paths == NULL;
	} else
		j->keepalive = ka != NULL && ka->num != 0;
	j->queues = pl_get(d, "QueueDirectories");
	job_add(j);
	if (dryrun) {
		time_t next = calendar_next(j, drynow);
		char when[64] = "";

		logmsg("job %s: %s%s%s%s%s", label, file, pl_true(d, "RunAtLoad") ? " RunAtLoad" : "", j->keepalive ? " KeepAlive" : "",
		    j->paths || j->queues ? " on-path" : "", j->interval || j->ncal ? " timed" : "");
		if (next != 0) {
			strftime(when, sizeof(when), "%Y-%m-%d %H:%M", localtime(&next));
			logmsg("job %s: next %s", label, when);
		}
	}
}

static int
plist_filter(const struct dirent *e)
{
	size_t n = strlen(e->d_name);

	return (e->d_name[0] != '.' && n > 6 && strcmp(e->d_name + n - 6, ".plist") == 0);
}

static void
load_dir(const char *dir)
{
	struct dirent **names;
	char path[1024];
	int i, n;

	snprintf(path, sizeof(path), "%s%s", root, dir);
	if ((n = scandir(path, &names, plist_filter, alphasort)) < 0)
		return;
	for (i = 0; i < n; i++) {
		snprintf(path, sizeof(path), "%s%s/%s", root, dir, names[i]->d_name);
		load_file(path);
		free(names[i]);
	}
	free(names);
}

static void
load_ttys(void)
{
	struct ttyent *t;
	struct job *j;
	char label[64];

	setttyent();
	while ((t = getttyent()) != NULL) {
		if ((t->ty_status & TTY_ON) == 0 || t->ty_getty == NULL)
			continue;
		snprintf(label, sizeof(label), "com.apple.getty.%s", t->ty_name);
		if (job_find(label) != NULL || (j = calloc(1, sizeof(*j))) == NULL)
			continue;
		j->label = strdup(label);
		j->tty = strdup(t->ty_name);
		j->ttycmd = strdup(t->ty_getty);
		j->keepalive = 1;
		j->throttle = 5;
		job_add(j);
		if (dryrun)
			logmsg("tty %s: %s", j->tty, j->ttycmd);
	}
	endttyent();
}

static void
load_all(void)
{
	struct job *j, *first_new = NULL, **tail;

	for (tail = &jobs; *tail != NULL; tail = &(*tail)->next)
		;
	load_dir("/System/Library/LaunchDaemons");
	load_dir("/Library/LaunchDaemons");
	if (!testing)
		load_ttys();
	first_new = *tail;
	if (dryrun)
		return;
	for (j = first_new; j != NULL; j = j->next) {
		if (j->tty == NULL)
			schedule(j);
		if (j->tty != NULL || pl_true(j->pl, "RunAtLoad") || j->keepalive == 1 || j->keepalive == 2)
			job_start(j);
	}
}

/* ---- the loop ---- */

static void
exited(pid_t pid, int status)
{
	struct job *j;
	int ok = WIFEXITED(status) && WEXITSTATUS(status) == 0;
	time_t now = time(NULL);

	for (j = jobs; j != NULL; j = j->next)
		if (j->pid == pid)
			break;
	if (j == NULL)
		return;		/* an orphan */
	j->pid = 0;
	if (j->tty == NULL)
		logmsg("%s: exited, %s %d", j->label, WIFSIGNALED(status) ? "signal" : "status", WIFSIGNALED(status) ? WTERMSIG(status) : WEXITSTATUS(status));
	/* StartInterval counts from the end of the run; a time that passed while the job ran is missed (launchd.plist(5)) */
	if (j->interval > 0)
		j->ifire = uptime() + j->interval;
	if (stopping)
		return;
	if (j->keepalive == 1 || (j->keepalive == 2 && !ok) || (j->keepalive == 3 && ok))
		j->due = now >= j->started + j->throttle ? now : j->started + j->throttle;
}

static void
reap(void)
{
	pid_t pid;
	int status;

	while ((pid = waitpid(-1, &status, WNOHANG)) > 0)
		exited(pid, status);
}

/* the throttled restarts, the timers and the paths; called every second */
static void
run_due(void)
{
	struct job *j;
	time_t now = time(NULL), up = uptime();

	for (j = jobs; j != NULL; j = j->next) {
		int want = j->due != 0 && j->due <= now;

		/* a time that comes while the job runs is missed; after a sleep or a step of the clock the job runs once, then the next time is taken from now */
		if (j->fire != 0 && j->fire <= now) {
			want |= j->pid == 0;
			j->fire = calendar_next(j, now);
		}
		if (j->ifire != 0 && j->ifire <= up) {
			want |= j->pid == 0;
			j->ifire = up + j->interval;
		}
		if (j->pid == 0 && j->due == 0 && (j->paths != NULL || j->queues != NULL) && path_wanted(j))
			want = 1;
		if (!want || j->pid > 0 || stopping) {
			if (j->due != 0 && j->due <= now)
				j->due = 0;
			continue;
		}
		/* not sooner than ThrottleInterval after the last start */
		if (j->started != 0 && now < j->started + j->throttle) {
			j->due = j->started + j->throttle;
			continue;
		}
		job_start(j);
	}
}

/* waits for a signal for at most one second */
static int
next_signal(void)
{
	static const struct timespec tick = { 1, 0 };
	sigset_t all;
	siginfo_t si;

	sigfillset(&all);
	if (sigtimedwait(&all, &si, &tick) < 0)
		return (0);
	return (si.si_signo);
}

/* ---- boot tasks ---- */

/* runs a program and waits for it, reaping what else ends; the exit status, or -1 */
static int
run_wait(const struct pl *d, const char *name)
{
	int status;
	pid_t pid, p;

	if ((pid = spawn(d, name)) < 0)
		return (-1);
	for (;;) {
		p = waitpid(-1, &status, 0);
		if (p == pid)
			return (WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status));
		if (p > 0)
			exited(p, status);
		else if (errno != EINTR)
			return (-1);
	}
}

static void
single_user(void)
{
	int status;
	pid_t pid, p;

	logmsg("single user: a shell on the console; leave it to go on with the boot");
	if (confd >= 0) {
		close(confd);
		confd = -1;
	}
	(void)revoke("/dev/console");
	if ((pid = fork()) == 0) {
		child_setup();
		int fd = open("/dev/console", O_RDWR);
		if (fd >= 0) {
			(void)ioctl(fd, TIOCSCTTY, 0);
			dup2(fd, 0);
			dup2(fd, 1);
			dup2(fd, 2);
			if (fd > 2)
				close(fd);
		}
		setenv("PATH", DEF_PATH, 1);
		setenv("HOME", "/", 1);
		setenv("TERM", "vt100", 1);
		execl("/bin/sh", "-sh", (char *)NULL);
		_exit(78);
	}
	while (pid > 0) {
		p = waitpid(-1, &status, 0);
		if (p == pid)
			break;
		if (p < 0 && errno != EINTR)
			break;
	}
	confd = open("/dev/console", O_WRONLY | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
}

/* the tasks of a key of launchd.plist (Boot, Shutdown), in the order of the file */
static void
boot_tasks(const struct pl *cfg, const char *key, int single)
{
	const struct pl *list = pl_get(cfg, key), *t;
	int rc;

	if (list == NULL || list->type != PL_DICT)
		return;
	for (t = list->child; t != NULL; t = t->next) {
		if (t->key == NULL || t->type != PL_DICT || pl_true(t, "Disabled"))
			continue;
		if (single && !pl_true(t, "PerformInSingleUser"))
			continue;
		if (dryrun) {
			logmsg("%s task %s", key, t->key);
			continue;
		}
		logmsg("%s task %s", key, t->key);
		if (pl_true(t, "Async")) {
			(void)spawn(t, t->key);
			continue;
		}
		rc = run_wait(t, t->key);
		if (rc != 0) {
			logmsg("%s task %s failed: %d", key, t->key, rc);
			if (pl_true(t, "RequireSuccess"))
				single_user();
		}
	}
}

/* ---- shutdown ---- */

static int
jobs_running(void)
{
	struct job *j;
	int n = 0;

	for (j = jobs; j != NULL; j = j->next)
		n += j->pid > 0;
	return (n);
}

static void
wait_seconds(int limit, int (*busy)(void))
{
	time_t end = time(NULL) + limit;

	while (time(NULL) < end) {
		reap();
		if (busy != NULL && !busy())
			return;
		(void)next_signal();
	}
}

static int
any_process(void)
{
	/* kill(-1, 0) fails with ESRCH when process 1 is the only one left (system processes are not counted) */
	return (kill(-1, 0) == 0);
}

static void
stop_all(void)
{
	struct job *j;
	int limit = 1;

	stopping = 1;
	for (j = jobs; j != NULL; j = j->next) {
		int t = j->pl != NULL ? (int)pl_int(j->pl, "ExitTimeOut", DEF_EXITTIMEOUT) : 2;

		if (j->pid <= 0)
			continue;
		if (t > limit)
			limit = t;
		/* a getty has a shell below it: SIGHUP, as when the line drops */
		if (j->tty != NULL)
			kill(-j->pid, SIGHUP);
		kill(-j->pid, SIGTERM);
		kill(j->pid, SIGTERM);
	}
	wait_seconds(limit > 60 ? 60 : limit, jobs_running);
	(void)kill(-1, SIGTERM);
	(void)kill(-1, SIGCONT);
	wait_seconds(5, any_process);
	(void)kill(-1, SIGKILL);
	wait_seconds(5, any_process);
}

static void
shut_down(const struct pl *cfg, int howto)
{
	logmsg("shutting down (%#x)", howto);
	/* the Shutdown tasks stop services in order while they still run; no job is started again meanwhile */
	stopping = 1;
	boot_tasks(cfg, "Shutdown", 0);
	stop_all();
	sync();
	reboot(howto);
	logmsg("reboot(2): %s", strerror(errno));
	for (;;)
		pause();
}

static void
dump(void)
{
	struct job *j;

	for (j = jobs; j != NULL; j = j->next)
		logmsg("job %s pid %d", j->label, (int)j->pid);
}

int
main(int argc, char **argv)
{
	struct pl *cfg;
	sigset_t all;
	char path[1024];
	int single = 0, i, sig;

	drynow = time(NULL);
	for (i = 1; i < argc; i++) {
		if (strcmp(argv[i], "-s") == 0)
			single = 1;
		else if (strcmp(argv[i], "-n") == 0)
			dryrun = 1;
		else if (strcmp(argv[i], "-T") == 0)
			testing = 1;
		else if (strcmp(argv[i], "-t") == 0 && i + 1 < argc)
			drynow = (time_t)strtoll(argv[++i], NULL, 10);
		else if (strcmp(argv[i], "-r") == 0 && i + 1 < argc)
			root = argv[++i];
	}
	if (testing) {
		if (root[0] == '\0')
			errx(1, "-T needs -r root");
		load_all();
		for (;;) {
			sleep(1);
			reap();
			run_due();
		}
	}
	if (!dryrun && getpid() != 1)
		errx(1, "this program is process 1; -n [-r root] shows what it would run");
	if (!dryrun) {
		sigfillset(&all);
		sigprocmask(SIG_SETMASK, &all, NULL);
		catch_signals();
		(void)setsid();
		(void)setlogin("root");
		umask(022);
		(void)chdir("/");
		/* the kernel gives process 1 no descriptor: 0, 1 and 2 must exist, or a later file takes their place */
		for (int fd = 0; fd < 3; fd++)
			if (fcntl(fd, F_GETFD) < 0)
				(void)open("/dev/null", O_RDWR);
		confd = open("/dev/console", O_WRONLY | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
		logmsg("process 1%s", single ? ", single user" : "");
	}
	snprintf(path, sizeof(path), "%s%s", root, BOOT_PLIST);
	if ((cfg = pl_read(path)) == NULL)
		logmsg("%s: cannot read it", path);
	if (dryrun) {
		boot_tasks(cfg, "Boot", single);
		load_all();
		boot_tasks(cfg, "Shutdown", 0);
		return (cfg == NULL);
	}
	if (single) {
		boot_tasks(cfg, "Boot", 1);
		single_user();
	}
	/* no list of boot tasks: nothing is mounted, a shell is all that can be offered */
	if (cfg == NULL)
		single_user();
	boot_tasks(cfg, "Boot", 0);
	load_all();
	logmsg("boot done");
	for (;;) {
		sig = next_signal();
		switch (sig) {
		case SIGINT:
			shut_down(cfg, RB_AUTOBOOT);
			break;
		case SIGUSR1:
			shut_down(cfg, RB_HALT);
			break;
		case SIGUSR2:
			shut_down(cfg, RB_HALT | RB_POWEROFF);
			break;
		case SIGWINCH:
			shut_down(cfg, RB_HALT | RB_POWERCYCLE);
			break;
		case SIGTERM:		/* shutdown(8) with no option: single user, then the daemons again */
			stop_all();
			single_user();
			stopping = 0;
			for (struct job *j = jobs; j != NULL; j = j->next)
				if (j->tty != NULL || j->keepalive == 1 || pl_true(j->pl, "RunAtLoad"))
					job_start(j);
			break;
		case SIGTSTP:		/* reboot(8) is about to kill everything: nothing is started any more */
			stopping = 1;
			break;
		case SIGHUP:
			load_all();
			break;
		case SIGINFO:
			dump();
			break;
		}
		reap();
		run_due();
	}
}
