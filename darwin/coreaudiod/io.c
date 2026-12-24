/* IO contexts of coreaudiod: the memory shared with the client and the IO cycle.  The layout and the handshake are those of the Mac (CoreAudio/docs/HAL-PROTOCOL.md):
 *   page 0      the status of the engine: the clock, the three time stamps of the cycle (now, input, output) and the cycle counters
 *   page 1      the table of the buffers: the number of output streams and their sizes in bytes, then the same for the input streams
 *   page 2..    the buffers (the page is 16 KiB)
 * Each cycle the server writes the time stamps and the counter and wakes the client; the client runs its IO procs on the buffer and says it is done.  The waking is by two semaphores or by messages,
 * whichever Start the client used.
 *
 * One engine thread for each device that does IO, real-time, serving all its contexts.  Each context has a ring of its own between the engine's period and the client's buffer size: playing, the ring
 * takes each buffer the client delivers and the engine mixes a period out of every ring, so programs with different buffer sizes play together and a late one leaves a hole only in its own sound;
 * recording, the engine puts each period it read into every ring and the client gets a buffer when there is one.  The card's queue paces the engine.  BSD-2-Clause. */
#include "io.h"
#include "mic.h"
#include "objects.h"
#include "oss.h"

#define PAGE 0x4000
#define MEMORY_BYTES (4 * PAGE)		/* status, table, two pages of buffers: MAX_FRAMES of two channels of floats */
#define RING (3 * MAX_FRAMES)
#define QUEUE 1536			/* frames kept ahead of the card */
#define MAX_PERIOD 512
#define LOST_CYCLES 1000		/* a client that gives nothing for this many periods is gone */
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
	u64 memory;			/* the memory, its entry, the server port and the ring stay with the slot */
	u32 entry;
	float *ring;
	int device;
	u32 frames;			/* the buffer size asked for */
	/* the state of the IO, under `lock` */
	int active;			/* started */
	u32 size;			/* the buffer size of this run */
	int asked;			/* messages: the client waits for the next cycle */
	int waiting;			/* woken, not done yet */
	u32 cycle;			/* the last cycle given to the client */
	double sample;			/* the sample time of its next cycle */
	u32 head, level;		/* the ring, in frames */
	int lost;
	u64 woken;			/* host time of the last wake */
	int mic, mic_run;		/* recording: TCC allowed the client (mic.c); the number of the question */
};

static struct context contexts[CONTEXTS];
static u32 next_context = OBJ_IOCONTEXT;
static pthread_mutex_t lock;
static int engine_running[MAX_DEVICES];

