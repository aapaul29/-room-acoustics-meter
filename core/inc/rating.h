/**
 * @file rating.h
 * @brief Turns RT60 results into a room rating and LED-matrix frames.
 *
 * The PBL shield matrix has 4 columns x 3 rows of red/green LEDs; pixel
 * (x, y) is bit x + 4*y of a 12-bit mask, y = 0 is the top row (RATING_FLIP_Y
 * swaps it). Red and green together look amber.
 * Everything here is pure logic, so the host tests cover it.
 */
#ifndef RATING_H_
#define RATING_H_

#include <stdbool.h>
#include <stdint.h>

#include "rt60.h"

#define RATING_COLS 4
#define RATING_ROWS 3

/* Room classes, with broadband RT60 limits for a small living room. */
typedef enum {
  RATING_NONE = 0, /* no RT60 */
  RATING_DRY,      /* < 0.3 s */
  RATING_GOOD,     /* 0.3 .. 0.6 s */
  RATING_LIVELY,   /* 0.6 .. 1.0 s */
  RATING_ECHOEY,   /* >= 1.0 s */
} rating_t;

#define RATING_DRY_MS    300
#define RATING_GOOD_MS   600
#define RATING_LIVELY_MS 1000

typedef enum { RATING_SRC_NONE = 0, RATING_SRC_ALG2, RATING_SRC_ALG1 } rating_src_t;

/* One matrix image. Pixels in blink flash; the others stay on. */
typedef struct {
  uint16_t red;
  uint16_t green;
  uint16_t blink;
} rating_frame_t;

const char *rating_name(rating_t r);
rating_t rating_class(int32_t rt60_ms);

/**
 * Broadband RT60 for the display: algorithm 2 broadband if it is confident,
 * else algorithm 1, else -1. *src says which one was used.
 */
int32_t rating_pick_ms(const rt60_simple_t *a1, const rt60_bands_t *a2,
                       rating_src_t *src);

/**
 * Bar view: one LED per 0.1 s (1..12), filled row by row from the bottom
 * left, in the colour of the rating. No RT60: whole bottom row red, blinking.
 */
rating_frame_t rating_bar(int32_t rt60_ms);

/**
 * Band view: one column per octave band 500, 1k, 2k, 4k Hz. Height 1/2/3 for
 * dry / good / lively-or-more, colour of the band's rating. Low-confidence
 * bands blink; bands without a result show a blinking red bottom pixel.
 */
rating_frame_t rating_bands(const rt60_bands_t *a2);

#endif /* RATING_H_ */
