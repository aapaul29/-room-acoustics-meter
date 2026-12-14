/**
 * @file app.c
 * @brief Application main loop.
 *
 * Phase 1 (mic bring-up): UART commands
 *   r  listen, capture 1.5 s when a clap is detected
 *   f  capture 1.5 s right away (no trigger), for a noise recording
 *   d  dump the last capture: "DUMP <fs> <n> <sum>\r\n", n int16 LE, "\r\nEND\r\n"
 *   h  help
 * After each capture both RT60 algorithms run, timed with the DWT counter.
 * tools/uart_capture.py drives these and saves a WAV.
 */
#include "app.h"

#include <stdio.h>

#include "config.h"
#include "main.h"
#include "mic.h"
#include "profile.h"
#include "rt60.h"

extern DFSDM_Channel_HandleTypeDef hdfsdm1_channel3;
extern DFSDM_Filter_HandleTypeDef hdfsdm1_filter0;
extern UART_HandleTypeDef huart2;

static void print_help(void) {
  printf("commands: r = record on clap, f = record now, d = dump, h = help\r\n");
}

/* Non-blocking read of one received byte, -1 if none. */
static int uart_getc(void) {
  if (__HAL_UART_GET_FLAG(&huart2, UART_FLAG_ORE)) {
    __HAL_UART_CLEAR_FLAG(&huart2, UART_CLEAR_OREF);
  }
  if (__HAL_UART_GET_FLAG(&huart2, UART_FLAG_RXNE)) {
    return (int)(huart2.Instance->RDR & 0xFFu);
  }
  return -1;
}

static void print_db(const char *name, int32_t x10) {
  int32_t a = x10 < 0 ? -x10 : x10;
  printf("%s%s%ld.%ld", name, x10 < 0 ? "-" : "", (long)(a / 10),
         (long)(a % 10));
}

static void print_capture(void) {
  const mic_stats_t *s = mic_stats();
  printf("captured%s: trigger block %lu, fs %lu.%lu Hz, peak %d, raw24 max %ld,"
         " clipped %lu, dc %d\r\n",
         s->forced ? " (forced)" : "", (unsigned long)s->trig_block,
         (unsigned long)(s->fs_x10 / 10u), (unsigned long)(s->fs_x10 % 10u),
         s->peak_abs, (long)s->raw_max_abs, (unsigned long)s->clipped, s->dc);
  print_db("  noise ", s->noise_dbfs_x10);
  print_db(" dBFS, peak ", s->peak_dbfs_x10);
  print_db(" dBFS, range ", s->peak_dbfs_x10 - s->noise_dbfs_x10);
  printf(" dB (10 ms blocks)\r\n");
}

static void print_rt(const char *name, int32_t ms, bool ok) {
  printf(" %s%s", name, name[0] ? ":" : "");
  if (ms < 0) {
    printf(" - %s", ok ? "" : "?");
  } else {
    printf("%ld.%02ld%s", (long)(ms / 1000), (long)(ms % 1000 / 10),
           ok ? "" : "?");
  }
}

/* Run both algorithms on the capture and print results and cycle counts. */
static void process(void) {
  const int16_t *x = mic_buffer();
  rt60_simple_t s;
  rt60_bands_t b;
  uint32_t c1, c2a, c2b;
  {
    PROF_START();
    rt60_simple(x, CAPTURE_SAMPLES, &s);
    c1 = PROF_STOP();
  }
  {
    PROF_START();
    rt60_stft_bands(x, CAPTURE_SAMPLES);
    c2a = PROF_STOP();
  }
  {
    PROF_START();
    for (uint32_t k = 0; k < RT60_NBANDS; k++) {
      rt60_schroeder_band(k, &b.band[k]);
    }
    c2b = PROF_STOP();
  }

  printf("alg1: RT60");
  print_rt("", s.rt60_ms, true);
  printf(" s (%s, range %ld dB)\r\n", rt60_method_name(s.method),
         (long)(s.range_q8 / 256));
  printf("alg2:");
  for (uint32_t k = 0; k < RT60_NBANDS; k++) {
    const rt60_band_t *r = &b.band[k];
    print_rt(rt60_band_names[k],
             r->rt60_s < 0.0f ? -1 : (int32_t)(r->rt60_s * 1000.0f + 0.5f),
             r->ok);
  }
  printf("  (? = low confidence)\r\n");
  uint32_t mhz = HAL_RCC_GetSysClockFreq() / 1000000u;
  printf("cycles: alg1 %lu (%lu us), alg2 stft %lu + schroeder %lu = %lu (%lu us)"
         " @ %lu MHz\r\n",
         (unsigned long)c1, (unsigned long)(c1 / mhz), (unsigned long)c2a,
         (unsigned long)c2b, (unsigned long)(c2a + c2b),
         (unsigned long)((c2a + c2b) / mhz), (unsigned long)mhz);
}

