/**
 * @file rt60_cli.c
 * @brief rt60_cli file.wav [...]  -> both algorithms, same layout as
 *        tools/reference_rt60.py.
 */
#include <stdio.h>

#include "rt60.h"
#include "wav.h"

static int16_t x[CORE_MAX_SAMPLES];

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "usage: rt60_cli file.wav [...]\n");
    return 2;
  }
  int rc = 0;
  for (int i = 1; i < argc; i++) {
    uint32_t fs = 0;
    int32_t n = wav_read(argv[i], x, CORE_MAX_SAMPLES, &fs);
    if (n < 0 || fs != CORE_FS_HZ) {
      fprintf(stderr, "%s: not a 16 kHz 16-bit mono WAV\n", argv[i]);
      rc = 1;
      continue;
    }
    rt60_simple_t s;
    rt60_simple(x, (uint32_t)n, &s);
    rt60_bands_t b;
    rt60_bands(x, (uint32_t)n, &b);

    printf("\n%s\n  alg1: RT60 ", argv[i]);
    if (s.rt60_ms < 0) {
      printf("  -  ");
    } else {
      printf("%5.2f", s.rt60_ms / 1000.0);
    }
    printf(" s (%s, range %.1f dB)\n  alg2:", rt60_method_name(s.method),
           s.range_q8 / 256.0);
    for (int k = 0; k < RT60_NBANDS; k++) {
      const rt60_band_t *r = &b.band[k];
      if (r->rt60_s < 0) {
        printf(" %s:  -  ", rt60_band_names[k]);
      } else {
        printf(" %s:%5.2f", rt60_band_names[k], r->rt60_s);
      }
      printf("%s ", r->ok ? "" : "?");
    }
    printf("  (? = low confidence)\n");
  }
  return rc;
}
