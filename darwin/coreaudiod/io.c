/* IO contexts of coreaudiod: the memory shared with the client and the IO cycle.  The layout and the handshake are those of the Mac (CoreAudio/docs/HAL-PROTOCOL.md):
 *   page 0      the status of the engine: the clock, the three time stamps of the cycle (now, input, output) and the cycle counters
 *   page 1      the table of the buffers: the number of output streams and their sizes in bytes, then the same for the input streams
 *   page 2..    the buffers, each rounded up to pages (the page is 16 KiB)
 * Each cycle the server writes the time stamps and the counter and wakes the client; the client runs its IO procs into the buffer and says it is done.  The waking is by two semaphores or by messages,
 * whichever Start the client used.  BSD-2-Clause. */
#include "io.h"
#include "objects.h"
#include "oss.h"

#define PAGE 0x4000
#define OUTPUT_BYTES (BUFFER_FRAMES * CHANNELS * 4)
#define MEMORY_BYTES (3 * PAGE)
#define PERIOD_NS (BUFFER_FRAMES * 1000000000ul / RATE)		/* mach_absolute_time counts nanoseconds on pearOS */
#define TIMEOUT_NS 50000000ul
#define HEAD_START 3						/* periods */
#define LOST_CYCLES 500						/* a client that answers none of them is gone */
#define CONTEXTS 32

struct timestamp {		/* AudioTimeStamp */
	double sample;
	u64 host;
	double rate_scalar;
	u64 word_clock;
	u8 smpte[24];
	u32 flags, reserved;
};

struct status {
	double rate;			/* 0x00 */
	double samples_per_tick;	/* 0x08 */
	double rate_scalar;		/* 0x10 */
	u32 buffer_frames, pad0;	/* 0x18 */
	double sample0;			/* 0x20 */
	u64 host0;			/* 0x28 */
	u8 pad1[0x30];
	struct timestamp now, input, output;	/* 0x60, 0xa0, 0xe0 */
	u32 cycle;			/* 0x120: the server's count of this cycle */
	u32 client_cycle;		/* 0x124: written back by the client */
	u32 overload;			/* 0x128 */
	u32 stop;			/* 0x12c */
};

struct context {
	u32 id, control_port, wake, done;
	u32 client_port, server_port;	/* the message mode: the client asks for each cycle with a message */
	int messages;
	u64 memory;			/* the memory, its entry and the server port stay with the slot */
	u32 entry;
	volatile int running;
	pthread_t thread;
};

static struct context contexts[CONTEXTS];
static u32 next_context = OBJ_IOCONTEXT;

void io_init(u32 port_set) { (void)port_set; }
int io_message(u32 *msg) { (void)msg; return (0); }

static struct context *
find(u32 id)
{
	int i;

	for (i = 0; i < CONTEXTS; i++)
		if (contexts[i].id == id)
			return (&contexts[i]);
	return (0);
}

static int
dead(u32 port)
{
	u32 type = 0;

	return (port && (mach_port_type(mach_task_self_, port, &type) != 0 || (type & 0x100000)));	/* MACH_PORT_TYPE_DEAD_NAME */
}

/* stop the IO and give back what the client gave */
static void
release(struct context *c)
{
	io_stop(c->id);
	if (c->control_port)
		mach_port_deallocate(mach_task_self_, c->control_port);
	if (c->client_port)
		mach_port_deallocate(mach_task_self_, c->client_port);
	if (c->wake)
		mach_port_deallocate(mach_task_self_, c->wake);
	if (c->done)
		mach_port_deallocate(mach_task_self_, c->done);
	c->control_port = c->client_port = c->wake = c->done = c->id = 0;
}

int
io_context_create(u32 *id)
{
	struct context *c;
	int i;

	for (i = 0; i < CONTEXTS; i++)		/* the contexts of clients that exited without destroying them */
		if (contexts[i].id && dead(contexts[i].control_port))
			release(&contexts[i]);
	if (!(c = find(0)))
		return (FOURCC('n', 'o', 'p', 'e'));
	c->id = *id = next_context++;
	return (0);
}

void
io_context_destroy(u32 id)
{
	struct context *c = find(id);

	if (c && id)
		release(c);
}

void
io_set_control_port(u32 id, u32 port)
{
	struct context *c = find(id);

	if (c && id)
		c->control_port = port;
}

static void
stamp(struct timestamp *t, double sample, u64 host)
{
	memset(t, 0, sizeof(*t));
	t->sample = sample;
	t->host = host;
	t->rate_scalar = 1.0;
	t->flags = 1 | 2 | 4;		/* sample time, host time, rate scalar */
}

struct message { u32 bits, size, remote, local, voucher, id, trailer[16]; };

/* the status page of cycle n (1, 2, ...), due at host time `deadline` */
static void
publish(struct context *c, u64 n, u64 deadline)
{
	volatile struct status *s = (void *)c->memory;
	double sample = (double)((n - 1) * BUFFER_FRAMES);

	memset((void *)(c->memory + 2 * PAGE), 0, OUTPUT_BYTES);	/* a cycle the client misses is silence */
	s->rate = RATE;
	s->samples_per_tick = RATE / 1e9;
	s->rate_scalar = 1.0;
	s->buffer_frames = BUFFER_FRAMES;
	s->sample0 = sample;
	s->host0 = deadline;
	stamp((struct timestamp *)&s->now, sample, mach_absolute_time());
	stamp((struct timestamp *)&s->input, sample - BUFFER_FRAMES, deadline - PERIOD_NS);
	stamp((struct timestamp *)&s->output, sample + BUFFER_FRAMES, deadline + PERIOD_NS);
	s->cycle = (u32)n;
	__sync_synchronize();
}

