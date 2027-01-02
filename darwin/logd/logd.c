// SPDX-License-Identifier: BSD-2-Clause
// logd of pearOS: programs send their os_log tracepoints as firehose chunks (libdispatch's protocol); logd writes them to tracev3 files that
// Apple's `log` reads.  The firehose server is Apple's libfirehose_server.
#include "logd.h"
#include <servers/bootstrap.h>

unsigned char __libfirehose_serverVersionString[] = "@(#)PROGRAM:libfirehose_server  PROJECT:libdispatch-1542.100.32\n";
double __libfirehose_serverVersionNumber = 1542.100;

pthread_mutex_t logd_lock = PTHREAD_MUTEX_INITIALIZER;	// the processes and the stores (chunks arrive on two queues)

static void chunk_received(firehose_client_t fc, firehose_event_t event, firehose_chunk_t c, firehose_chunk_pos_u pos)
{
	struct proc *p = firehose_client_get_context(fc);
	if (!p || pos.fcp_next_entry_offs <= offsetof(struct firehose_chunk_s, fc_data) || pos.fcp_next_entry_offs > FIREHOSE_CHUNK_SIZE) return;
	if (pos.fcp_stream == firehose_stream_metadata) {
		pthread_mutex_lock(&logd_lock);
		proc_metadata(p, c->fc_data, pos.fcp_next_entry_offs - offsetof(struct firehose_chunk_s, fc_data));
		pthread_mutex_unlock(&logd_lock);
		return;
	}
	int store = pos.fcp_stream == firehose_stream_persist ? STORE_PERSIST : pos.fcp_stream == firehose_stream_special ? STORE_SPECIAL :
		pos.fcp_stream == firehose_stream_signpost ? STORE_SIGNPOST : -1;
	if (store < 0) return;		// memory and debug streams are not kept on disk
	// what the new tracepoints name (images, subsystems) is in the metadata the client still holds (the peek takes the client's lock: not under ours)
	firehose_client_metadata_stream_peek(fc, event, NULL, ^bool(firehose_chunk_t m) {
		uint16_t end = m->fc_pos.fcp_next_entry_offs;
		if (end > offsetof(struct firehose_chunk_s, fc_data) && end <= FIREHOSE_CHUNK_SIZE) {
			pthread_mutex_lock(&logd_lock);
			proc_metadata(p, m->fc_data, end - offsetof(struct firehose_chunk_s, fc_data));
			pthread_mutex_unlock(&logd_lock);
		}
		return true;
	});
	pthread_mutex_lock(&logd_lock);
	proc_subsystems(p, fc);
	store_chunk(store, p, c->fc_start, pos);
	pthread_mutex_unlock(&logd_lock);
}

int main(void)
{
	umask(022);
	store_init();
	mach_port_t port = MACH_PORT_NULL;
	kern_return_t kr = bootstrap_check_in(bootstrap_port, "com.apple.logd", &port);
	if (kr) { fprintf(stderr, "logd: check in com.apple.logd: %d\n", kr); return 1; }
	firehose_server_init(port, ^(firehose_client_t fc, firehose_event_t event, firehose_chunk_t c, firehose_chunk_pos_u pos) {
		switch (event) {
		case FIREHOSE_EVENT_CLIENT_CONNECTED: {
			struct proc *p = proc_create(fc);
			firehose_client_set_context(fc, p);
			break;
		}
		case FIREHOSE_EVENT_IO_BUFFER_RECEIVED:
		case FIREHOSE_EVENT_MEM_BUFFER_RECEIVED:
			chunk_received(fc, event, c, pos);
			break;
		case FIREHOSE_EVENT_CLIENT_FINALIZE: {
			struct proc *p = firehose_client_set_context(fc, NULL);
			if (p) { pthread_mutex_lock(&logd_lock); proc_release(p); pthread_mutex_unlock(&logd_lock); }
			break;
		}
		default:
			break;
		}
	});
	dispatch_queue_t q = dispatch_queue_create("com.apple.logd.flush", NULL);
	dispatch_source_t timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, q);
	dispatch_source_set_timer(timer, dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC), NSEC_PER_SEC, NSEC_PER_SEC / 10);
	dispatch_source_set_event_handler(timer, ^{ pthread_mutex_lock(&logd_lock); store_flush(); pthread_mutex_unlock(&logd_lock); });
	dispatch_activate(timer);
	signal(SIGTERM, SIG_IGN);
	dispatch_source_t term = dispatch_source_create(DISPATCH_SOURCE_TYPE_SIGNAL, SIGTERM, 0, q);
	dispatch_source_set_event_handler(term, ^{ pthread_mutex_lock(&logd_lock); store_flush(); exit(0); });
	dispatch_activate(term);
	firehose_server_resume();
	admin_start();
	dispatch_main();
}
