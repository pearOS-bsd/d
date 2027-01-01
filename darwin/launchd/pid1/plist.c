/*
 * XML property lists for process 1 (see plist.h).  License: BSD-2-Clause.
 */
#ifdef __APPLE__
#include "darwin.h"
#else
#include <bsdxml.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#endif

#include "plist.h"

struct state {
	struct pl	*root, *cur;	/* cur: the open container */
	char		*key;
	char		*text;
	size_t		 len;
	int		 failed, depth;
};

static struct pl *
node(struct state *s, enum pl_type type)
{
	struct pl *n = calloc(1, sizeof(*n));

	if (n == NULL) {
		s->failed = 1;
		return (NULL);
	}
	n->type = type;
	n->key = s->key;
	s->key = NULL;
	n->up = s->cur;
	if (s->cur != NULL) {
		if (s->cur->last != NULL)
			s->cur->last->next = n;
		else
			s->cur->child = n;
		s->cur->last = n;
	} else if (s->root == NULL)
		s->root = n;
	else {
		s->failed = 1;
		free(n->key);
		free(n);
		return (NULL);
	}
	return (n);
}

static void
start(void *u, const char *name, const char **atts __unused)
{
	struct state *s = u;
	struct pl *n;

	s->len = 0;
	if (s->text != NULL)
		s->text[0] = '\0';
	if (++s->depth > 32) {
		s->failed = 1;
		return;
	}
	if (strcmp(name, "dict") == 0 || strcmp(name, "array") == 0) {
		n = node(s, name[0] == 'd' ? PL_DICT : PL_ARRAY);
		if (n != NULL)
			s->cur = n;
	}
}

static void
end(void *u, const char *name)
{
	struct state *s = u;
	const char *text = s->text != NULL ? s->text : "";
	struct pl *n;

	s->depth--;
	if (strcmp(name, "plist") == 0)
		return;
	if (strcmp(name, "dict") == 0 || strcmp(name, "array") == 0) {
		if (s->cur != NULL)
			s->cur = s->cur->up;
	} else if (strcmp(name, "key") == 0) {
		free(s->key);
		s->key = strdup(text);
	} else if (strcmp(name, "string") == 0) {
		if ((n = node(s, PL_STRING)) != NULL)
			n->str = strdup(text);
	} else if (strcmp(name, "integer") == 0) {
		if ((n = node(s, PL_INTEGER)) != NULL)
			n->num = strtol(text, NULL, 10);
	} else if (strcmp(name, "true") == 0 || strcmp(name, "false") == 0) {
		if ((n = node(s, PL_BOOL)) != NULL)
			n->num = name[0] == 't';
	} else
		(void)node(s, PL_OTHER);
	s->len = 0;
}

static void
chars(void *u, const char *p, int len)
{
	struct state *s = u;
	char *t;

	if (s->len + len > 65536 || (t = realloc(s->text, s->len + len + 1)) == NULL) {
		s->failed = 1;
		return;
	}
	s->text = t;
	memcpy(t + s->len, p, len);
	s->len += len;
	t[s->len] = '\0';
}

#ifdef __APPLE__
/* a Mac has no libbsdxml; expat is not among the libraries process 1 loads.  The part of XML that property lists use */
static int
is_space(char c)
{
	return (c == ' ' || c == '\t' || c == '\r' || c == '\n');
}

/* "&amp;" and the other entities of XML, in place */
static size_t
unescape(char *t, size_t n)
{
	static const char *const ent[] = { "&amp;", "&lt;", "&gt;", "&quot;", "&apos;" };
	static const char rep[] = "&<>\"'";
	size_t i, o;

	for (i = o = 0; i < n; o++) {
		int e;

		for (e = 0; e < 5 && strncmp(t + i, ent[e], strlen(ent[e])) != 0; e++)
			;
		if (e < 5) {
			t[o] = rep[e];
			i += strlen(ent[e]);
		} else
			t[o] = t[i++];
	}
	return (o);
}

