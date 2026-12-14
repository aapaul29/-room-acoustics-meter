/** @file test_ilog2.c  db10_q8 against 10 log10 over the full 64-bit range. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "rt60.h"

int main(void) {
  double worst = 0.0;
  uint64_t worst_e = 0;
  uint64_t seed = 12345;
  for (int i = 0; i < 1000000; i++) {
    seed = seed * 6364136223846793005ull + 1442695040888963407ull;
    int bits = 1 + (int)((seed >> 33) % 63); /* 1..63 significant bits */
    uint64_t e = (seed | 1u) >> (64 - bits);
    if (e == 0) {
      continue;
    }
    double err = fabs(db10_q8(e) / 256.0 - 10.0 * log10((double)e));
    if (err > worst) {
      worst = err;
      worst_e = e;
    }
  }
  if (db10_q8(0) != 0 || db10_q8(1) != 0) {
    printf("FAIL: db10_q8(0) or (1) != 0\n");
    return 1;
  }
  printf("db10_q8: max error %.4f dB (at e = %llu)\n", worst,
         (unsigned long long)worst_e);
  if (worst > 0.01) {
    printf("FAIL: error above 0.01 dB\n");
    return 1;
  }
  printf("PASS\n");
  return 0;
}
