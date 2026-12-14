/* IO contexts of coreaudiod: the memory shared with the client and the IO cycle.  The layout and the handshake are those of the Mac (CoreAudio/docs/HAL-PROTOCOL.md):
 *   page 0      the status of the engine: the clock, the three time stamps of the cycle (now, input, output) and the cycle counters
 *   page 1      the table of the buffers: the number of output streams and their sizes in bytes, then the same for the input streams
 *   page 2..    the buffers, each rounded up to pages (the page is 16 KiB)
 * Each cycle the server writes the time stamps and the counter and wakes the client; the client runs its IO procs into the buffer and says it is done.  The waking is by two semaphores or by messages,
 * whichever Start the client used.  One engine thread per device serves all the contexts and mixes them.  BSD-2-Clause. */
#include "io.h"
#include "objects.h"
#include "oss.h"

#define PAGE 0x4000
#define OUTPUT_BYTES (BUFFER_FRAMES * CHANNELS * 4)
#define MEMORY_BYTES (3 * PAGE)
#define PERIOD_NS (BUFFER_FRAMES * 1000000000ul / RATE)		/* mach_absolute_time counts nanoseconds on pearOS */
#define HEAD_START 3						/* periods of sound kept ahead of the card */
#define LOST_CYCLES 500						/* a client that gives nothing for this many cycles is gone */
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
	/* the state of the IO, under `lock` */
	int active;			/* started */
	int asked;			/* messages: the client waits for the next cycle */
	int waiting;			/* woken, not done yet */
	int ready;			/* done: the buffer is to be mixed */
	u32 cycle;			/* the last cycle given to the client */
	int lost;
};

static struct context contexts[CONTEXTS];
static u32 next_context = OBJ_IOCONTEXT;
static pthread_mutex_t lock;
static int engine_running;

void io_init(u32 port_set) { (void)port_set; pthread_mutex_init(&lock, 0); }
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

/*
 * The engine of the output device: one thread, as long as an IO context is started.  Each cycle it wakes every client that waits, gives them until the card runs low to run their IO procs, adds up the
 * buffers of those that did and writes the sum to the card.  The card's clock paces it (the write blocks while the card has enough), so a slow client leaves a hole in its own sound only, and nothing of a
 * buffer is lost: a late one goes into the next cycle.
 */
struct message { u32 bits, size, remote, local, voucher, id, trailer[16]; };

/* the status page of the client's next cycle */
static void
publish(struct context *c, double sample, u64 host)
{
	volatile struct status *s = (void *)c->memory;

	memset((void *)(c->memory + 2 * PAGE), 0, OUTPUT_BYTES);
	s->rate = RATE;
	s->samples_per_tick = RATE / 1e9;
	s->rate_scalar = 1.0;
	s->buffer_frames = BUFFER_FRAMES;
	s->sample0 = sample;
	s->host0 = host;
	stamp((struct timestamp *)&s->now, sample, host);
	stamp((struct timestamp *)&s->input, sample - BUFFER_FRAMES, host - PERIOD_NS);
	stamp((struct timestamp *)&s->output, sample + HEAD_START * BUFFER_FRAMES, host + HEAD_START * PERIOD_NS);
	s->cycle = c->cycle;
	__sync_synchronize();
}

static void
wake(struct context *c, double sample)
{
	if (c->messages) {
		struct message m;

		if (!c->asked)
			return;
		c->asked = 0;
		publish(c, sample, mach_absolute_time());	/* c->cycle: the request's number + 1 */
		memset(&m, 0, sizeof(m));
		m.bits = 19;		/* copy the send right */
		m.size = 0x18;
		m.remote = c->client_port;
		m.id = c->cycle;
		mach_msg(&m, 1 | 0x10 /* send, with a timeout */, 0x18, 0, 0, 0, 0);
	} else {
		c->cycle++;
		publish(c, sample, mach_absolute_time());
		semaphore_signal(c->wake);
	}
	c->waiting = 1;
}

/* has the client said something: done with its cycle (and, in the message mode, asking for the next one) */
static void
poll_client(struct context *c)
{
	volatile struct status *s = (void *)c->memory;

	if (c->messages) {
		struct message m;

		if (c->asked || mach_msg(&m, 2 | 0x100 /* receive, with a timeout */, 0, sizeof(m), c->server_port, 0, 0))
			return;
		c->asked = 1;
		c->cycle = m.id + 1;
		if (c->waiting && m.id)
			c->ready = 1;
		c->waiting = 0;
	} else if (c->waiting) {
		/* the client also signals before its first cycle: done counts only once it has taken this cycle */
		while (semaphore_timedwait(c->done, 0) == 0)
			if (s->client_cycle == c->cycle) {
				c->ready = 1;
				c->waiting = 0;
				break;
			}
	}
}

/* the IO thread of the engine is a real-time thread, as coreaudiod's is (THREAD_TIME_CONSTRAINT_POLICY; the times are in ticks of the host clock: nanoseconds) */
static void
realtime(void)
{
	u32 policy[4] = { PERIOD_NS, PERIOD_NS / 10, PERIOD_NS / 2, 1 };	/* period, computation, constraint, preemptible */

	thread_policy_set(pthread_mach_thread_np(pthread_self()), 2, policy, 4);
}

