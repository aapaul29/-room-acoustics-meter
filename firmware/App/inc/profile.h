/**
 * @file profile.h
 * @brief Cycle counting with the DWT cycle counter.
 */
#ifndef PROFILE_H_
#define PROFILE_H_

#include "main.h"

#define PROF_INIT()                                                            \
  do {                                                                         \
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;                            \
    DWT->CYCCNT = 0;                                                           \
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;                                       \
  } while (0)
#define PROF_START() uint32_t _t0 = DWT->CYCCNT
#define PROF_STOP() (DWT->CYCCNT - _t0)

#endif /* PROFILE_H_ */
