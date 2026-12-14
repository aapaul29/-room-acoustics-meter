/**
 * @file schroeder.c
 * @brief Algorithm 2, stage 2: noise compensation, Schroeder integration and
 *        line fit per band (see tools/reference_rt60.py, schroeder_band).
 */
#include <math.h>

#include "rt60_internal.h"

const char *const rt60_band_names[RT60_NBANDS] = {"bb",   "250",  "500",
                                                  "1000", "2000", "4000"};

static float sm[CORE_MAX_FRAMES];  /* 3-frame smoothed energy */
static float lvl[CORE_MAX_FRAMES]; /* its level in dB */
static float tx[CORE_MAX_FRAMES];  /* fit abscissa */
static float ty[CORE_MAX_FRAMES];  /* fit ordinate */
static float L[CORE_MAX_FRAMES];   /* Schroeder curve, dB re start */

static float db10(float v) { return 10.0f * log10f(v > 1e-30f ? v : 1e-30f); }

void rt60_schroeder_band(uint32_t band, rt60_band_t *out) {
  const uint32_t nf = rt60_nframes;
  const float dt = (float)CORE_HOP / (float)CORE_FS_HZ;
  out->rt60_s = -1.0f;
  out->r = 0.0f;
  out->range_db = 0.0f;
  out->method = RT60_NONE;
  out->ok = false;
  if (nf < 3u) {
    return;
  }
#define E(f) (rt60_band_energy[(f)][band])

  /* noise floor: mean of the last 10 % of frames */
  uint32_t n0 = nf * 9u / 10u;
  float noise = 0.0f;
  for (uint32_t f = n0; f < nf; f++) {
    noise += E(f);
  }
  noise /= (float)(nf - n0);

  /* 3-frame moving average (zero padded at the ends) and its peak */
  uint32_t p = 0;
  for (uint32_t f = 0; f < nf; f++) {
    float s = E(f);
    s += (f > 0u) ? E(f - 1u) : 0.0f;
    s += (f + 1u < nf) ? E(f + 1u) : 0.0f;
    sm[f] = s / 3.0f;
    lvl[f] = db10(sm[f]);
    if (sm[f] > sm[p]) {
      p = f;
    }
  }
  const float ndb = db10(noise);
  out->range_db = lvl[p] - ndb;

  /* truncation: first frame within 5 dB of the noise floor */
  uint32_t lim = nf - 1u;
  for (uint32_t f = p + 1u; f < nf; f++) {
    if (lvl[f] <= ndb + 5.0f) {
      lim = f;
      break;
    }
  }

  /* energy of the cut-off tail from a preliminary fit of the level */
  uint32_t m = 0;
  for (uint32_t f = p; f <= lim; f++) {
    if (lvl[f] >= ndb + 10.0f && lvl[f] <= lvl[p] - 5.0f) {
      tx[m] = (float)f;
      ty[m] = lvl[f];
      m++;
    }
  }
  float tail = 0.0f;
  if (m >= 3u) {
    float k0, a0, r0;
    linfit(tx, ty, m, &k0, &a0, &r0);
    if (k0 < 0.0f) {
      float q = powf(10.0f, k0 / 10.0f); /* energy ratio per frame */
      tail = powf(10.0f, (a0 + k0 * (float)lim) / 10.0f) * q / (1.0f - q);
    }
  }

  /* Schroeder backward integration of the noise-subtracted energy */
  const uint32_t len = lim - p + 1u;
  float acc = 0.0f;
  for (uint32_t i = len; i-- > 0u;) {
    float e = E(p + i) - noise;
    acc += (e > 0.0f) ? e : 0.0f;
    L[i] = acc + tail;
  }
  if (!(L[0] > 0.0f)) {
    return;
  }
  const float s0 = L[0];
  for (uint32_t i = 0; i < len; i++) {
    float v = L[i] / s0;
    L[i] = 10.0f * log10f(v > 1e-12f ? v : 1e-12f);
  }
#undef E

  /* evaluation range: T20 if the curve reaches -25 dB, else T15, else T10 */
  float bot = -15.0f;
  rt60_method_t method = RT60_T10;
  if (L[len - 1u] <= -25.0f) {
    bot = -25.0f;
    method = RT60_T20;
  } else if (L[len - 1u] <= -20.0f) {
    bot = -20.0f;
    method = RT60_T15;
  }
  m = 0;
  for (uint32_t i = 0; i < len; i++) {
    if (L[i] <= -5.0f && L[i] >= bot) {
      tx[m] = (float)i * dt;
      ty[m] = L[i];
      m++;
    }
  }
  if (m < 3u) {
    return;
  }
  float k, a, r;
  linfit(tx, ty, m, &k, &a, &r);
  out->r = r;
  out->method = method;
  if (k < 0.0f) {
    out->rt60_s = -60.0f / k;
  }
  out->ok = out->rt60_s > 0.0f && r >= 0.98f && out->range_db >= 30.0f;
}

void rt60_bands(const int16_t *x, uint32_t n, rt60_bands_t *out) {
  rt60_stft_bands(x, n);
  for (uint32_t b = 0; b < RT60_NBANDS; b++) {
    rt60_schroeder_band(b, &out->band[b]);
  }
}
