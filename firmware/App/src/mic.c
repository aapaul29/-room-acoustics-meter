/**
 * @file mic.c
 * @brief PDM microphone capture (see mic.h).
 */
#include "mic.h"

#include <math.h>
#include <string.h>

#include "config.h"
#include "main.h"

extern DFSDM_Filter_HandleTypeDef hdfsdm1_filter0;

#define NBLK (CAPTURE_SAMPLES / BLOCK_SAMPLES) /* 150 blocks = 1.5 s */
#define PRE_BLOCKS 5u      /* 50 ms kept before the trigger block */
#define SETTLE_BLOCKS 4u   /* ignore filter start-up */
#define WARMUP_BLOCKS 30u  /* 300 ms noise-floor estimate before arming */
#define TIMEOUT_BLOCKS 1000u /* 10 s without a clap -> give up */
#define TRIG_RATIO 100.0f  /* trigger at noise floor + 20 dB */
#define FS_REF_BLOCK 10u   /* DWT reference point for the fs measurement */

static int32_t dma_buf[2 * BLOCK_SAMPLES];
static int16_t cap[CAPTURE_SAMPLES];

static volatile mic_state_t state = MIC_IDLE;
static volatile uint32_t blk;  /* blocks received since mic_start */
static bool force_capture;
static float dc;               /* running DC estimate */
static float noise_ms;         /* running noise mean square (DC removed) */
static float peak_ms;          /* loudest block mean square */
static uint32_t cyc_ref, cyc_end, blk_end;
static mic_stats_t stats;

/* ---- one 10 ms block, called from the DMA interrupt ---------------------- */
static void process_block(const int32_t *src) {
  mic_state_t s = state;
  if (s != MIC_LISTEN && s != MIC_CAPTURE) {
    return;
  }
  uint32_t b = blk;
  if (b == FS_REF_BLOCK) {
    cyc_ref = DWT->CYCCNT;
  }

  int16_t *dst = &cap[(b % NBLK) * BLOCK_SAMPLES];
  int32_t sum = 0;
  float e = 0.0f;
  for (uint32_t i = 0; i < BLOCK_SAMPLES; i++) {
    int32_t v = src[i] >> 8; /* data is in bits 31:8 */
    if (s == MIC_CAPTURE) {
      int32_t a = v < 0 ? -v : v;
      if (a > stats.raw_max_abs) {
        stats.raw_max_abs = a;
      }
    }
    if (v > INT16_MAX) {
      v = INT16_MAX;
    } else if (v < INT16_MIN) {
      v = INT16_MIN;
    }
    dst[i] = (int16_t)v;
    sum += v;
    float x = (float)v - dc;
    e += x * x;
  }
  float ms = e / BLOCK_SAMPLES;
  float mean = (float)sum / BLOCK_SAMPLES;

  if (s == MIC_LISTEN) {
    dc += (b <= SETTLE_BLOCKS) ? (mean - dc) : (mean - dc) / 16.0f;
    if (b < SETTLE_BLOCKS) {
      /* filter settling: ignore */
    } else if (b == SETTLE_BLOCKS) {
      noise_ms = ms;
    } else if (b < WARMUP_BLOCKS) {
      noise_ms += (ms - noise_ms) / 8.0f;
    } else if (force_capture || ms > noise_ms * TRIG_RATIO) {
      stats.trig_block = b;
      peak_ms = ms;
      state = MIC_CAPTURE;
    } else if (b >= TIMEOUT_BLOCKS) {
      state = MIC_TIMEOUT;
    } else {
      noise_ms += (ms - noise_ms) / 32.0f;
    }
  } else { /* MIC_CAPTURE */
    if (ms > peak_ms) {
      peak_ms = ms;
    }
    if (b - stats.trig_block + 1u >= NBLK - PRE_BLOCKS) {
      cyc_end = DWT->CYCCNT;
      blk_end = b;
      state = MIC_DONE;
    }
  }
  blk = b + 1u;
}

