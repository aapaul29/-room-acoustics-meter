/**
 * @file app.c
 * @brief Application state machine (IDLE/LISTEN/CAPTURE/PROCESS/DISPLAY).
 *
 * Phase 0: only prints a boot banner with the clock and the sample rate
 * actually configured in the DFSDM, so a wrong divider/FOSR shows up at once.
 */
#include "app.h"

#include <stdio.h>

#include "arm_math.h"
#include "config.h"
#include "main.h"
#include "profile.h"

extern DFSDM_Channel_HandleTypeDef hdfsdm1_channel3;
extern DFSDM_Filter_HandleTypeDef hdfsdm1_filter0;

void app_init(void) {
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

  /* CMSIS-DSP link check: 256-point real FFT init (used by algorithm 2). */
  static arm_rfft_fast_instance_f32 rfft;
  arm_status st = arm_rfft_fast_init_f32(&rfft, 256);
  printf("CMSIS-DSP rfft init: %s\r\n", st == ARM_MATH_SUCCESS ? "ok" : "FAIL");
}

void app_loop(void) {
  HAL_GPIO_TogglePin(LED_1_GPIO_Port, LED_1_Pin);
  HAL_Delay(500);
}
