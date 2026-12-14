/* The FreeBSD side of coreaudiod: sound(4) through the OSS API (darwinator passes the BSD ioctls on).  For tests on a machine with no card: COREAUDIOD_DSP=FILE takes what is played,
 * COREAUDIOD_DSP_IN=FILE gives what is recorded (raw 16 bit stereo), COREAUDIOD_SNDSTAT=FILE names the cards.  BSD-2-Clause. */
#include "oss.h"

/* <sys/soundcard.h> of FreeBSD: the request numbers */
#define SNDCTL_DSP_SPEED	0xc0045002UL
#define SNDCTL_DSP_SETFMT	0xc0045005UL
#define SNDCTL_DSP_CHANNELS	0xc0045006UL
#define SNDCTL_DSP_SETFRAGMENT	0xc004500aUL
#define SNDCTL_DSP_GETODELAY	0x40045017UL
#define AFMT_S16_LE		0x00000010
#define MIXER_READ(c)		(0x40044d00UL + (c))
#define MIXER_WRITE(c)		(0xc0044d00UL + (c))
#define MIXER_VOLUME		0
#define MIXER_MIC		7
#define MIXER_RECLEV		11
#define MIXER_MUTE		28
#define MIXER_DEVMASK		0xfe

#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR 2
#define O_CREAT 0x200		/* the Mac's values */
#define O_TRUNC 0x400

/* "pcm0: <Intel HDA ...> (play/rec) default" */
int
oss_units(struct oss_unit *u, int max)
{
	static char buf[8192];
	const char *path = getenv("COREAUDIOD_SNDSTAT");
	int fd, n, i, line, count = 0;

	fd = open(path ? path : "/dev/sndstat", O_RDONLY);
	if (fd < 0)
		return (0);
	n = (int)read(fd, buf, sizeof(buf) - 1);
	close(fd);
	if (n <= 0)
		return (0);
	buf[n] = 0;
	for (line = 0, i = 0; i <= n && count < max; i++) {
		int j, k, unit = 0, open_at = -1, close_at = -1;

		if (i < n && buf[i] != '\n')
			continue;
		if (i - line > 4 && !memcmp(buf + line, "pcm", 3) && buf[line + 3] >= '0' && buf[line + 3] <= '9') {
			for (j = line + 3; buf[j] >= '0' && buf[j] <= '9'; j++)
				unit = unit * 10 + buf[j] - '0';
			for (j = line; j < i; j++) {
				if (buf[j] == '<' && open_at < 0)
					open_at = j;
				if (buf[j] == '>')
					close_at = j;
			}
			if (open_at >= 0 && close_at > open_at) {
				struct oss_unit *o = &u[count++];

				memset(o, 0, sizeof(*o));
				o->unit = unit;
				for (j = open_at + 1, k = 0; j < close_at && k < (int)sizeof(o->name) - 1; j++)
					o->name[k++] = buf[j];
				for (j = close_at; j + 4 <= i; j++) {
					if (!memcmp(buf + j, "play", 4))
						o->play = 1;
					if (!memcmp(buf + j, "rec", 3))
						o->record = 1;
					if (j + 7 <= i && !memcmp(buf + j, "default", 7))
						o->is_default = 1;
				}
			}
		}
		line = i + 1;
	}
	return (count);
}

static int
mixer_open(int unit, int flags)
{
	const char *p = getenv("COREAUDIOD_MIXER");
	char path[32];

	snprintf(path, sizeof(path), "/dev/mixer%d", unit);
	return (open(p ? p : path, flags));
}

/* the control of the mixer behind the volume of a device: "vol" for what is played, the record level (or the microphone) for what is recorded */
static int
control(int fd, int input)
{
	int mask = 0;

	if (!input)
		return (MIXER_VOLUME);
	ioctl(fd, MIXER_READ(MIXER_DEVMASK), &mask);
	return (mask & (1 << MIXER_RECLEV) ? MIXER_RECLEV : MIXER_MIC);
}

/* what a card without the control, or a file, keeps */
static float soft_volume[2][16] = { { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 }, { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 } };
static int soft_mute[2][16];

