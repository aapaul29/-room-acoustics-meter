/** @file wav.c  Minimal reader for 16-bit mono PCM WAV files (host only). */
#include "wav.h"

#include <stdio.h>
#include <string.h>

static uint32_t le32(const uint8_t *b) {
  return b[0] | (b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
}
static uint16_t le16(const uint8_t *b) { return (uint16_t)(b[0] | (b[1] << 8)); }

int32_t wav_read(const char *path, int16_t *x, uint32_t max, uint32_t *fs) {
  FILE *f = fopen(path, "rb");
  if (!f) {
    return -1;
  }
  uint8_t h[12];
  if (fread(h, 1, 12, f) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) {
    fclose(f);
    return -1;
  }
  int fmt_ok = 0;
  uint8_t c[8];
  while (fread(c, 1, 8, f) == 8) {
    uint32_t size = le32(c + 4);
    if (!memcmp(c, "fmt ", 4)) {
      uint8_t fm[16];
      if (size < 16 || fread(fm, 1, 16, f) != 16) {
        break;
      }
      fmt_ok = le16(fm) == 1 && le16(fm + 2) == 1 && le16(fm + 14) == 16;
      *fs = le32(fm + 4);
      fseek(f, (long)(size - 16 + (size & 1u)), SEEK_CUR);
    } else if (!memcmp(c, "data", 4)) {
      if (!fmt_ok) {
        break;
      }
      uint32_t n = size / 2u;
      if (n > max) {
        n = max;
      }
      uint8_t b[2];
      for (uint32_t i = 0; i < n; i++) {
        if (fread(b, 1, 2, f) != 2) {
          n = i;
          break;
        }
        x[i] = (int16_t)le16(b);
      }
      fclose(f);
      return (int32_t)n;
    } else {
      fseek(f, (long)(size + (size & 1u)), SEEK_CUR);
    }
  }
  fclose(f);
  return -1;
}
