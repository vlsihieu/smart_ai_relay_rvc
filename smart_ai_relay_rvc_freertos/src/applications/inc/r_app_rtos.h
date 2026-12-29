#ifndef R_APP_RTOS_H_
#define R_APP_RTOS_H_

#include <stdbool.h>
#include "r_app_config.h"

#ifdef __cplusplus
extern "C" {
#endif

#if (R_APP_USE_FREERTOS == 1)

/** Create Smart AI Relay FreeRTOS tasks/queues and start the scheduler (does not return on success). */
void R_APP_RTOS_Start(void);

/** True when the RTOS scheduler has been started. */
bool R_APP_RTOS_IsStarted(void);

#else

static inline void R_APP_RTOS_Start(void) { /* FreeRTOS disabled */ }
static inline bool R_APP_RTOS_IsStarted(void) { return false; }

#endif

#ifdef __cplusplus
}
#endif

#endif /* R_APP_RTOS_H_ */
