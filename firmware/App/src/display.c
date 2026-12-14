/**
 * @file display.c
 * @brief LED matrix driver and animations (see display.h).
 *
 * Frame format (from the LAB00 self-test / LAB09 golf code): 24 bits, red mask
 * (12 bits) then green mask (12 bits), MSB first over SPI2, then a pulse on
 * MATRIX_RCK latches the shift registers.
 */
#include "display.h"

#include "main.h"

extern SPI_HandleTypeDef hspi2;

typedef enum { MODE_OFF, MODE_LISTEN, MODE_ERROR, MODE_RESULT } disp_mode_t;

#define LISTEN_STEP_MS 100u
#define BLINK_MS       300u
#define ERROR_MS       3000u

static disp_mode_t mode;
static display_view_t view;
static rating_frame_t frames[2]; /* bar, bands */
static uint32_t t_start;
static uint16_t sent_red = 0xFFFFu, sent_green = 0xFFFFu; /* force 1st send */

/* Edge pixels in clockwise order, for the listen animation. */
static const uint8_t ring[] = {0, 1, 2, 3, 7, 11, 10, 9, 8, 4};

static void send(uint16_t red, uint16_t green) {
  if (red == sent_red && green == sent_green) {
    return;
  }
  uint8_t buf[3] = {
      (uint8_t)(red >> 4),
      (uint8_t)(((red & 0xFu) << 4) | ((green >> 8) & 0xFu)),
      (uint8_t)(green & 0xFFu),
  };
  if (HAL_SPI_Transmit(&hspi2, buf, sizeof buf, 10) != HAL_OK) {
    return;
  }
  HAL_GPIO_WritePin(MATRIX_RCK_GPIO_Port, MATRIX_RCK_Pin, GPIO_PIN_SET);
  __NOP(); __NOP(); __NOP(); __NOP(); /* > 50 ns latch pulse */
  HAL_GPIO_WritePin(MATRIX_RCK_GPIO_Port, MATRIX_RCK_Pin, GPIO_PIN_RESET);
  sent_red = red;
  sent_green = green;
}

static void start(disp_mode_t m) {
  mode = m;
  t_start = HAL_GetTick();
  display_tick();
}

void display_init(void) {
  HAL_GPIO_WritePin(MATRIX_RCK_GPIO_Port, MATRIX_RCK_Pin, GPIO_PIN_RESET);
  mode = MODE_OFF;
  send(0, 0);
}

void display_off(void) { start(MODE_OFF); }
bool display_active(void) { return mode != MODE_OFF; }
void display_listen(void) { start(MODE_LISTEN); }
void display_error(void) { start(MODE_ERROR); }

void display_result(const rating_frame_t *bar, const rating_frame_t *bands) {
  frames[DISPLAY_VIEW_BAR] = *bar;
  frames[DISPLAY_VIEW_BANDS] = *bands;
  view = DISPLAY_VIEW_BAR;
  start(MODE_RESULT);
}

display_view_t display_toggle_view(void) {
  if (mode == MODE_RESULT) {
    view = view == DISPLAY_VIEW_BAR ? DISPLAY_VIEW_BANDS : DISPLAY_VIEW_BAR;
    t_start = HAL_GetTick(); /* keep it on a while longer */
    display_tick();
  }
  return view;
}

void display_tick(void) {
  uint32_t t = HAL_GetTick() - t_start;
  bool blink_on = (t / BLINK_MS) % 2u == 0u;

  switch (mode) {
  case MODE_LISTEN: {
    uint16_t m = (uint16_t)(1u << ring[(t / LISTEN_STEP_MS) % sizeof ring]);
    send(m, m);
    break;
  }
  case MODE_ERROR:
    if (t >= ERROR_MS) {
      mode = MODE_OFF;
      send(0, 0);
    } else {
      send(blink_on ? 0x0FFFu : 0u, 0);
    }
    break;
  case MODE_RESULT: {
    if (t >= DISPLAY_HOLD_MS) {
      mode = MODE_OFF;
      send(0, 0);
      break;
    }
    const rating_frame_t *f = &frames[view];
    uint16_t hide = blink_on ? 0u : f->blink;
    send(f->red & (uint16_t)~hide, f->green & (uint16_t)~hide);
    break;
  }
  default:
    send(0, 0);
    break;
  }
}
