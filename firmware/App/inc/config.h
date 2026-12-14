/**
 * @file config.h
 * @brief Fixed measurement parameters shared by the firmware.
 *
 * The DFSDM must produce exactly FS_HZ:
 *   PDM clock = SYSCLK / DFSDM divider = 2 MHz
 *   FS_HZ     = PDM clock / (FOSR * IOSR) = 2 MHz / (125 * 1) = 16 kHz
 * If SYSCLK changes (frequency sweep), the divider must change with it.
 */
#ifndef CONFIG_H_
#define CONFIG_H_

#define FS_HZ             16000u /* audio sample rate */
#define PDM_CLK_HZ        2000000u
#define DFSDM_FOSR        125u
#define DFSDM_IOSR        1u

#define BLOCK_SAMPLES     160u   /* 10 ms at 16 kHz */
#define CAPTURE_SECONDS_X10 15u  /* 1.5 s capture window */
#define CAPTURE_SAMPLES   (FS_HZ * CAPTURE_SECONDS_X10 / 10u) /* 24000 */

#endif /* CONFIG_H_ */
