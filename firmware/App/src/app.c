/**
 * @file app.c
 * @brief Application main loop.
 *
 * Start a measurement with BTN_UP (PC13, EXTI) or over UART:
 *   r  listen, capture 1.5 s when a clap is detected
 *   f  capture 1.5 s right away (no trigger), for a noise recording
 *   d  dump the last capture: "DUMP <fs> <n> <sum>\r\n", n int16 LE, "\r\nEND\r\n"
 *   v  switch the matrix between bar and band view (also BTN_DOWN)
 *   h  help
 * After each capture both RT60 algorithms run, timed with the DWT counter;
 * the rating goes to the LED matrix. tools/uart_capture.py saves a WAV.
 */
#include "app.h"

#include <stdio.h>

#include "config.h"
#include "display.h"
#include "main.h"
#include "mic.h"
#include "power.h"
#include "profile.h"
#include "rating.h"
#include "rt60.h"

extern DFSDM_Channel_HandleTypeDef hdfsdm1_channel3;
extern DFSDM_Filter_HandleTypeDef hdfsdm1_filter0;
extern UART_HandleTypeDef huart2;

#define DEBOUNCE_MS 250u

static volatile bool btn_up_flag; /* set by the PC13 EXTI interrupt */

static void print_help(void) {
  printf("commands: r = record on clap (or BTN_UP), f = record now, d = dump,"
         " v = bar/band view (or BTN_DOWN), p = power stats, h = help\r\n");
}

/* EXTI callback from HAL_GPIO_EXTI_IRQHandler (stm32l4xx_it.c). */
void HAL_GPIO_EXTI_Callback(uint16_t pin) {
  static uint32_t last;
  if (pin == BTN_UP_Pin && HAL_GetTick() - last >= DEBOUNCE_MS) {
    last = HAL_GetTick();
    btn_up_flag = true;
  }
}

/* BTN_DOWN is polled: true once per press (active low). */
static bool btn_down_pressed(void) {
  static bool was_down;
  static uint32_t last;
  bool down = HAL_GPIO_ReadPin(BTN_DOWN_GPIO_Port, BTN_DOWN_Pin) == GPIO_PIN_RESET;
  bool pressed = down && !was_down && HAL_GetTick() - last >= DEBOUNCE_MS;
  if (down != was_down) {
    last = HAL_GetTick();
    was_down = down;
  }
  return pressed;
}

/* Non-blocking read of one received byte, -1 if none. */
static int uart_getc(void) {
  if (__HAL_UART_GET_FLAG(&huart2, UART_FLAG_ORE)) {
    __HAL_UART_CLEAR_FLAG(&huart2, UART_CLEAR_OREF);
  }
  if (__HAL_UART_GET_FLAG(&huart2, UART_FLAG_RXNE)) {
    power_activity();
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

  rating_src_t src;
  int32_t ms = rating_pick_ms(&s, &b, &src);
  printf("rating: %s", rating_name(rating_class(ms)));
  if (ms >= 0) {
    print_rt(" RT60", ms, true);
    printf(" s from %s", src == RATING_SRC_ALG2 ? "alg2" : "alg1");
  }
  printf("\r\n");
  rating_frame_t bar = rating_bar(ms);
  rating_frame_t bands = rating_bands(&b);
  display_result(&bar, &bands);
}

static void start_measurement(bool force) {
  if (mic_start(force)) {
    printf(force ? "recording\r\n" : "listening, clap now\r\n");
    display_listen();
  } else {
    printf("busy\r\n");
  }
}

static void print_power(void) {
  power_stats_t p;
  power_get_stats(&p);
  uint32_t total = p.awake_ms + p.stop_ms;
  printf("power: awake %lu ms, stop2 %lu ms (%lu.%lu %% of %lu s),"
         " wakes rtc %lu button %lu uart %lu\r\n",
         (unsigned long)p.awake_ms, (unsigned long)p.stop_ms,
         (unsigned long)(total ? (uint64_t)p.stop_ms * 1000u / total / 10u : 0u),
         (unsigned long)(total ? (uint64_t)p.stop_ms * 1000u / total % 10u : 0u),
         (unsigned long)(total / 1000u), (unsigned long)p.wakes_rtc,
         (unsigned long)p.wakes_button, (unsigned long)p.wakes_uart);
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
  display_init();
  power_init();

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
      display_error();
    }
    prev = s;
  }

  display_tick();

  if (btn_up_flag) {
    btn_up_flag = false;
    start_measurement(false);
  }
  if (btn_down_pressed()) {
    display_toggle_view();
  }

  int c = uart_getc();
  switch (c) {
  case 'r':
  case 'f':
    start_measurement(c == 'f');
    break;
  case 'v':
    printf("view: %s\r\n",
           display_toggle_view() == DISPLAY_VIEW_BAR ? "bar" : "bands");
    break;
  case 'd':
    dump();
    break;
  case 'p':
    print_power();
    break;
  case 'h':
    print_help();
    break;
  default:
    break;
  }

  /* Sleep until the next interrupt; Stop 2 if nothing is going on. */
  mic_state_t ms = mic_state();
  bool idle = (ms == MIC_IDLE || ms == MIC_READY) && !display_active() &&
              !btn_up_flag;
  if (power_idle(idle) != POWER_WAKE_NONE) {
    last_toggle = HAL_GetTick(); /* restart the awake blink after a wake */
  }
}