void HAL_DFSDM_FilterRegConvHalfCpltCallback(
    DFSDM_Filter_HandleTypeDef *hdfsdm_filter) {
  if (hdfsdm_filter == &hdfsdm1_filter0) {
    process_block(&dma_buf[0]);
  }
}

void HAL_DFSDM_FilterRegConvCpltCallback(
    DFSDM_Filter_HandleTypeDef *hdfsdm_filter) {
  if (hdfsdm_filter == &hdfsdm1_filter0) {
    process_block(&dma_buf[BLOCK_SAMPLES]);
  }
}

/* ---- main-loop side ------------------------------------------------------ */
static void reverse(int16_t *a, uint32_t i, uint32_t j) {
  while (i < j) {
    int16_t t = a[i];
    a[i++] = a[j];
    a[j--] = t;
  }
}

/* Rotate a[0..n-1] left by k, in place (three reversals). */
static void rotate_left(int16_t *a, uint32_t n, uint32_t k) {
  if (k == 0u) {
    return;
  }
  reverse(a, 0, k - 1u);
  reverse(a, k, n - 1u);
  reverse(a, 0, n - 1u);
}

static int32_t dbfs_x10(float ms) {
  if (ms <= 0.0f) {
    return -1000;
  }
  /* full scale = int16 amplitude 32768 */
  return (int32_t)lroundf(100.0f * log10f(ms / (32768.0f * 32768.0f)));
}

bool mic_start(bool force) {
  if (state == MIC_LISTEN || state == MIC_CAPTURE || state == MIC_DONE) {
    return false;
  }
  memset(&stats, 0, sizeof(stats));
  force_capture = force;
  stats.forced = force;
  blk = 0;
  dc = 0.0f;
  noise_ms = 0.0f;
  peak_ms = 0.0f;
  state = MIC_LISTEN;
  if (HAL_DFSDM_FilterRegularStart_DMA(&hdfsdm1_filter0, dma_buf,
                                       2u * BLOCK_SAMPLES) != HAL_OK) {
    state = MIC_IDLE;
    return false;
  }
  return true;
}

void mic_poll(void) {
  mic_state_t s = state;
  if (s != MIC_DONE && s != MIC_TIMEOUT) {
    return;
  }
  HAL_DFSDM_FilterRegularStop_DMA(&hdfsdm1_filter0);
  if (s == MIC_TIMEOUT) {
    state = MIC_IDLE;
    stats.trig_block = 0;
    return;
  }

  /* Oldest kept block is PRE_BLOCKS before the trigger. */
  uint32_t start = (stats.trig_block - PRE_BLOCKS) % NBLK;
  rotate_left(cap, CAPTURE_SAMPLES, start * BLOCK_SAMPLES);

  int32_t sum = 0;
  int16_t peak = 0;
  uint32_t clipped = 0;
  for (uint32_t i = 0; i < CAPTURE_SAMPLES; i++) {
    int16_t v = cap[i];
    sum += v;
    if (v == INT16_MAX || v == INT16_MIN) {
      clipped++;
    }
    int16_t a = (v == INT16_MIN) ? INT16_MAX : (int16_t)(v < 0 ? -v : v);
    if (a > peak) {
      peak = a;
    }
  }
  stats.peak_abs = peak;
  stats.clipped = clipped;
  stats.dc = (int16_t)(sum / (int32_t)CAPTURE_SAMPLES);
  stats.noise_dbfs_x10 = dbfs_x10(noise_ms);
  stats.peak_dbfs_x10 = dbfs_x10(peak_ms);

  /* fs = samples / time, time from DWT cycles at SYSCLK. */
  uint32_t cycles = cyc_end - cyc_ref;
  uint64_t samples = (uint64_t)(blk_end - FS_REF_BLOCK) * BLOCK_SAMPLES;
  stats.fs_x10 = (uint32_t)((samples * HAL_RCC_GetSysClockFreq() * 10u +
                             cycles / 2u) / cycles);
  state = MIC_READY;
}

mic_state_t mic_state(void) { return state; }

const int16_t *mic_buffer(void) { return cap; }

const mic_stats_t *mic_stats(void) { return &stats; }
