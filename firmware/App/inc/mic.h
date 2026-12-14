/**
 * @file mic.h
 * @brief PDM microphone capture: DFSDM1 Filter0 + circular DMA, clap trigger.
 *
 * DMA fills a 2 x BLOCK_SAMPLES int32 buffer; each half/full-transfer
 * interrupt delivers one 10 ms block. While listening, blocks go into the
 * capture buffer used as a ring. A block whose energy is TRIG_DB above the
 * noise floor starts the capture; PRE_BLOCKS blocks before it are kept so the
 * clap onset is not lost. When the buffer is full the ring is rotated so that
 * sample 0 is the oldest sample.
 */
#ifndef MIC_H_
#define MIC_H_

#include <stdbool.h>
#include <stdint.h>

typedef enum {
  MIC_IDLE,    /* DFSDM stopped, no capture yet */
  MIC_LISTEN,  /* waiting for a clap */
  MIC_CAPTURE, /* trigger seen, filling the buffer */
  MIC_DONE,    /* buffer complete (DFSDM still running until mic_poll) */
  MIC_TIMEOUT, /* no clap within the listen timeout */
  MIC_READY,   /* buffer complete, DFSDM stopped, buffer valid */
} mic_state_t;

typedef struct {
  uint32_t trig_block;    /* block index (since start) of the trigger */
  uint32_t fs_x10;        /* sample rate measured with DWT, in 0.1 Hz */
  int32_t raw_max_abs;    /* largest |24-bit DFSDM value| during capture */
  int16_t peak_abs;       /* largest |int16 sample| in the buffer */
  int16_t dc;             /* DC offset estimate (int16 units) */
  uint32_t clipped;       /* samples at the int16 limits */
  int32_t noise_dbfs_x10; /* 10 ms noise floor before the trigger */
  int32_t peak_dbfs_x10;  /* loudest 10 ms block */
  bool forced;            /* captured without waiting for a trigger */
} mic_stats_t;

/** Start listening. force = capture right after the noise warm-up. */
bool mic_start(bool force);

/** Call from the main loop: stops the DFSDM and finalises the buffer. */
void mic_poll(void);

mic_state_t mic_state(void);
const int16_t *mic_buffer(void); /* CAPTURE_SAMPLES samples, valid in MIC_READY */
const mic_stats_t *mic_stats(void);

#endif /* MIC_H_ */