static void
parse(struct state *s, char *p)
{
	char *q, name[16];
	size_t n;
	int closing, empty;

	while (!s->failed && *p != '\0') {
		if (*p != '<') {
			for (q = p; *q != '\0' && *q != '<'; q++)
				;
			n = unescape(p, q - p);
			chars(s, p, (int)n);
			p = q;
			continue;
		}
		if (strncmp(p, "<!--", 4) == 0) {
			if ((q = strstr(p, "-->")) == NULL)
				break;
			p = q + 3;
			continue;
		}
		if ((q = strchr(p, '>')) == NULL)
			break;
		if (p[1] == '?' || p[1] == '!') {
			p = q + 1;
			continue;
		}
		closing = p[1] == '/';
		empty = q[-1] == '/';
		p += 1 + closing;
		for (n = 0; p < q && !is_space(*p) && *p != '/' && n < sizeof(name) - 1; p++)
			name[n++] = *p;
		name[n] = '\0';
		if (!closing)
			start(s, name, NULL);
		if (closing || empty)
			end(s, name);
		p = q + 1;
	}
	if (s->failed || *p != '\0' || s->depth != 0)
		s->failed = 1;
}

struct pl *
pl_read(const char *path)
{
	struct state s = { 0 };
	char *buf;
	ssize_t n, len = 0;
	int fd;

	if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0)
		return (NULL);
	if ((buf = malloc(262144)) == NULL) {
		close(fd);
		return (NULL);
	}
	while (len < 262143 && (n = read(fd, buf + len, 262143 - len)) > 0)
		len += n;
	close(fd);
	buf[len] = '\0';
	parse(&s, buf);
	free(buf);
	free(s.text);
	free(s.key);
	if (s.failed || s.root == NULL) {
		pl_free(s.root);
		return (NULL);
	}
	return (s.root);
}
#else
struct pl *
pl_read(const char *path)
{
	struct state s = { 0 };
	XML_Parser p;
	char buf[4096];
	ssize_t n;
	int fd;

	if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0)
		return (NULL);
	if ((p = XML_ParserCreate(NULL)) == NULL) {
		close(fd);
		return (NULL);
	}
	XML_SetUserData(p, &s);
	XML_SetElementHandler(p, start, end);
	XML_SetCharacterDataHandler(p, chars);
	do {
		n = read(fd, buf, sizeof(buf));
		if (n < 0 || XML_Parse(p, buf, (int)n, n == 0) == XML_STATUS_ERROR)
			s.failed = 1;
	} while (n > 0 && !s.failed);
	XML_ParserFree(p);
	close(fd);
	free(s.text);
	free(s.key);
	if (s.failed) {
		pl_free(s.root);
		return (NULL);
	}
	return (s.root);
}
#endif

void
pl_free(struct pl *n)
{
	struct pl *c, *next;

	if (n == NULL)
		return;
	for (c = n->child; c != NULL; c = next) {
		next = c->next;
		pl_free(c);
	}
	free(n->key);
	free(n->str);
	free(n);
}

struct pl *
pl_get(const struct pl *dict, const char *key)
{
	struct pl *c;

	if (dict == NULL || dict->type != PL_DICT)
		return (NULL);
	for (c = dict->child; c != NULL; c = c->next)
		if (c->key != NULL && strcmp(c->key, key) == 0)
			return (c);
	return (NULL);
}

const char *
pl_str(const struct pl *dict, const char *key)
{
	struct pl *v = pl_get(dict, key);

	return (v != NULL && v->type == PL_STRING ? v->str : NULL);
}

int
pl_true(const struct pl *dict, const char *key)
{
	struct pl *v = pl_get(dict, key);

	return (v != NULL && v->type == PL_BOOL && v->num != 0);
}

long
pl_int(const struct pl *dict, const char *key, long dflt)
{
	struct pl *v = pl_get(dict, key);

	return (v != NULL && v->type == PL_INTEGER ? v->num : dflt);
}
