/***********************************************************************************************************************
 * @file r_app_rtos.c
 * @brief FreeRTOS task wiring for Smart AI Relay (Phase 0-2).
 *
 * Phase 0: scheduler bring-up.
 * Phase 1: GUI/App core task owns LVGL + services + rules.
 * Phase 2: AI task owns blocking HuskyLens probe/query/reconnect so UI is not stalled.
 *
 * The RTOS path is enabled with R_APP_USE_FREERTOS == 1 and requires the FreeRTOS kernel + RA6M5 port.
 **********************************************************************************************************************/
#include "r_app_config.h"

#if (R_APP_USE_FREERTOS == 1)

#include "FreeRTOS.h"
#include "task.h"
#include "timers.h"
#include "semphr.h"

#include "r_app_runtime.h"
#include "r_app_rtos.h"
#include "lvgl_port.h"
#include "common_utils.h"

#define R_APP_RTOS_GUI_STACK     (2048U)
#define R_APP_RTOS_AI_STACK      (1024U)
#define R_APP_RTOS_GUI_PRIO      (tskIDLE_PRIORITY + 3U)
#define R_APP_RTOS_AI_PRIO       (tskIDLE_PRIORITY + 2U)

static StaticTask_t s_gui_tcb;
static StackType_t  s_gui_stack[R_APP_RTOS_GUI_STACK];
static StaticTask_t s_ai_tcb;
static StackType_t  s_ai_stack[R_APP_RTOS_AI_STACK];
static volatile bool s_started = false;

static void r_app_gui_task(void * pvParameters)
{
    TickType_t last = xTaskGetTickCount();
    (void) pvParameters;

    for (;;)
    {
        /* Core step handles elapsed time, LVGL, commands, services, rules, UI refresh. */
        R_APP_Runtime_StepCore(R_APP_RUNTIME_STEP_MS);
        vTaskDelayUntil(&last, pdMS_TO_TICKS(R_APP_RUNTIME_STEP_MS));
    }
}

static void r_app_ai_task(void * pvParameters)
{
    (void) pvParameters;

    /* Let GUI render first frame before AI probing. */
    vTaskDelay(pdMS_TO_TICKS(50));

    for (;;)
    {
        R_APP_Runtime_StepAi();
        vTaskDelay(pdMS_TO_TICKS(50)); /* AI step internally paces by poll/reconnect timers */
    }
}

void R_APP_RTOS_Start(void)
{
    if (s_started)
    {
        return;
    }

    s_started = true;

    (void) xTaskCreateStatic(r_app_gui_task,
                             "gui",
                             R_APP_RTOS_GUI_STACK,
                             NULL,
                             R_APP_RTOS_GUI_PRIO,
                             s_gui_stack,
                             &s_gui_tcb);

    (void) xTaskCreateStatic(r_app_ai_task,
                             "ai",
                             R_APP_RTOS_AI_STACK,
                             NULL,
                             R_APP_RTOS_AI_PRIO,
                             s_ai_stack,
                             &s_ai_tcb);

    APP_PRINT("[APP] FreeRTOS scheduler start (GUI+AI tasks)\r\n");
    vTaskStartScheduler();

    /* Scheduler should not return. */
    APP_PRINT("[APP] ERROR: vTaskStartScheduler returned\r\n");
    for (;;)
    {
    }
}

bool R_APP_RTOS_IsStarted(void)
{
    return s_started;
}

/* Static-allocation memory for the kernel idle/timer tasks (configSUPPORT_STATIC_ALLOCATION=1, no heap module). */
#if (configSUPPORT_STATIC_ALLOCATION == 1)
static StaticTask_t s_idle_tcb;
static StackType_t  s_idle_stack[configMINIMAL_STACK_SIZE];

void vApplicationGetIdleTaskMemory(StaticTask_t ** ppxIdleTaskTCBBuffer,
                                   StackType_t ** ppxIdleTaskStackBuffer,
                                   configSTACK_DEPTH_TYPE * pulIdleTaskStackSize)
{
    *ppxIdleTaskTCBBuffer   = &s_idle_tcb;
    *ppxIdleTaskStackBuffer = s_idle_stack;
    *pulIdleTaskStackSize   = (configSTACK_DEPTH_TYPE) configMINIMAL_STACK_SIZE;
}

#if (configUSE_TIMERS == 1)
static StaticTask_t s_timer_tcb;
static StackType_t  s_timer_stack[configTIMER_TASK_STACK_DEPTH];

void vApplicationGetTimerTaskMemory(StaticTask_t ** ppxTimerTaskTCBBuffer,
                                    StackType_t ** ppxTimerTaskStackBuffer,
                                    configSTACK_DEPTH_TYPE * pulTimerTaskStackSize)
{
    *ppxTimerTaskTCBBuffer   = &s_timer_tcb;
    *ppxTimerTaskStackBuffer = s_timer_stack;
    *pulTimerTaskStackSize   = (configSTACK_DEPTH_TYPE) configTIMER_TASK_STACK_DEPTH;
}
#endif
#endif

void vApplicationIdleHook(void)
{
    /* Idle hook is disabled in the generated config; provided to satisfy kernels configured with it enabled. */
}

#else

/* R_APP_USE_FREERTOS == 0: bare-metal path uses r_demo_app.c loop. */

#endif
