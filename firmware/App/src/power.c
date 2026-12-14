/**
 * @file power.c
 * @brief Sleep / Stop 2 handling (see power.h).
 */
#include "power.h"

#include <stdio.h>

#include "main.h"

extern RTC_HandleTypeDef hrtc;
extern UART_HandleTypeDef huart2;
void SystemClock_Config(void); /* main.c */

static volatile power_wake_t wake_src;
static uint32_t last_activity;
static uint32_t stop_ms;
static uint32_t wakes[4];

/* ---- interrupts ---------------------------------------------------------- */

void HAL_RTCEx_WakeUpTimerEventCallback(RTC_HandleTypeDef *h) {
  (void)h;
  if (wake_src == POWER_WAKE_NONE) {
    wake_src = POWER_WAKE_RTC;
  }
}

/* PA3 = USART2 RX. EXTI3 is only unmasked while in Stop 2. No CubeMX handler
 * exists for it (the startup file has a weak default), so it lives here. */
void EXTI3_IRQHandler(void) {
  EXTI->PR1 = EXTI_PR1_PIF3;
  wake_src = POWER_WAKE_UART;
}

/* ---- helpers ------------------------------------------------------------- */

/* Milliseconds since midnight from the RTC (1/250 s resolution). */
static uint32_t rtc_ms(void) {
  RTC_TimeTypeDef t;
  RTC_DateTypeDef d;
  /* After Stop 2 the shadow registers are stale until RSF is set again. */
  __HAL_RTC_WRITEPROTECTION_DISABLE(&hrtc);
  HAL_RTC_WaitForSynchro(&hrtc);
  __HAL_RTC_WRITEPROTECTION_ENABLE(&hrtc);
  HAL_RTC_GetTime(&hrtc, &t, RTC_FORMAT_BIN);
  HAL_RTC_GetDate(&hrtc, &d, RTC_FORMAT_BIN); /* unlocks the shadow regs */
  uint32_t sec = ((uint32_t)t.Hours * 60u + t.Minutes) * 60u + t.Seconds;
  uint32_t sub = (t.SecondFraction - t.SubSeconds) * 1000u / (t.SecondFraction + 1u);
  return sec * 1000u + sub;
}

void power_uart_flush(void) {
  uint32_t t0 = HAL_GetTick();
  while (!__HAL_UART_GET_FLAG(&huart2, UART_FLAG_TC) && HAL_GetTick() - t0 < 20u) {
  }
}

static void enter_stop2(void) {
  HAL_GPIO_WritePin(LED_1_GPIO_Port, LED_1_Pin, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LED_2_GPIO_Port, LED_2_Pin, GPIO_PIN_RESET);
  power_uart_flush();

  wake_src = POWER_WAKE_NONE;
  EXTI->PR1 = EXTI_PR1_PIF3;
  EXTI->IMR1 |= EXTI_IMR1_IM3;
  uint32_t t0 = rtc_ms();

  HAL_SuspendTick();
  HAL_PWREx_EnterSTOP2Mode(PWR_STOPENTRY_WFI);
  /* --- woken up: running on MSI 4 MHz, PLL off --- */
  SystemClock_Config();
  HAL_ResumeTick();

  EXTI->IMR1 &= ~EXTI_IMR1_IM3;
  uint32_t t1 = rtc_ms();
  uint32_t dt = t1 >= t0 ? t1 - t0 : t1 + 86400000u - t0;
  uwTick += dt; /* keep HAL_GetTick() in real time */
  stop_ms += dt;
}

/* ---- API ----------------------------------------------------------------- */

void power_init(void) {
  /* EXTI3 <- port A (PA3), falling edge = UART start bit; masked for now. */
  MODIFY_REG(SYSCFG->EXTICR[0], SYSCFG_EXTICR1_EXTI3, SYSCFG_EXTICR1_EXTI3_PA);
  EXTI->FTSR1 |= EXTI_FTSR1_FT3;
  EXTI->IMR1 &= ~EXTI_IMR1_IM3;
  HAL_NVIC_SetPriority(EXTI3_IRQn, 1, 0);
  HAL_NVIC_EnableIRQ(EXTI3_IRQn);

  /* ck_spre = 1 Hz; counter N wakes every N + 1 s. Runs from now on. */
  HAL_RTCEx_SetWakeUpTimer_IT(&hrtc, POWER_RTC_WAKE_S - 1u,
                              RTC_WAKEUPCLOCK_CK_SPRE_16BITS);
  last_activity = HAL_GetTick();
}

void power_activity(void) { last_activity = HAL_GetTick(); }

power_wake_t power_idle(bool may_stop) {
  if (!may_stop || HAL_GetTick() - last_activity < POWER_AWAKE_MS) {
    HAL_PWR_EnterSLEEPMode(PWR_MAINREGULATOR_ON, PWR_SLEEPENTRY_WFI);
    return POWER_WAKE_NONE;
  }

  static bool was_awake = true;
  if (was_awake) {
    printf("idle: Stop 2 (wake with BTN_UP or any UART byte)\r\n");
  }
  enter_stop2();
  power_wake_t w = wake_src;
  if (w == POWER_WAKE_NONE) {
    /* BTN_UP is handled by the application's EXTI callback. */
    w = POWER_WAKE_BUTTON;
  }
  if (w == POWER_WAKE_UART) {
    power_activity();
  }
  if (w == POWER_WAKE_RTC) {
    /* alive flash, then straight back to Stop 2 */
    HAL_GPIO_WritePin(LED_1_GPIO_Port, LED_1_Pin, GPIO_PIN_SET);
    HAL_Delay(10);
    HAL_GPIO_WritePin(LED_1_GPIO_Port, LED_1_Pin, GPIO_PIN_RESET);
    was_awake = false;
  } else {
    printf("wake: %s\r\n", w == POWER_WAKE_UART ? "uart" : "button");
    was_awake = true;
  }
  wakes[w]++;
  return w;
}

void power_get_stats(power_stats_t *s) {
  s->stop_ms = stop_ms;
  s->awake_ms = HAL_GetTick() - stop_ms;
  s->wakes_rtc = wakes[POWER_WAKE_RTC];
  s->wakes_button = wakes[POWER_WAKE_BUTTON];
  s->wakes_uart = wakes[POWER_WAKE_UART];
}