float
oss_volume(int unit, int input)
{
	int fd = mixer_open(unit, O_RDONLY), v = 0, ok = 0;

	if (fd >= 0) {
		ok = ioctl(fd, MIXER_READ(control(fd, input)), &v) == 0;
		close(fd);
	}
	return (ok ? (float)(v & 0x7f) / 100.0f : soft_volume[input & 1][unit & 15]);
}

void
oss_set_volume(int unit, int input, float v)
{
	int fd = mixer_open(unit, O_RDWR), x;

	v = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
	soft_volume[input & 1][unit & 15] = v;
	if (fd < 0)
		return;
	x = (int)(v * 100.0f + 0.5f);
	x |= x << 8;
	ioctl(fd, MIXER_WRITE(control(fd, input)), &x);
	close(fd);
}

int
oss_mute(int unit, int input)
{
	int fd = mixer_open(unit, O_RDONLY), mask = 0, c, ok = 0;

	if (fd >= 0) {
		c = control(fd, input);
		ok = ioctl(fd, MIXER_READ(MIXER_MUTE), &mask) == 0;
		close(fd);
		if (ok)
			return ((mask >> c) & 1);
	}
	return (soft_mute[input & 1][unit & 15]);
}

void
oss_set_mute(int unit, int input, int on)
{
	int fd = mixer_open(unit, O_RDWR), mask = 0, c;

	soft_mute[input & 1][unit & 15] = on;
	if (fd < 0)
		return;
	c = control(fd, input);
	if (ioctl(fd, MIXER_READ(MIXER_MUTE), &mask) == 0) {
		mask = on ? mask | (1 << c) : mask & ~(1 << c);
		ioctl(fd, MIXER_WRITE(MIXER_MUTE), &mask);
	}
	close(fd);
}

int
oss_open(int unit, int input, u32 rate, int channels)
{
	const char *p = getenv(input ? "COREAUDIOD_DSP_IN" : "COREAUDIOD_DSP");
	int fd, fmt = AFMT_S16_LE, ch = channels, r = (int)rate, frag = (16 << 16) | 10;	/* sixteen fragments of 1024 bytes: 4096 frames, of which the engine keeps a part filled */
	char path[32];

	snprintf(path, sizeof(path), "/dev/dsp%d", unit);
	fd = p ? open(p, input ? O_RDONLY : O_WRONLY | O_CREAT | O_TRUNC, 0644) : open(path, input ? O_RDONLY : O_WRONLY);
	if (fd < 0)
		return (-1);
	ioctl(fd, SNDCTL_DSP_SETFRAGMENT, &frag);	/* a file answers ENOTTY to all four: fine */
	ioctl(fd, SNDCTL_DSP_SETFMT, &fmt);
	ioctl(fd, SNDCTL_DSP_CHANNELS, &ch);
	ioctl(fd, SNDCTL_DSP_SPEED, &r);
	return (fd);
}

int
oss_queued_frames(int fd)
{
	int bytes = 0;

	if (fd < 0 || ioctl(fd, SNDCTL_DSP_GETODELAY, &bytes) != 0)
		return (-1);
	return (bytes / 4);	/* two channels of 16 bits */
}

void
oss_write_float(int fd, const float *frames, u32 count, int channels)
{
	short out[2048];
	u32 i, n = count * (u32)channels;

	while (n) {
		u32 m = n > 2048 ? 2048 : n;

		for (i = 0; i < m; i++) {
			float s = frames[i];

			s = s > 1.0f ? 1.0f : s < -1.0f ? -1.0f : s;
			out[i] = (short)(s * 32767.0f);
		}
		write(fd, out, m * 2);
		frames += m;
		n -= m;
	}
}

int
oss_read_float(int fd, float *frames, u32 count, int channels)
{
	short in[2048];
	u32 i, n = count * (u32)channels, done = 0;

	while (done < n) {
		u32 m = n - done > 2048 ? 2048 : n - done;
		long got = read(fd, in, m * 2);

		if (got <= 1)
			break;
		for (i = 0; i < (u32)got / 2; i++)
			frames[done + i] = (float)in[i] / 32768.0f;
		done += (u32)got / 2;
	}
	for (i = done; i < n; i++)
		frames[i] = 0.0f;
	return (done != 0);
}