void io_init(void) { pthread_mutex_init(&lock, 0); }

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
io_context_create(int device, u32 *id)
{
	struct context *c;
	int i;

	if (device < 0 || !devices[device].used)
		return (FOURCC('!', 'd', 'e', 'v'));
	for (i = 0; i < CONTEXTS; i++)		/* the contexts of clients that exited without destroying them */
		if (contexts[i].id && dead(contexts[i].control_port))
			release(&contexts[i]);
	if (!(c = find(0)))
		return (FOURCC('n', 'o', 'p', 'e'));
	c->device = device;
	c->frames = devices[device].frames;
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

int io_device(u32 id) { struct context *c = find(id); return (c && id ? c->device : -1); }
u32 io_frames(u32 id) { struct context *c = find(id); return (c && id ? c->frames : DEFAULT_FRAMES); }
void io_set_frames(u32 id, u32 frames) { struct context *c = find(id); if (c && id) c->frames = frames; }

static void
stamp(struct timestamp *t, double sample, u64 host)
{
	memset(t, 0, sizeof(*t));
	t->sample = sample;
	t->host = host;
	t->rate_scalar = 1.0;
	t->flags = 1 | 2 | 4;		/* sample time, host time, rate scalar */
}

/* the status page of the client's next cycle */
static void
publish(struct context *c, u32 rate)
{
	volatile struct status *s = (void *)c->memory;
	u64 host = mach_absolute_time(), ahead = QUEUE * 1000000000ul / rate, back = c->size * 1000000000ul / rate;	/* the host clock counts nanoseconds */
	double sample = c->sample;

	s->rate = rate;
	s->samples_per_tick = rate / 1e9;
	s->rate_scalar = 1.0;
	s->buffer_frames = c->size;
	s->sample0 = sample;
	s->host0 = host;
	stamp((struct timestamp *)&s->now, sample, host);
	stamp((struct timestamp *)&s->input, sample - c->size, host - back);
	stamp((struct timestamp *)&s->output, sample + QUEUE, host + ahead);
	s->cycle = c->cycle;
	__sync_synchronize();
	c->sample += c->size;
}

struct message { u32 bits, size, remote, local, voucher, id, trailer[16]; };

static void
wake(struct context *c, u32 rate)
{
	if (c->messages) {
		struct message m;

		if (!c->asked)
			return;
		c->asked = 0;
		publish(c, rate);	/* c->cycle: the request's number + 1 */
		memset(&m, 0, sizeof(m));
		m.bits = 19;		/* copy the send right */
		m.size = 0x18;
		m.remote = c->client_port;
		m.id = c->cycle;
		mach_msg(&m, 1 | 0x10 /* send, with a timeout */, 0x18, 0, 0, 0, 0);
	} else {
		c->cycle++;
		publish(c, rate);
		semaphore_signal(c->wake);
	}
	c->waiting = 1;
	c->woken = mach_absolute_time();
}

/* has the client said something: 1 when it has just done the cycle it was woken for */
static int
poll_client(struct context *c)
{
	volatile struct status *s = (void *)c->memory;
	int done = 0;

	if (c->messages) {
		struct message m;

		if (c->asked || mach_msg(&m, 2 | 0x100 /* receive, with a timeout */, 0, sizeof(m), c->server_port, 0, 0))
			return (0);
		c->asked = 1;
		c->cycle = m.id + 1;
		done = c->waiting && m.id;
		c->waiting = 0;
	} else if (c->waiting) {
		/* done counts when the client has taken this cycle.  Its IO thread zeroes the counters of the page when it starts, so a first cycle given too early is lost: a signal that comes with our
		 * number gone (or, for a client that skipped the cycle, a signal after two buffers' time) wakes it again with the next number, which it takes */
		while (semaphore_timedwait(c->done, 0) == 0) {
			if (s->client_cycle == c->cycle) {
				done = 1;
				c->waiting = 0;
				break;
			}
			if (s->cycle != c->cycle || mach_absolute_time() - c->woken > 2 * c->size * 1000000000ul / 48000) {
				c->waiting = 0;
				break;
			}
		}
	}
	return (done);
}

/* ---- the ring ---- */
static void
ring_put(struct context *c, const float *frames, u32 n)
{
	u32 i, at;

	if (c->level + n > RING) {		/* a client that does not take what was recorded: the oldest goes */
		u32 drop = c->level + n - RING;

		c->head = (c->head + drop) % RING;
		c->level -= drop;
	}
	at = (c->head + c->level) % RING;
	for (i = 0; i < n; i++, at = (at + 1) % RING) {
		c->ring[at * 2] = frames[i * 2];
		c->ring[at * 2 + 1] = frames[i * 2 + 1];
	}
	c->level += n;
}

/* take up to n frames, adding them to `out` (mix) or copying them; returns how many there were */
static u32
ring_take(struct context *c, float *out, u32 n, int mix)
{
	u32 i, have = c->level < n ? c->level : n;

	for (i = 0; i < have; i++, c->head = (c->head + 1) % RING) {
		out[i * 2] = (mix ? out[i * 2] : 0.0f) + c->ring[c->head * 2];
		out[i * 2 + 1] = (mix ? out[i * 2 + 1] : 0.0f) + c->ring[c->head * 2 + 1];
	}
	c->level -= have;
	return (have);
}

/* the IO thread of an engine is a real-time thread, as coreaudiod's is (THREAD_TIME_CONSTRAINT_POLICY; the times are in ticks of the host clock: nanoseconds) */
static void
realtime(void)
{
	u32 policy[4] = { 10000000, 1000000, 5000000, 1 };	/* period, computation, constraint, preemptible */

	thread_policy_set(pthread_mach_thread_np(pthread_self()), 2, policy, 4);
}

/* the period of the engine: the smallest buffer of its clients, and no more than MAX_PERIOD */
static u32
period(int device)
{
	u32 p = MAX_PERIOD;
	int i;

	for (i = 0; i < CONTEXTS; i++)
		if (contexts[i].active && contexts[i].device == device && contexts[i].size < p)
			p = contexts[i].size;
	return (p);
}

/* a client is woken while its ring still has this much: the time it has to fill the next buffer.  At least 512 frames for small buffers, a quarter of a large one */
static u32
lead(const struct context *c)
{
	return (c->size < 2048 ? 512 : c->size / 4);
}

static void
lost_one(struct context *c)
{
	if (++c->lost % 50 == 0 && (dead(c->control_port) || dead(c->client_port)))	/* it exited */
		c->active = 0;
	else if (c->lost > LOST_CYCLES) {
		logf_("coreaudiod: the client of context %u stopped answering\n", c->id);
		c->active = 0;
	}
}

static void *
engine(void *arg)
{
	int device = (int)(u64)arg, input = devices[device].input, fd = -1, primed = 0, any = 0, i;
	u32 rate = 0, p = MAX_PERIOD;
	float mix[MAX_PERIOD * CHANNELS];
	static const float silence[MAX_PERIOD * CHANNELS];
	u64 start = mach_absolute_time(), clock = 0, written = 0, periods = 0, late = 0;

	realtime();
	for (;;) {
		int active = 0, queued;

		if (rate != devices[device].rate) {	/* the start, and a change of the sample rate */
			if (fd >= 0)
				close(fd);
			rate = devices[device].rate;
			fd = oss_open(devices[device].unit, input, rate, CHANNELS);
			if (fd < 0)
				logf_("coreaudiod: cannot open the %s of pcm%d\n", input ? "input" : "output", devices[device].unit);
			primed = 0;
			clock = 0;
		}

		pthread_mutex_lock(&lock);
		p = period(device);
		for (i = 0; i < CONTEXTS; i++) {
			struct context *c = &contexts[i];

			if (!c->active || c->device != device)
				continue;
			active++;
			if (poll_client(c)) {
				c->lost = 0;
				if (!input) {
					ring_put(c, (const float *)(c->memory + 2 * PAGE), c->size);
					any = 1;
				}
			}
			if (!input && !c->waiting && c->level <= lead(c)) {
				if (!c->messages || c->asked)
					memset((void *)(c->memory + 2 * PAGE), 0, c->size * CHANNELS * 4);	/* what the client leaves alone is silence */
				wake(c, rate);
			}
		}
		if (!active) {
			engine_running[device] = 0;
			pthread_mutex_unlock(&lock);
			break;
		}
		pthread_mutex_unlock(&lock);

		if (input) {
			if (fd < 0 || oss_queued_frames(fd) < 0) {	/* no card to set the pace */
				clock = clock ? clock + p * 1000000000ul / rate : mach_absolute_time();
				mach_wait_until(clock);
			}
			if (fd < 0 || !oss_read_float(fd, mix, p, CHANNELS))
				memset(mix, 0, sizeof(mix));
			periods++;
			pthread_mutex_lock(&lock);
			for (i = 0; i < CONTEXTS; i++) {
				struct context *c = &contexts[i];

				if (!c->active || c->device != device)
					continue;
				ring_put(c, __atomic_load_n(&c->mic, __ATOMIC_ACQUIRE) ? mix : silence, p);	/* without the permission the client records silence */
				if (poll_client(c))
					c->lost = 0;
				if (!c->waiting && c->level >= c->size && (!c->messages || c->asked)) {
					ring_take(c, (float *)(c->memory + 2 * PAGE), c->size, 0);
					wake(c, rate);
				} else if (c->level >= c->size) {
					late++;
					lost_one(c);
				}
			}
			pthread_mutex_unlock(&lock);
			continue;
		}

		/* playing: nothing goes to the card before the first buffer (or 200 ms) */
		if (!primed && !any && mach_absolute_time() - start < 200000000ul) {
			mach_wait_until(mach_absolute_time() + 500000);
			continue;
		}
		queued = fd >= 0 ? oss_queued_frames(fd) : -1;
		if (queued < 0) {		/* no card: the clock says what would still be queued */
			u64 now = mach_absolute_time();

			if (!primed)
				clock = now, written = 0;
			queued = (int)((long)written - (long)((now - clock) * rate / 1000000000ul));
			if (queued < 0)
				queued = 0;
		}
		if (!primed) {		/* silence ahead of the first buffer: the card does not run out while a client is late */
			memset(mix, 0, sizeof(mix));
			for (i = 0; i < QUEUE / MAX_PERIOD; i++) {
				if (fd >= 0)
					oss_write_float(fd, mix, MAX_PERIOD, CHANNELS);
				written += MAX_PERIOD;
			}
			primed = 1;
			queued = QUEUE;
		}
		if (queued > QUEUE) {
			mach_wait_until(mach_absolute_time() + 500000);
			continue;
		}
		memset(mix, 0, sizeof(mix));
		pthread_mutex_lock(&lock);
		for (i = 0; i < CONTEXTS; i++) {
			struct context *c = &contexts[i];

			if (!c->active || c->device != device)
				continue;
			if (ring_take(c, mix, p, 1) < p) {
				late++;
				lost_one(c);
			}
		}
		pthread_mutex_unlock(&lock);
		if (devices[device].mute)
			memset(mix, 0, sizeof(mix));	/* also where the mixer has no mute */
		if (fd >= 0)
			oss_write_float(fd, mix, p, CHANNELS);
		written += p;
		periods++;
	}
	if (log_requests)
		logf_("coreaudiod: the engine of pcm%d %s stops: %lu periods in %lu ms, %lu late\n", devices[device].unit, input ? "input" : "output", periods, (mach_absolute_time() - start) / 1000000, late);
	if (fd >= 0) {
		if (!input) {		/* the card's ring ends in silence: it is not heard again when the device is next opened */
			memset(mix, 0, sizeof(mix));
			for (i = 0; i < 4; i++)
				oss_write_float(fd, mix, MAX_PERIOD, CHANNELS);
		}
		close(fd);
	}
	device_set_running(device, 0);
	return (0);
}

int
io_start(u32 id, const unsigned int token[8], u32 client_port, u32 wake_sem, u32 done_sem, u32 *server_port, u32 *memory, u32 *size)
{
	struct context *c = find(id);
	u64 length = MEMORY_BYTES, ring = 0;
	u32 *table;
	int kr, device, start_engine;

	if (!c || !id || !devices[c->device].used)
		return (FOURCC('!', 'o', 'b', 'j'));
	device = c->device;
	io_stop(id);
	pthread_mutex_lock(&lock);
	c->messages = !wake_sem;
	c->asked = c->waiting = c->lost = 0;
	c->cycle = 0;
	c->sample = 0;
	c->head = c->level = 0;
	c->size = c->frames;
	c->client_port = client_port;
	c->wake = wake_sem;
	c->done = done_sem;
	if ((!c->memory && vm_allocate(mach_task_self_, &c->memory, MEMORY_BYTES, 1)) || (!c->ring && vm_allocate(mach_task_self_, &ring, RING * CHANNELS * 4, 1))) {
		pthread_mutex_unlock(&lock);
		return (FOURCC('!', 'm', 'e', 'm'));
	}
	if (ring)
		c->ring = (float *)ring;
	memset((void *)c->memory, 0, MEMORY_BYTES);
	{	/* the client reads the buffer size from the status page as soon as it has mapped it: before the first cycle */
		volatile struct status *st = (void *)c->memory;

		st->rate = devices[device].rate;
		st->samples_per_tick = devices[device].rate / 1e9;
		st->rate_scalar = 1.0;
		st->buffer_frames = c->size;
	}
	table = (u32 *)(c->memory + PAGE);
	if (!devices[device].input) {
		table[0] = 1;			/* one output buffer */
		table[1] = c->size * CHANNELS * 4;
		table[2] = 0;			/* no input buffer */
	} else {
		table[0] = 0;
		table[1] = 1;
		table[2] = c->size * CHANNELS * 4;
	}
	if (!c->entry && (kr = mach_make_memory_entry_64(mach_task_self_, &length, c->memory, 3 /* read, write */, &c->entry, 0)) != 0) {
		logf_("coreaudiod: memory entry: 0x%x\n", kr);
		pthread_mutex_unlock(&lock);
		return (FOURCC('!', 'm', 'e', 'm'));
	}
	if (!c->server_port) {
		mach_port_allocate(mach_task_self_, 1, &c->server_port);
		mach_port_insert_right(mach_task_self_, c->server_port, c->server_port, 20);
	}
	if (devices[device].input)
		mic_ask(token, &c->mic, &c->mic_run);
	c->active = 1;
	*server_port = c->server_port;
	*memory = c->entry;
	*size = MEMORY_BYTES;
	start_engine = !engine_running[device];
	if (start_engine) {
		pthread_t t;

		if (pthread_create(&t, 0, engine, (void *)(u64)device)) {
			c->active = 0;
			pthread_mutex_unlock(&lock);
			return (FOURCC('n', 'o', 'p', 'e'));
		}
		pthread_detach(t);
		engine_running[device] = 1;
	}
	pthread_mutex_unlock(&lock);
	device_set_running(device, 1);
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
