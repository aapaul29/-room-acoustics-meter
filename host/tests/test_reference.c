/**
 * @file test_reference.c
 * @brief C core vs the Python reference on every WAV in expected.csv.
 *
 * expected.csv is written by tools/make_expected.py from
 * tools/reference_rt60.py. Each RT60 must match within TOL (relative), the
 * method must be the same, and "no result" must agree.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rt60.h"
#include "wav.h"

#define TOL 0.02 /* 2 % */

static int16_t x[CORE_MAX_SAMPLES];
static double worst1, worst2;

static int check(const char *file, const char *what, double c, const char *cm,
                 double py, const char *pm, double *worst) {
  int bad = 0;
  if ((c < 0) != (py < 0)) {
    bad = 1;
  } else if (py >= 0) {
    double d = fabs(c - py) / py;
    if (d > *worst) {
      *worst = d;
    }
    bad = d > TOL;
  }
  if (strcmp(cm, pm) != 0) {
    bad = 1;
  }
  if (bad) {
    printf("  MISMATCH %s %s: C %.3f %s, Python %.3f %s\n", file, what, c, cm,
           py, pm);
  }
  return bad;
}

int main(int argc, char **argv) {
  const char *root = argc > 1 ? argv[1] : ".";
  char path[1024];
  snprintf(path, sizeof path, "%s/host/tests/expected.csv", root);
  FILE *f = fopen(path, "r");
  if (!f) {
    printf("cannot open %s (run tools/make_expected.py)\n", path);
    return 1;
  }
  char line[1024];
  fgets(line, sizeof line, f); /* header */
  int files = 0, fails = 0;
  while (fgets(line, sizeof line, f)) {
    /* file,alg1_s,alg1_method, then rt,method for bb,250,...,4000 */
    char *tok[3 + 2 * RT60_NBANDS];
    int nt = 0;
    for (char *t = strtok(line, ",\r\n"); t && nt < 3 + 2 * RT60_NBANDS;
         t = strtok(NULL, ",\r\n")) {
      tok[nt++] = t;
    }
    if (nt != 3 + 2 * RT60_NBANDS) {
      continue;
    }
    snprintf(path, sizeof path, "%s/%s", root, tok[0]);
    uint32_t fs;
    int32_t n = wav_read(path, x, CORE_MAX_SAMPLES, &fs);
    if (n < 0) {
      printf("  cannot read %s\n", path);
      fails++;
      continue;
    }
    files++;
    rt60_simple_t s;
    rt60_simple(x, (uint32_t)n, &s);
    rt60_bands_t b;
    rt60_bands(x, (uint32_t)n, &b);

    double c1 = s.rt60_ms < 0 ? -1.0 : s.rt60_ms / 1000.0;
    fails += check(tok[0], "alg1", c1, rt60_method_name(s.method), atof(tok[1]),
                   tok[2], &worst1);
    for (int k = 0; k < RT60_NBANDS; k++) {
      char what[16];
      snprintf(what, sizeof what, "alg2 %s", rt60_band_names[k]);
      fails += check(tok[0], what, b.band[k].rt60_s,
                     rt60_method_name(b.band[k].method), atof(tok[3 + 2 * k]),
                     tok[4 + 2 * k], &worst2);
    }
  }
  fclose(f);
  printf("%d files, largest deviation from Python: alg1 %.2f %%, alg2 %.2f %%\n",
         files, 100 * worst1, 100 * worst2);
  printf("%s (%d mismatches, tolerance %.0f %%)\n", fails ? "FAIL" : "PASS",
         fails, 100 * TOL);
  return fails != 0 || files == 0;
}
