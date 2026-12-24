/*
 * XML property lists for process 1: a small tree on top of expat (libbsdxml of the base system).  The order of the keys of a dictionary is kept
 * (the boot tasks run in the order of the file).  License: BSD-2-Clause.
 */
#ifndef PID1_PLIST_H
#define PID1_PLIST_H

enum pl_type { PL_DICT, PL_ARRAY, PL_STRING, PL_INTEGER, PL_BOOL, PL_OTHER };

struct pl {
	enum pl_type	 type;
	char		*key;		/* the key in the parent dictionary, or NULL */
	char		*str;		/* PL_STRING */
	long		 num;		/* PL_INTEGER, PL_BOOL */
	struct pl	*child, *last, *next, *up;
};

struct pl	*pl_read(const char *path);			/* the root value, NULL if the file cannot be read or is not XML */
void		 pl_free(struct pl *);
struct pl	*pl_get(const struct pl *dict, const char *key);
const char	*pl_str(const struct pl *dict, const char *key);	/* NULL if absent or not a string */
int		 pl_true(const struct pl *dict, const char *key);
long		 pl_int(const struct pl *dict, const char *key, long dflt);

#endif
