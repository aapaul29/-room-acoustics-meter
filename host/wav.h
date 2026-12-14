/** @file wav.h  Minimal reader for 16-bit mono PCM WAV files (host only). */
#ifndef WAV_H_
#define WAV_H_

#include <stdint.h>

/** Reads up to max samples into x. Returns the sample count, -1 on error.
 *  *fs receives the sample rate. */
int32_t wav_read(const char *path, int16_t *x, uint32_t max, uint32_t *fs);

#endif
