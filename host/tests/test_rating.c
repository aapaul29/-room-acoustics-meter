/* Host test for core/src/rating.c: classes, source choice and matrix frames. */
#include <stdio.h>
#include <string.h>

#include "rating.h"

static int fails;

#define CHECK(cond)                                                            \
  do {                                                                         \
    if (!(cond)) {                                                             \
      printf("FAIL line %d: %s\n", __LINE__, #cond);                           \
      fails++;                                                                 \
    }                                                                          \
  } while (0)

static int popcount(uint16_t m) {
  int n = 0;
  for (; m; m &= (uint16_t)(m - 1u)) n++;
  return n;
}

/* Bottom row is y = 2 (bits 8..11) unless RATING_FLIP_Y. */
#define BOTTOM_ROW 0x0F00u

int main(void) {
  /* classes at the limits */
  CHECK(rating_class(-1) == RATING_NONE);
  CHECK(rating_class(0) == RATING_DRY);
  CHECK(rating_class(299) == RATING_DRY);
  CHECK(rating_class(300) == RATING_GOOD);
  CHECK(rating_class(599) == RATING_GOOD);
  CHECK(rating_class(600) == RATING_LIVELY);
  CHECK(rating_class(999) == RATING_LIVELY);
  CHECK(rating_class(1000) == RATING_ECHOEY);
  CHECK(strcmp(rating_name(RATING_GOOD), "good") == 0);

  /* source choice */
  rt60_simple_t a1 = {420, RT60_T20, 40 * 256, 5};
  rt60_bands_t a2;
  memset(&a2, 0, sizeof a2);
  for (int k = 0; k < RT60_NBANDS; k++) a2.band[k].rt60_s = -1.0f;
  rating_src_t src;
  CHECK(rating_pick_ms(&a1, &a2, &src) == 420 && src == RATING_SRC_ALG1);
  a2.band[0].rt60_s = 0.5004f;
  a2.band[0].ok = false;
  CHECK(rating_pick_ms(&a1, &a2, &src) == 420 && src == RATING_SRC_ALG1);
  a2.band[0].ok = true;
  CHECK(rating_pick_ms(&a1, &a2, &src) == 500 && src == RATING_SRC_ALG2);
  a1.rt60_ms = -1;
  a2.band[0].ok = false;
  CHECK(rating_pick_ms(&a1, &a2, &src) == -1 && src == RATING_SRC_NONE);

  /* bar view */
  rating_frame_t f = rating_bar(-1);
  CHECK(f.red == BOTTOM_ROW && f.green == 0 && f.blink == BOTTOM_ROW);
  f = rating_bar(10); /* at least one LED */
  CHECK(popcount(f.red | f.green) == 1 && (f.red & 0x100u) && f.green == f.red);
  f = rating_bar(450); /* 5 LEDs, good = green only */
  CHECK(f.red == 0 && f.green == (BOTTOM_ROW | 0x0010u) && f.blink == 0);
  f = rating_bar(800); /* 8 LEDs, lively = amber */
  CHECK(f.red == f.green && f.red == 0x0FF0u);
  f = rating_bar(5000); /* clamps at 12, echoey = red */
  CHECK(f.red == 0x0FFFu && f.green == 0);

  /* band view: 500 none, 1k dry ok, 2k good low confidence, 4k echoey ok */
  a2.band[2].rt60_s = -1.0f;
  a2.band[3].rt60_s = 0.2f;  a2.band[3].ok = true;
  a2.band[4].rt60_s = 0.45f; a2.band[4].ok = false;
  a2.band[5].rt60_s = 1.4f;  a2.band[5].ok = true;
  f = rating_bands(&a2);
  uint16_t c0 = 0x0100u;                     /* column 0 bottom */
  uint16_t c1 = 0x0200u;                     /* height 1 */
  uint16_t c2 = 0x0400u | 0x0040u;           /* height 2 */
  uint16_t c3 = 0x0800u | 0x0080u | 0x0008u; /* height 3 */
  CHECK(f.red == (c0 | c1 | c3));
  CHECK(f.green == (c1 | c2));
  CHECK(f.blink == (c0 | c2));

  if (fails == 0) printf("rating: all checks passed\n");
  return fails ? 1 : 0;
}
