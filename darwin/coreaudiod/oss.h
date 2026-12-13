/* The FreeBSD side of coreaudiod: sound(4) through the OSS API.  BSD-2-Clause. */
#ifndef PEAR_COREAUDIOD_OSS_H
#define PEAR_COREAUDIOD_OSS_H
#include "mach.h"

const char *oss_device_name(void);
float oss_volume(void);			/* 0..1 */
void oss_set_volume(float v);
int oss_mute(void);
void oss_set_mute(int on);
int oss_open_output(int rate, int channels);	/* the descriptor, or -1 */
int oss_queued_frames(int fd);		/* what the card has not played yet, -1: not a card */
void oss_write_float(int fd, const float *frames, u32 count, int channels);
#endif