static void dump(void) {
  if (mic_state() != MIC_READY) {
    printf("no capture to dump\r\n");
    return;
  }
  const int16_t *b = mic_buffer();
  uint32_t sum = 0;
  for (uint32_t i = 0; i < CAPTURE_SAMPLES; i++) {
    sum += (uint16_t)b[i];
  }
  printf("DUMP %u %u %lu\r\n", FS_HZ, CAPTURE_SAMPLES, (unsigned long)sum);
  fflush(stdout);
  HAL_UART_Transmit(&huart2, (const uint8_t *)b, CAPTURE_SAMPLES * 2u, 10000);
  printf("\r\nEND\r\n");
}

void app_init(void) {
  setvbuf(stdout, NULL, _IONBF, 0); /* printf goes out at once */
  PROF_INIT();

  uint32_t sysclk = HAL_RCC_GetSysClockFreq();
  uint32_t div = hdfsdm1_channel3.Init.OutputClock.Divider;
  uint32_t fosr = hdfsdm1_filter0.Init.FilterParam.Oversampling;
  uint32_t iosr = hdfsdm1_filter0.Init.FilterParam.IntOversampling;
  uint32_t pdm = sysclk / div;
  uint32_t fs = pdm / (fosr * iosr);

  printf("\r\nboot ok\r\n");
  printf("SYSCLK = %lu Hz, PDM clock = %lu Hz, fs = %lu Hz (expected %u)\r\n",
         (unsigned long)sysclk, (unsigned long)pdm, (unsigned long)fs,
         FS_HZ);
  if (fs != FS_HZ) {
    printf("WARNING: sample rate mismatch\r\n");
  }
  print_help();
}

void app_loop(void) {
  static uint32_t last_toggle;
  static mic_state_t prev = MIC_IDLE;

  /* LED_1 blinks = alive; LED_2 on while the mic is running. */
  if (HAL_GetTick() - last_toggle >= 500u) {
    last_toggle = HAL_GetTick();
    HAL_GPIO_TogglePin(LED_1_GPIO_Port, LED_1_Pin);
  }

  mic_poll();
  mic_state_t s = mic_state();
  HAL_GPIO_WritePin(LED_2_GPIO_Port, LED_2_Pin,
                    (s == MIC_LISTEN || s == MIC_CAPTURE) ? GPIO_PIN_SET
                                                          : GPIO_PIN_RESET);
  if (s != prev) {
    if (s == MIC_CAPTURE) {
      printf("trigger\r\n");
    } else if (s == MIC_READY) {
      print_capture();
      process();
    } else if (s == MIC_IDLE && prev == MIC_LISTEN) {
      printf("timeout: no clap in 10 s\r\n");
    }
    prev = s;
  }

  int c = uart_getc();
  switch (c) {
  case 'r':
  case 'f':
    if (mic_start(c == 'f')) {
      printf(c == 'r' ? "listening, clap now\r\n" : "recording\r\n");
    } else {
      printf("busy\r\n");
    }
    break;
  case 'd':
    dump();
    break;
  case 'h':
    print_help();
    break;
  default:
    break;
  }
}