static void *
engine(void *arg)
{
	static float mix[BUFFER_FRAMES * CHANNELS], silence[BUFFER_FRAMES * CHANNELS];
	u64 start = mach_absolute_time(), deadline = start, n = 0, late = 0;
	int fd = oss_open_output(RATE, CHANNELS), primed = 0, i;

	(void)arg;
	realtime();
	if (fd < 0)
		logf_("coreaudiod: cannot open the output device\n");
	for (;;) {
		double sample = (double)(n * BUFFER_FRAMES);
		u64 give_up;
		int active = 0, queued;

		pthread_mutex_lock(&lock);
		for (i = 0; i < CONTEXTS; i++)
			if (contexts[i].active) {
				active++;
				poll_client(&contexts[i]);
				if (!contexts[i].waiting)
					wake(&contexts[i], sample);
			}
		if (!active) {
			engine_running = 0;
			pthread_mutex_unlock(&lock);
			break;
		}
		pthread_mutex_unlock(&lock);

		/* wait for the clients: until the card has one period left (without a card, until the next period is due); at the very start, for the first of them */
		give_up = mach_absolute_time() + (primed ? PERIOD_NS * HEAD_START : 200000000ul);
		for (;;) {
			int waiting = 0, ready = 0;

			pthread_mutex_lock(&lock);
			for (i = 0; i < CONTEXTS; i++)
				if (contexts[i].active) {
					poll_client(&contexts[i]);
					if (!primed && !contexts[i].waiting && !contexts[i].ready)
						wake(&contexts[i], sample);	/* the message mode: its first request came after the loop above */
					waiting += contexts[i].waiting || (!primed && !contexts[i].ready);
					ready += contexts[i].ready;
				}
			pthread_mutex_unlock(&lock);
			if (!waiting || (!primed && ready) || mach_absolute_time() >= give_up)
				break;
			if (primed && (queued = oss_queued_frames(fd)) >= 0 && queued <= BUFFER_FRAMES)
				break;
			mach_wait_until(mach_absolute_time() + 500000);
		}

		memset(mix, 0, sizeof(mix));
		pthread_mutex_lock(&lock);
		for (i = 0; i < CONTEXTS; i++) {
			struct context *c = &contexts[i];

			if (!c->active)
				continue;
			if (c->ready) {
				const float *out = (const float *)(c->memory + 2 * PAGE);
				u32 k;

				for (k = 0; k < BUFFER_FRAMES * CHANNELS; k++)
					mix[k] += out[k];
				c->ready = 0;
				c->lost = 0;
			} else {
				late++;
				if (++c->lost > LOST_CYCLES) {
					logf_("coreaudiod: the client of context %u stopped answering\n", c->id);
					c->active = 0;
				}
			}
		}
		pthread_mutex_unlock(&lock);

		if (fd >= 0) {
			if (!primed)
				for (i = 0; i < HEAD_START; i++)	/* silence ahead of the first buffer: the card does not run out while a client is late */
					oss_write_float(fd, silence, BUFFER_FRAMES, CHANNELS);
			oss_write_float(fd, mix, BUFFER_FRAMES, CHANNELS);	/* blocks while the card has enough */
		}
		if (!primed)
			deadline = mach_absolute_time();
		primed = 1;
		n++;
		if (fd < 0 || oss_queued_frames(fd) < 0) {	/* no card to set the pace */
			deadline += PERIOD_NS;
			mach_wait_until(deadline);
		}
	}
	if (log_requests)
		logf_("coreaudiod: the engine stops: %lu cycles in %lu ms, %lu late\n", n, (mach_absolute_time() - start) / 1000000, late);
	if (fd >= 0) {
		for (i = 0; i < HEAD_START + 1; i++)	/* the card's ring ends in silence: it is not heard again when the device is next opened */
			oss_write_float(fd, silence, BUFFER_FRAMES, CHANNELS);
		close(fd);
	}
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
	pthread_mutex_lock(&lock);
	c->messages = !wake_sem;
	c->asked = c->waiting = c->ready = c->lost = 0;
	c->cycle = 0;
	c->client_port = client_port;
	c->wake = wake_sem;
	c->done = done_sem;
	if (!c->memory && vm_allocate(mach_task_self_, &c->memory, MEMORY_BYTES, 1)) {
		pthread_mutex_unlock(&lock);
		return (FOURCC('!', 'm', 'e', 'm'));
	}
	memset((void *)c->memory, 0, MEMORY_BYTES);
	table = (u32 *)(c->memory + PAGE);
	table[0] = 1;			/* one output buffer */
	table[1] = OUTPUT_BYTES;
	table[2] = 0;			/* no input buffer */
	if (!c->entry && (kr = mach_make_memory_entry_64(mach_task_self_, &length, c->memory, 3 /* read, write */, &c->entry, 0)) != 0) {
		logf_("coreaudiod: memory entry: 0x%x\n", kr);
		pthread_mutex_unlock(&lock);
		return (FOURCC('!', 'm', 'e', 'm'));
	}
	if (!c->server_port) {
		mach_port_allocate(mach_task_self_, 1, &c->server_port);
		mach_port_insert_right(mach_task_self_, c->server_port, c->server_port, 20);
	}
	c->active = 1;
	*server_port = c->server_port;
	*memory = c->entry;
	*size = MEMORY_BYTES;
	if (!engine_running) {
		pthread_t t;

		if (pthread_create(&t, 0, engine, 0)) {
			c->active = 0;
			pthread_mutex_unlock(&lock);
			return (FOURCC('n', 'o', 'p', 'e'));
		}
		pthread_detach(t);
		engine_running = 1;
	}
	pthread_mutex_unlock(&lock);
	return (0);
}

int
io_stop(u32 id)
{
	struct context *c = find(id);

	if (c && id && c->active) {
		pthread_mutex_lock(&lock);
		c->active = 0;
		((volatile struct status *)c->memory)->stop = 1;
		__sync_synchronize();
		if (!c->messages)
			semaphore_signal(c->wake);
		pthread_mutex_unlock(&lock);
	}
	return (0);
}
