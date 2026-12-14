/**
 * @file linfit.c
 * @brief Least-squares line, two passes (means first) for float32 accuracy.
 */
#include <math.h>

#include "rt60_internal.h"

void linfit(const float *t, const float *y, uint32_t n, float *k, float *a,
            float *r) {
  float tm = 0.0f, ym = 0.0f;
  for (uint32_t i = 0; i < n; i++) {
    tm += t[i];
    ym += y[i];
  }
  tm /= (float)n;
  ym /= (float)n;

  float sxx = 0.0f, sxy = 0.0f, syy = 0.0f;
  for (uint32_t i = 0; i < n; i++) {
    float dt = t[i] - tm;
    float dy = y[i] - ym;
    sxx += dt * dt;
    sxy += dt * dy;
    syy += dy * dy;
  }
  *k = sxy / sxx;
  *a = ym - *k * tm;
  *r = (syy > 0.0f) ? fabsf(sxy) / sqrtf(sxx * syy) : 0.0f;
}
