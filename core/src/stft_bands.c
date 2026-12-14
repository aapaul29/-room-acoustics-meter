/**
 * @file stft_bands.c
 * @brief Algorithm 2, stage 1: STFT with CMSIS-DSP and octave-band energies.
 *
 * Per frame (256 samples, hop 128): Hann window (arm_mult_f32), real FFT
 * (arm_rfft_fast_f32), |X|^2 (arm_cmplx_mag_squared_f32), then the bins of
 * each band are summed. Bin k is at k * 62.5 Hz; a band holds the bins with
 * fc/sqrt2 <= f < fc*sqrt2.
 */
#include <math.h>

#include "arm_math.h"
#include "rt60_internal.h"

float rt60_band_energy[CORE_MAX_FRAMES][RT60_NBANDS];
uint32_t rt60_nframes;

/* first and one-past-last bin per band: bb, 250, 500, 1k, 2k, 4k Hz */
static const uint8_t band_lo[RT60_NBANDS] = {3, 3, 6, 12, 23, 46};
static const uint8_t band_hi[RT60_NBANDS] = {91, 6, 12, 23, 46, 91};

static arm_rfft_fast_instance_f32 rfft;
static float win[CORE_NFFT];
static float frame[CORE_NFFT];
static float spec[CORE_NFFT];
static float mag[CORE_NFFT / 2 + 1];
static int ready;

static void init(void) {
  for (uint32_t i = 0; i < CORE_NFFT; i++) { /* periodic Hann */
    win[i] = 0.5f - 0.5f * cosf(2.0f * PI * (float)i / (float)CORE_NFFT);
  }
  arm_rfft_fast_init_256_f32(&rfft);
  ready = 1;
}

uint32_t rt60_stft_bands(const int16_t *x, uint32_t n) {
  if (!ready) {
    init();
  }
  if (n > CORE_MAX_SAMPLES) {
    n = CORE_MAX_SAMPLES;
  }
  uint32_t nf = n < CORE_NFFT ? 0u : (n - CORE_NFFT) / CORE_HOP + 1u;

  for (uint32_t f = 0; f < nf; f++) {
    const int16_t *p = &x[f * CORE_HOP];
    for (uint32_t i = 0; i < CORE_NFFT; i++) {
      frame[i] = (float)p[i];
    }
    arm_mult_f32(frame, win, frame, CORE_NFFT);
    arm_rfft_fast_f32(&rfft, frame, spec, 0);
    /* spec: [0] = DC, [1] = Nyquist (both real), then re/im pairs */
    mag[0] = spec[0] * spec[0];
    mag[CORE_NFFT / 2] = spec[1] * spec[1];
    arm_cmplx_mag_squared_f32(&spec[2], &mag[1], CORE_NFFT / 2 - 1);

    for (uint32_t b = 0; b < RT60_NBANDS; b++) {
      float s = 0.0f;
      for (uint32_t k = band_lo[b]; k < band_hi[b]; k++) {
        s += mag[k];
      }
      rt60_band_energy[f][b] = s;
    }
  }
  rt60_nframes = nf;
  return nf;
}
