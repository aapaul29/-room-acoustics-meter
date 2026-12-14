/**
 * @file rt60.h
 * @brief RT60 from a captured clap: two algorithms on the same buffer.
 *
 * The float64 reference is tools/reference_rt60.py; these functions follow it
 * step by step and the host tests check that they match it.
 */
#ifndef RT60_H_
#define RT60_H_

#include <stdbool.h>
#include <stdint.h>

#include "core_config.h"

typedef enum {
  RT60_NONE = 0, /* no result */
  RT60_T10,      /* fit -5..-15 dB, x6 */
  RT60_T15,      /* -5..-20 dB, x4 */
  RT60_T20,      /* -5..-25 dB, x3 */
} rt60_method_t;

const char *rt60_method_name(rt60_method_t m);

/* ---- algorithm 1: integer envelope, broadband ---------------------------- */

typedef struct {
  int32_t rt60_ms;      /* -1 if a threshold was not reached */
  rt60_method_t method; /* T20, or T15 if the range is below 35 dB */
  int32_t range_q8;     /* smoothed peak above the noise floor, dB in Q8 */
  int32_t peak_block;   /* index of the loudest 10 ms block */
} rt60_simple_t;

/** 10 log10(e) in Q8 (1/256 dB), integer only. e = 0 gives 0. */
int32_t db10_q8(uint64_t e);

/** Algorithm 1 on n int16 samples (n <= CORE_MAX_SAMPLES). */
void rt60_simple(const int16_t *x, uint32_t n, rt60_simple_t *out);

/** Smoothed block envelope of the last rt60_simple call (dB Q8). */
const int32_t *rt60_simple_envelope(uint32_t *nblocks);

/* ---- algorithm 2: STFT octave bands, Schroeder, least squares (float) ---- */

typedef struct {
  float rt60_s;         /* < 0 if no result */
  float r;              /* |correlation| of the line fit */
  float range_db;       /* band peak above its noise floor */
  rt60_method_t method;
  bool ok;              /* r >= 0.98 and range >= 30 dB */
} rt60_band_t;

typedef struct {
  rt60_band_t band[RT60_NBANDS]; /* bb, 250, 500, 1k, 2k, 4k */
} rt60_bands_t;

extern const char *const rt60_band_names[RT60_NBANDS];

/** Stage 1: STFT + band energies. Returns the number of frames. */
uint32_t rt60_stft_bands(const int16_t *x, uint32_t n);

/** Stage 2: Schroeder integration + fit for one band of the last STFT. */
void rt60_schroeder_band(uint32_t band, rt60_band_t *out);

/** Both stages for all bands. */
void rt60_bands(const int16_t *x, uint32_t n, rt60_bands_t *out);

#endif /* RT60_H_ */