static void
play(struct context *c, int fd, u64 n)
{
	float *out = (float *)(c->memory + 2 * PAGE);

	if (log_requests && n <= 4)
		logf_("coreaudiod: cycle %lu: second sample %d\n", n, (int)(out[1 * CHANNELS] * 32767));
	if (fd >= 0)
		oss_write_float(fd, out, BUFFER_FRAMES, CHANNELS);
}

/* The semaphore mode: we signal, the client runs its IO procs and signals back. */
static u64
run_semaphores(struct context *c, int fd)
{
	u64 deadline = mach_absolute_time(), n = 0;
	int lost = 0;

	while (c->running && lost <= LOST_CYCLES) {
		n++;
		while (semaphore_timedwait(c->done, 0) == 0)	/* signals left over from before this cycle */
			;
		publish(c, n, deadline);
		semaphore_signal(c->wake);
		lost = semaphore_timedwait(c->done, TIMEOUT_NS << 32) == 0 ? 0 : lost + 1;
		play(c, fd, n);
		deadline += PERIOD_NS;
		mach_wait_until(deadline);
	}
	((volatile struct status *)c->memory)->stop = 1;
	__sync_synchronize();
	semaphore_signal(c->wake);
	return (n);
}

/* The message mode: the client sends a message with the number of the last cycle it did and waits for the answer, whose id is the next one; the answer is held until the cycle is due. */
static u64
run_messages(struct context *c, int fd)
{
	u64 deadline = mach_absolute_time(), n = 0;
	int lost = 0;

	while (c->running && lost <= LOST_CYCLES) {
		struct message m;
		int kr = mach_msg(&m, 2 | 0x100 /* receive, with a timeout */, 0, sizeof(m), c->server_port, 50, 0);

		if (log_requests && (n < 4 && (!kr || lost % 40 == 0)))
			logf_("coreaudiod: receive 0x%x bits 0x%x size %u id %u\n", kr, kr ? 0 : m.bits, kr ? 0 : m.size, kr ? 0 : m.id);
		if (kr) {
			lost++;
			continue;
		}
		lost = 0;
		if (m.id)
			play(c, fd, n);		/* the buffer of the cycle the client has just done */
		mach_wait_until(deadline);
		n = (u64)m.id + 1;
		publish(c, n, deadline);
		deadline += PERIOD_NS;
		if (deadline + PERIOD_NS < mach_absolute_time())	/* a client that fell behind: from now */
			deadline = mach_absolute_time();
		m.bits = 19;		/* copy the send right */
		m.size = 0x18;
		m.remote = c->client_port;
		m.local = m.voucher = 0;
		m.id = (u32)n;
		mach_msg(&m, 1 | 0x10 /* send, with a timeout */, 0x18, 0, 0, 100, 0);
	}
	return (n);
}

static void *
cycle_thread(void *arg)
{
	struct context *c = arg;
	static float silence[BUFFER_FRAMES * CHANNELS];
	u64 start = mach_absolute_time(), n;
	int fd = oss_open_output(RATE, CHANNELS);

	if (fd < 0)
		logf_("coreaudiod: cannot open the output device\n");
	else
		for (n = 0; n < HEAD_START; n++)		/* silence ahead of the first cycle: a late cycle does not leave the card without data */
			oss_write_float(fd, silence, BUFFER_FRAMES, CHANNELS);
	n = c->messages ? run_messages(c, fd) : run_semaphores(c, fd);
	if (log_requests)
		logf_("coreaudiod: context %u: %lu cycles in %lu ms\n", c->id, n, (mach_absolute_time() - start) / 1000000);
	if (fd >= 0)
		close(fd);
	return (0);
}

int
io_start(u32 id, u32 client_port, u32 wake_sem, u32 done_sem, u32 *server_port, u32 *memory, u32 *size)
{
	struct context *c = find(id);
	u64 length = MEMORY_BYTES;
	u32 *table;
	int kr;

	if (!c || !id)
		return (FOURCC('!', 'o', 'b', 'j'));
	io_stop(id);
	c->messages = !wake_sem;
	c->client_port = client_port;
	c->wake = wake_sem;
	c->done = done_sem;
	if (!c->memory) {
		if (vm_allocate(mach_task_self_, &c->memory, MEMORY_BYTES, 1))
			return (FOURCC('!', 'm', 'e', 'm'));
	}
	memset((void *)c->memory, 0, MEMORY_BYTES);
	table = (u32 *)(c->memory + PAGE);
	table[0] = 1;			/* one output buffer */
	table[1] = OUTPUT_BYTES;
	table[2] = 0;			/* no input buffer */
	if (!c->entry) {
		kr = mach_make_memory_entry_64(mach_task_self_, &length, c->memory, 3 /* read, write */, &c->entry, 0);
		if (kr) {
			logf_("coreaudiod: memory entry: 0x%x\n", kr);
			return (FOURCC('!', 'm', 'e', 'm'));
		}
	}
	if (!c->server_port) {
		mach_port_allocate(mach_task_self_, 1, &c->server_port);
		mach_port_insert_right(mach_task_self_, c->server_port, c->server_port, 20);
	}
	c->running = 1;
	if (pthread_create(&c->thread, 0, cycle_thread, c))
		return (FOURCC('n', 'o', 'p', 'e'));
	*server_port = c->server_port;
	*memory = c->entry;
	*size = MEMORY_BYTES;
	return (0);
}

int
io_stop(u32 id)
{
	struct context *c = find(id);

	if (c && id && c->running) {
		c->running = 0;
		pthread_join(c->thread, 0);
	}
	return (0);
}
