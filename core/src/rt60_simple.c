/**
 * @file rt60_simple.c
 * @brief Algorithm 1: integer block envelope, broadband T20 (T15 fallback).
 *
 * Steps (see tools/reference_rt60.py, alg1):
 *  1. DC/high-pass y = x - x[-1] + (1 - 2^-5) y[-1], state in Q8, x[-1] = x[0]
 *  2. 10 ms block energy, 64-bit accumulate -> dB in Q8 (db10_q8)
 *  3. 3-block centred moving average
 *  4. peak block; noise = mean of the last 10 % of blocks
 *  5. first blocks at peak-5 and peak-25 dB (T15: -20 dB), interpolated
 *  6. RT60 = 3 (t25 - t5)   (T15: 4 (t20 - t5))
 */
#include "rt60.h"

static int32_t env[CORE_MAX_BLOCKS];
static uint32_t env_n;

const char *rt60_method_name(rt60_method_t m) {
  switch (m) {
  case RT60_T20:
    return "T20";
  case RT60_T15:
    return "T15";
  case RT60_T10:
    return "T10";
  default:
    return "-";
  }
}

/* Fractional block index (Q8) of the first block after start at or below
 * level, -1 if none. */
static int32_t crossing_q8(const int32_t *db, uint32_t n, uint32_t start,
                           int32_t level) {
  for (uint32_t j = start + 1u; j < n; j++) {
    if (db[j] <= level) {
      int32_t num = (db[j - 1u] - level) * 256;
      int32_t den = db[j - 1u] - db[j];
      return (int32_t)(j - 1u) * 256 + num / den;
    }
  }
  return -1;
}

void rt60_simple(const int16_t *x, uint32_t n, rt60_simple_t *out) {
  uint32_t nb = n / CORE_BLOCK;
  if (nb > CORE_MAX_BLOCKS) {
    nb = CORE_MAX_BLOCKS;
  }
  out->rt60_ms = -1;
  out->method = RT60_NONE;
  out->range_q8 = 0;
  out->peak_block = 0;
  env_n = nb;
  if (nb < 3u) {
    return;
  }

  /* 1 + 2: high-pass and block energy in dB */
  int32_t xp = x[0];
  int32_t yq8 = 0; /* filter output in Q8 */
  static int32_t db[CORE_MAX_BLOCKS];
  for (uint32_t b = 0; b < nb; b++) {
    uint64_t e = 0;
    const int16_t *p = &x[b * CORE_BLOCK];
    for (uint32_t i = 0; i < CORE_BLOCK; i++) {
      int32_t v = p[i];
      yq8 += (v - xp) * 256 - (yq8 >> 5); /* >> on negatives: arithmetic (gcc) */
      xp = v;
      e += (uint64_t)((int64_t)yq8 * yq8); /* energy in Q16 */
    }
    db[b] = db10_q8(e);
  }

  /* 3: centred 3-block moving average */
  env[0] = db[0];
  env[nb - 1u] = db[nb - 1u];
  for (uint32_t b = 1; b + 1u < nb; b++) {
    env[b] = (db[b - 1u] + db[b] + db[b + 1u]) / 3;
  }

  /* 4: peak and noise floor */
  uint32_t k = 0;
  for (uint32_t b = 1; b < nb; b++) {
    if (env[b] > env[k]) {
      k = b;
    }
  }
  uint32_t n0 = nb * 9u / 10u;
  int32_t sum = 0;
  for (uint32_t b = n0; b < nb; b++) {
    sum += env[b];
  }
  int32_t noise = sum / (int32_t)(nb - n0);
  out->peak_block = (int32_t)k;
  out->range_q8 = env[k] - noise;

  /* 5 + 6: threshold crossings */
  int32_t lo = 5, hi = 25, mult = 3;
  out->method = RT60_T20;
  if (out->range_q8 < 35 * 256) {
    hi = 20;
    mult = 4;
    out->method = RT60_T15;
  }
  int32_t t1 = crossing_q8(env, nb, k, env[k] - lo * 256);
  int32_t t2 = crossing_q8(env, nb, k, env[k] - hi * 256);
  if (t1 < 0 || t2 < 0) {
    return;
  }
  /* blocks (Q8) -> ms: * BLOCK * 1000 / FS / 256 */
  int64_t num = (int64_t)mult * (t2 - t1) * CORE_BLOCK * 1000;
  int64_t den = (int64_t)CORE_FS_HZ * 256;
  out->rt60_ms = (int32_t)((num + den / 2) / den);
}

const int32_t *rt60_simple_envelope(uint32_t *nblocks) {
  *nblocks = env_n;
  return env;
}
