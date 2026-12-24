/*
 * XML property lists for process 1 (see plist.h).  License: BSD-2-Clause.
 */
#include <bsdxml.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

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

static void XMLCALL
start(void *u, const XML_Char *name, const XML_Char **atts __unused)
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

static void XMLCALL
end(void *u, const XML_Char *name)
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

static void XMLCALL
chars(void *u, const XML_Char *p, int len)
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
