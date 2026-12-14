/**
 * @file core_config.h
 * @brief Fixed signal parameters of the RT60 core (no HAL, portable C99).
 */
#ifndef CORE_CONFIG_H_
#define CORE_CONFIG_H_

#define CORE_FS_HZ 16000      /* sample rate */
#define CORE_BLOCK 160        /* algorithm 1 block: 10 ms */
#define CORE_MAX_SAMPLES 24000 /* 1.5 s capture */
#define CORE_MAX_BLOCKS (CORE_MAX_SAMPLES / CORE_BLOCK) /* 150 */

#define CORE_NFFT 256 /* algorithm 2 STFT frame */
#define CORE_HOP 128  /* 8 ms */
#define CORE_MAX_FRAMES ((CORE_MAX_SAMPLES - CORE_NFFT) / CORE_HOP + 1) /* 186 */

#define RT60_NBANDS 6 /* broadband + octaves 250, 500, 1k, 2k, 4k Hz */

#endif /* CORE_CONFIG_H_ */
