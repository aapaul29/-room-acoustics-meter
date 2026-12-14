/**
 * @file display.h
 * @brief 4x3 red/green LED matrix on the PBL shield (SPI2 shift registers).
 *
 * Non-blocking: display_tick() runs the animations from the main loop and
 * only sends a new frame over SPI when the image changes.
 */
#ifndef DISPLAY_H_
#define DISPLAY_H_

#include <stdbool.h>
#include <stdint.h>

#include "rating.h"

typedef enum { DISPLAY_VIEW_BAR = 0, DISPLAY_VIEW_BANDS } display_view_t;

void display_init(void);
void display_off(void);
/** Amber dot running around the edge while waiting for the clap. */
void display_listen(void);
/** Red blinking frame for a few seconds (no clap / no result), then off. */
void display_error(void);
/** Show a result; starts in the bar view. Turns off after DISPLAY_HOLD_MS. */
void display_result(const rating_frame_t *bar, const rating_frame_t *bands);
/** Switch between bar and band view (result only). Returns the new view. */
display_view_t display_toggle_view(void);
void display_tick(void);
/** True while something is shown (the MCU must stay awake for it). */
bool display_active(void);

#define DISPLAY_HOLD_MS 60000u

#endif /* DISPLAY_H_ */
