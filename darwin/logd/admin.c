// SPDX-License-Identifier: BSD-2-Clause
// com.apple.logd.admin, the XPC service `log` (LoggingSupport) talks to.  Messages of macOS 26.7.2 (OSLogCaptureInflightBuffersToFile):
//   {operation: 6}  reply {persistdir_fd, timesyncdir_fd, uuidtextdir_fd (+ *_sbext, sandbox extensions)}: the local store
//   {operation: 11} reply {st}: write the buffers out
//   {operation: 10}                                                       sent first, no reply
//   {operation: 1, snapshot_file_descriptor: fd, logd_snapshot_flags: n}  reply {st: errno}: a tracev3 of the buffers not yet on disk
#include "logd.h"
#include <logd_xpc.h>
#include <grp.h>
#include <pwd.h>

// the chunks of one snapshot, written when all have been seen (the metadata a chunk needs may come after it)
struct shot { struct proc *p; firehose_chunk_pos_u pos; uint8_t data[FIREHOSE_CHUNK_SIZE]; struct shot *next; };
struct shots { struct shot *first, **last; };

static void answer(xpc_connection_t peer, xpc_object_t msg, int st)
{
	xpc_object_t reply = xpc_dictionary_create_reply(msg);
	if (!reply) return;
	xpc_dictionary_set_int64(reply, "st", st);
	xpc_connection_send_message(peer, reply);
	xpc_release(reply);
}

static int admin_user(uid_t uid)
{
	struct passwd *pw = getpwuid(uid);
	struct group *gr = getgrnam("admin");
	if (!pw || !gr) return 0;
	if (pw->pw_gid == gr->gr_gid) return 1;
	for (char **m = gr->gr_mem; *m; m++)
		if (!strcmp(*m, pw->pw_name)) return 1;
	return 0;
}

static void snapshot(int fd, xpc_connection_t peer, xpc_object_t msg)
{
	// on the heap: the block is copied, so a pointer into its own variables would be stale
	struct shots *q = calloc(1, sizeof *q);
	if (!q) { close(fd); answer(peer, msg, ENOMEM); return; }
	q->last = &q->first;
	xpc_object_t reply = xpc_dictionary_create_reply(msg);
	xpc_retain(peer);
	firehose_snapshot(^(firehose_client_t fc, firehose_snapshot_event_t event, firehose_chunk_t c, firehose_chunk_pos_u pos) {
		if (event == FIREHOSE_SNAPSHOT_EVENT_IO_BUFFER || event == FIREHOSE_SNAPSHOT_EVENT_MEM_BUFFER) {
			struct proc *p = firehose_client_get_context(fc);
			if (!p || pos.fcp_next_entry_offs <= 16 || pos.fcp_next_entry_offs > FIREHOSE_CHUNK_SIZE) return;
			pthread_mutex_lock(&logd_lock);
			if (pos.fcp_stream == firehose_stream_metadata) {
				proc_metadata(p, c->fc_data, pos.fcp_next_entry_offs - 16);
			} else {
				struct shot *s = malloc(sizeof *s);
				if (s) {
					proc_subsystems(p, fc);
					p->refs++;
					s->p = p; s->pos = pos; s->next = NULL;
					memcpy(s->data, c->fc_start, FIREHOSE_CHUNK_SIZE);
					*q->last = s; q->last = &s->next;
				}
			}
			pthread_mutex_unlock(&logd_lock);
		} else if (event == FIREHOSE_SNAPSHOT_EVENT_COMPLETE) {
			pthread_mutex_lock(&logd_lock);
			struct store *st = snapshot_open(fd);
			for (struct shot *s = q->first, *n; s; s = n) {
				n = s->next;
				if (st) snapshot_chunk(st, s->p, s->data, s->pos);
				proc_release(s->p);
				free(s);
			}
			if (st) snapshot_close(st); else close(fd);
			free(q);
			pthread_mutex_unlock(&logd_lock);
			if (reply) {
				xpc_dictionary_set_int64(reply, "st", st ? 0 : ENOMEM);
				xpc_connection_send_message(peer, reply);
				xpc_release(reply);
			}
			xpc_release(peer);
		}
	});
}

// the folders `log` reads as the local store, opened for it (no sandbox extensions: nothing here is behind a sandbox profile)
static void local_store(uid_t uid, xpc_connection_t peer, xpc_object_t msg)
{
	static const char *const dirs[][2] = { { "persistdir_fd", LOG_ROOT }, { "timesyncdir_fd", LOG_ROOT "/timesync" },
		{ "uuidtextdir_fd", UUIDTEXT_ROOT } };
	xpc_object_t reply = xpc_dictionary_create_reply(msg);
	if (!reply) return;
	// as the folders' modes on a Mac (root:admin 0750): the logs are for root and administrators
	int err = uid == 0 || admin_user(uid) ? 0 : EPERM;
	for (unsigned i = 0; !err && i < 3; i++) {
		int fd = open(dirs[i][1], O_RDONLY | O_DIRECTORY | O_CLOEXEC);
		if (fd < 0) { err = errno; break; }
		xpc_dictionary_set_fd(reply, dirs[i][0], fd);
		close(fd);
	}
	if (err) xpc_dictionary_set_uint64(reply, "errorcode", (uint64_t)err);
	xpc_connection_send_message(peer, reply);
	xpc_release(reply);
}

static void flush(void)
{
	pthread_mutex_lock(&logd_lock);
	store_flush();
	pthread_mutex_unlock(&logd_lock);
}

void admin_start(void)
{
	xpc_connection_t service = xpc_connection_create_mach_service("com.apple.logd.admin", NULL, XPC_CONNECTION_MACH_SERVICE_LISTENER);
	xpc_connection_set_event_handler(service, ^(xpc_object_t peer) {
		if (xpc_get_type(peer) != XPC_TYPE_CONNECTION) return;
		xpc_connection_set_event_handler(peer, ^(xpc_object_t msg) {
			if (xpc_get_type(msg) != XPC_TYPE_DICTIONARY) return;
			uint64_t op = xpc_dictionary_get_uint64(msg, "operation");
			uid_t uid = xpc_connection_get_euid(peer);
			if (op == 10) {
				flush();
			} else if (op == 11) {
				flush();
				answer(peer, msg, 0);
			} else if (op == 6) {
				flush();
				local_store(uid, peer, msg);
			} else if (op == 1) {
				int fd = uid == 0 || admin_user(uid) ? xpc_dictionary_dup_fd(msg, "snapshot_file_descriptor") : -1;
				if (fd >= 0) snapshot(fd, peer, msg);
				else answer(peer, msg, EPERM);
			} else {
				fprintf(stderr, "logd: com.apple.logd.admin operation %llu not served\n", op);
				answer(peer, msg, ENOTSUP);
			}
		});
		xpc_connection_activate(peer);
	});
	xpc_connection_activate(service);
}
