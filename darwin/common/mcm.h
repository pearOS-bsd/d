/* SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 *
 * mcm: the containers of macOS (MobileContainerManager) that secinitd and containermanagerd create on disk: the layout, the extended attributes and the
 * .com.apple.containermanagerd.metadata.plist, as Apple's containermanagerd writes them (measured on macOS 26.7.2, docs development/SECINITD.md).
 * Plain C, no header of Apple. */
#ifndef DARWIN_MCM_H
#define DARWIN_MCM_H
struct mcm_user {
	char home[1024];	/* the user's home, /Users/alex */
	unsigned int uid, gid;
};

/* the data container of an App Sandbox program: ~/Library/Containers/<id>/Data (class 2, schema 44), with its symlinks into the home folder, ~/Library/Application Scripts/<id>;
 * root receives the path of Data.  Returns 0, or an errno.  An existing container is kept as it is (its files are never touched). */
int mcm_data_container(const struct mcm_user *u, const char *id, char *root, unsigned long size);

/* an application group container: ~/Library/Group Containers/<group> (class 7, schema 2), created for `creator` (the bundle identifier of the program that asked first) */
int mcm_group_container(const struct mcm_user *u, const char *group, const char *creator, char *root, unsigned long size);

/* the UUID of a container (the extended attribute com.apple.containermanager.uuid of its folder) into out (37 bytes); 0 if it has none */
int mcm_container_uuid(const char *container, char *out);
/* 1 if ~/Library/Group Containers/<group> exists */
int mcm_group_exists(const struct mcm_user *u, const char *group);

/* a binary property list (bplist00) writer for the metadata: a small tree */
struct mcm_node;
struct mcm_node *mcm_dict(void);
struct mcm_node *mcm_array(void);
struct mcm_node *mcm_str(const char *s);
struct mcm_node *mcm_int(long v);
struct mcm_node *mcm_bool(int v);
struct mcm_node *mcm_data(const void *p, unsigned long n);
void mcm_set(struct mcm_node *dict, const char *key, struct mcm_node *v);
void mcm_add(struct mcm_node *array, struct mcm_node *v);
/* serialises; the result is malloc'd (*len bytes) */
unsigned char *mcm_bplist(struct mcm_node *root, unsigned long *len);
void mcm_free(struct mcm_node *n);
#endif
