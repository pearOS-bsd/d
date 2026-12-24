/* coreaudiod: the microphone permission (mic.c).  BSD-2-Clause. */
#ifndef PEAR_COREAUDIOD_MIC_H
#define PEAR_COREAUDIOD_MIC_H
#include "mach.h"

void mic_ask(const unsigned int token[8], int *allowed, int *generation);
#endif
