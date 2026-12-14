/**
 * @file rating.c
 * @brief Room rating and LED-matrix frames (see rating.h).
 */
#include "rating.h"

#ifndef RATING_FLIP_Y
#define RATING_FLIP_Y 0
#endif

/* First band shown in the band view (500 Hz); 4 columns up to 4 kHz. */
#define FIRST_BAND 2

static uint16_t px(uint32_t x, uint32_t y_from_bottom) {
  uint32_t y = RATING_FLIP_Y ? y_from_bottom : (RATING_ROWS - 1u - y_from_bottom);
  return (uint16_t)(1u << (x + RATING_COLS * y));
}

static void paint(rating_frame_t *f, uint16_t mask, rating_t r) {
  switch (r) {
  case RATING_GOOD:
    f->green |= mask;
    break;
  case RATING_DRY:
  case RATING_LIVELY:
    f->red |= mask;
    f->green |= mask;
    break;
  default: /* echoey, none */
    f->red |= mask;
    break;
  }
}

const char *rating_name(rating_t r) {
  switch (r) {
  case RATING_DRY:    return "dry";
  case RATING_GOOD:   return "good";
  case RATING_LIVELY: return "lively";
  case RATING_ECHOEY: return "echoey";
  default:            return "none";
  }
}

rating_t rating_class(int32_t rt60_ms) {
  if (rt60_ms < 0) return RATING_NONE;
  if (rt60_ms < RATING_DRY_MS) return RATING_DRY;
  if (rt60_ms < RATING_GOOD_MS) return RATING_GOOD;
  if (rt60_ms < RATING_LIVELY_MS) return RATING_LIVELY;
  return RATING_ECHOEY;
}

int32_t rating_pick_ms(const rt60_simple_t *a1, const rt60_bands_t *a2,
                       rating_src_t *src) {
  const rt60_band_t *bb = &a2->band[0];
  if (bb->ok && bb->rt60_s >= 0.0f) {
    *src = RATING_SRC_ALG2;
    return (int32_t)(bb->rt60_s * 1000.0f + 0.5f);
  }
  if (a1->rt60_ms >= 0) {
    *src = RATING_SRC_ALG1;
    return a1->rt60_ms;
  }
  *src = RATING_SRC_NONE;
  return -1;
}

rating_frame_t rating_bar(int32_t rt60_ms) {
  rating_frame_t f = {0, 0, 0};
  const uint32_t n_px = RATING_COLS * RATING_ROWS;
  if (rt60_ms < 0) {
    uint16_t row = 0;
    for (uint32_t x = 0; x < RATING_COLS; x++) row |= px(x, 0);
    f.red = row;
    f.blink = row;
    return f;
  }
  uint32_t n = (uint32_t)(rt60_ms + 50) / 100u; /* nearest 0.1 s */
  if (n < 1u) n = 1u;
  if (n > n_px) n = n_px;
  uint16_t mask = 0;
  for (uint32_t i = 0; i < n; i++) mask |= px(i % RATING_COLS, i / RATING_COLS);
  paint(&f, mask, rating_class(rt60_ms));
  return f;
}

rating_frame_t rating_bands(const rt60_bands_t *a2) {
  rating_frame_t f = {0, 0, 0};
  for (uint32_t x = 0; x < RATING_COLS; x++) {
    const rt60_band_t *b = &a2->band[FIRST_BAND + x];
    if (b->rt60_s < 0.0f) {
      uint16_t m = px(x, 0);
      f.red |= m;
      f.blink |= m;
      continue;
    }
    int32_t ms = (int32_t)(b->rt60_s * 1000.0f + 0.5f);
    rating_t r = rating_class(ms);
    uint32_t h = r == RATING_DRY ? 1u : (r == RATING_GOOD ? 2u : 3u);
    uint16_t m = 0;
    for (uint32_t y = 0; y < h; y++) m |= px(x, y);
    paint(&f, m, r);
    if (!b->ok) f.blink |= m;
  }
  return f;
}
