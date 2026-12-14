/**
 * @file rt60_internal.h
 * @brief Shared state of algorithm 2 (not part of the public API).
 */
#ifndef RT60_INTERNAL_H_
#define RT60_INTERNAL_H_

#include "rt60.h"

/* Band energies of the last rt60_stft_bands call: [frame][band]. */
extern float rt60_band_energy[CORE_MAX_FRAMES][RT60_NBANDS];
extern uint32_t rt60_nframes;

/** Least squares y = a + k t over n points; r = |correlation|. */
void linfit(const float *t, const float *y, uint32_t n, float *k, float *a,
            float *r);

#endif /* RT60_INTERNAL_H_ */
