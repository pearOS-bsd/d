/* The FreeBSD side of coreaudiod: sound(4) through the OSS API (darwinator passes the BSD ioctls on).  COREAUDIOD_DSP and COREAUDIOD_MIXER name other devices (tests: a plain file takes the PCM
 * on a machine with no sound card).  BSD-2-Clause. */
#include "oss.h"

/* <sys/soundcard.h> of FreeBSD: the request numbers */
#define SNDCTL_DSP_SPEED	0xc0045002UL
#define SNDCTL_DSP_SETFMT	0xc0045005UL
#define SNDCTL_DSP_CHANNELS	0xc0045006UL
#define SNDCTL_DSP_SETFRAGMENT	0xc004500aUL
#define SNDCTL_DSP_GETODELAY	0x40045017UL
#define AFMT_S16_LE		0x00000010
#define MIXER_READ_VOLUME	0x40044d00UL
#define MIXER_WRITE_VOLUME	0xc0044d00UL

#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR 2
#define O_CREAT 0x200		/* the Mac's values */
#define O_TRUNC 0x400

static float volume = -1.0f;
static int muted;

static const char *
mixer_path(void)
{
	const char *p = getenv("COREAUDIOD_MIXER");

	return (p ? p : "/dev/mixer");
}

/* The description of the default unit in /dev/sndstat: "pcm0: <Intel HDA ...> (play/rec) default" (the first one when none is marked). */
const char *
oss_device_name(void)
{
	static char name[128];
	static char buf[4096];
	int fd, n, i, j, line, open_at = -1, close_at, first = -1, pick = -1;

	if (name[0])
		return (name);
	snprintf(name, sizeof(name), "Speakers");
	fd = open("/dev/sndstat", O_RDONLY);
	if (fd < 0)
		return (name);
	n = (int)read(fd, buf, sizeof(buf) - 1);
	close(fd);
	if (n <= 0)
		return (name);
	buf[n] = 0;
	for (line = 0, i = 0; i <= n; i++) {
		if (i < n && buf[i] == '<' && open_at < 0)
			open_at = i;
		if (i < n && buf[i] != '\n')
			continue;
		if (open_at >= line) {
			if (first < 0)
				first = open_at;
			for (j = open_at; j + 9 <= i; j++)
				if (!memcmp(buf + j, ") default", 9))
					pick = open_at;
		}
		line = i + 1;
		open_at = -1;
	}
	if (pick < 0)
		pick = first;
	if (pick >= 0) {
		for (j = 0, close_at = pick + 1; close_at < n && buf[close_at] != '>' && j < (int)sizeof(name) - 1; close_at++)
			name[j++] = buf[close_at];
		name[j] = 0;
	}
	return (name);
}

float
oss_volume(void)
{
	int fd, v = 0;

	if (volume >= 0.0f)
		return (volume);
	volume = 1.0f;
	fd = open(mixer_path(), O_RDONLY);
	if (fd >= 0) {
		if (ioctl(fd, MIXER_READ_VOLUME, &v) == 0)
			volume = (float)(v & 0x7f) / 100.0f;
		close(fd);
	}
	return (volume);
}

static void
mixer_apply(float v)
{
	int fd = open(mixer_path(), O_RDWR), x = (int)(v * 100.0f + 0.5f);

	if (fd < 0)
		return;
	x |= x << 8;
	ioctl(fd, MIXER_WRITE_VOLUME, &x);
	close(fd);
}

void
oss_set_volume(float v)
{
	volume = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
	mixer_apply(volume);
}

int
oss_mute(void)
{
	return (muted);
}

void
oss_set_mute(int on)
{
	muted = on;	/* the samples are zeroed on the way out: the mixer keeps the volume */
}

int
oss_open_output(int rate, int channels)
{
	const char *p = getenv("COREAUDIOD_DSP");
	int fd, fmt = AFMT_S16_LE, ch = channels, r = rate, frag = (4 << 16) | 11;	/* four fragments of 2048 bytes: four periods */

	fd = open(p ? p : "/dev/dsp", O_WRONLY | O_CREAT | O_TRUNC, 0644);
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
	static short out[8192];
	u32 i, n = count * (u32)channels;

	while (n) {
		u32 m = n > 8192 ? 8192 : n;

		for (i = 0; i < m; i++) {
			float s = muted ? 0.0f : frames[i];

			s = s > 1.0f ? 1.0f : s < -1.0f ? -1.0f : s;
			out[i] = (short)(s * 32767.0f);
		}
		write(fd, out, m * 2);
		frames += m;
		n -= m;
	}
}
