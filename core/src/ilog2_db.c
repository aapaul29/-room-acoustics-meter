/**
 * @file ilog2_db.c
 * @brief 10 log10(e) in Q8 without floating point.
 *
 * 10 log10(e) = 10 log10(2) * log2(e) = 3.0103 * log2(e).
 * Integer part of log2 from count-leading-zeros; fraction from a 16-entry
 * table of log2(1 + i/16), linearly interpolated with the next 12 bits.
 * Error < 0.003 dB.
 */
#include "rt60.h"

/* log2(1 + i/16) in Q16, i = 0..16 */
static const uint32_t log2_lut[17] = {
    0,     5732,  11136, 16248, 21098, 25711, 30109, 34312, 38336,
    42196, 45904, 49472, 52911, 56229, 59434, 62534, 65536,
};

#define DB_PER_LOG2_Q16 197283 /* 10 log10(2) = 3.0103 in Q16 */

int32_t db10_q8(uint64_t e) {
  if (e == 0u) {
    return 0;
  }
  int msb = 63 - __builtin_clzll(e); /* integer part of log2 */
  /* mantissa: the 16 bits below the leading one */
  uint32_t m;
  if (msb >= 16) {
    m = (uint32_t)(e >> (msb - 16)) & 0xFFFFu;
  } else {
    m = (uint32_t)(e << (16 - msb)) & 0xFFFFu;
  }
  uint32_t i = m >> 12;      /* table index 0..15 */
  uint32_t f = m & 0x0FFFu;  /* position between entries, Q12 */
  uint32_t frac = log2_lut[i] + (((log2_lut[i + 1] - log2_lut[i]) * f) >> 12);
  int64_t log2_q16 = ((int64_t)msb << 16) + frac;
  /* Q16 * Q16 -> Q32, >> 24 -> Q8, rounded */
  return (int32_t)((log2_q16 * DB_PER_LOG2_Q16 + (1 << 23)) >> 24);
}
