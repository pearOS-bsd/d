/* The FreeBSD side of coreaudiod: sound(4) through the OSS API.  BSD-2-Clause. */
#ifndef PEAR_COREAUDIOD_OSS_H
#define PEAR_COREAUDIOD_OSS_H
#include "mach.h"

struct oss_unit {
	int unit, play, record, is_default;
	char name[128];
};

int oss_units(struct oss_unit *u, int max);		/* the cards of /dev/sndstat */
float oss_volume(int unit, int input);			/* 0..1 */
void oss_set_volume(int unit, int input, float v);
int oss_mute(int unit, int input);
void oss_set_mute(int unit, int input, int on);
int oss_open(int unit, int input, u32 rate, int channels);	/* the descriptor (16 bit samples), or -1 */
int oss_queued_frames(int fd);		/* what the card has not played yet, -1: not a card */
void oss_write_float(int fd, const float *frames, u32 count, int channels);
int oss_read_float(int fd, float *frames, u32 count, int channels);	/* blocks until they are there; 0: nothing more (a file) */
#endif
