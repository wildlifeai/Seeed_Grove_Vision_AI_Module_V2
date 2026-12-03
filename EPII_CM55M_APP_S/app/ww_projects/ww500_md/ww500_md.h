/*
 * ww500_md.h
 *
 *  Created on: Dec 3, 2020
 *      Author: 902447
 */

#ifndef WW500_MD_H_
#define WW500_MD_H_

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>

#include "FreeRTOS.h"
#include "task.h"

#include "WE2_device.h"
#include "WE2_core.h"
#include "board.h"
#include "if_task.h"

#ifdef __cplusplus
extern "C" {
#endif

/*************************************** Definitions *******************************************/

#if defined(FREERTOS_SECONLY) || \
    defined(FREERTOS_NS) || \
    defined(RTE_CMSIS_RTOS2_FreeRTOS) || \
    defined(RTOS2_FREERTOS_SECONLY) || \
    defined(RTOS2_FREERTOS_NS)
#define __MsToTicks(ms)         (((ms) * configTICK_RATE_HZ) / 1000)
#endif
#if defined(RTE_CMSIS_RTOS2_RTX5) || \
    defined(RTOS2_RTX_SECONLY) || \
    defined(RTOS2_RTX_NS)
#define __MsToTicks(ms)         (((ms) * OS_TICK_FREQ) / 1000)
#endif

#define __QueueSendTicksToWait  __MsToTicks(1000)
#define __QueueRecvTicksToWait  (portMAX_DELAY)

#ifndef configCOMMAND_INT_MAX_OUTPUT_SIZE
// Otherwise in FreeRTOSConfig.h (e.g. as 2048)
    #define configCOMMAND_INT_MAX_OUTPUT_SIZE     WW130_MAX_PAYLOAD_SIZE
#endif

#define NUMBEROFTASKS	5


// For cold boot go soon to sleep. Was 1000 ms until #305 (3 Dec 2026): the app's Update software resets the AI
// processor after installing the first image, and sends the second about 2.5 s after the cold boot. With 1000 ms
// the sleep had already started and the file was refused. Cold boots are rare (power-on, reset), so the cost is small.
#define INACTIVITYTIMEOUTCB 5000
// Use an extended period if the user starts to use the console, for debugging
#define INACTIVITYTIMEOUTCLI 60000

// Define function pointer types
typedef uint16_t (*int_func_ptr)(void);
typedef const char* (*str_func_ptr)(void);

// Structure to allow retrieval of internal state
typedef struct {
	TaskHandle_t	task_id;
	int_func_ptr	getState;
	str_func_ptr 	stateString;
	uint16_t		priority;
} internal_state_t;


// Possible wakeup reasons
typedef enum {
	APP_WAKE_REASON_UNKNOWN,
	APP_WAKE_REASON_COLD,	// Cold boot
	APP_WAKE_REASON_MD,		// Motion detection
	APP_WAKE_REASON_BLE,	// BLE activity
	APP_WAKE_REASON_RADAR,	// Radar motion detection
	APP_WAKE_REASON_TIMER,	// RTC
} APP_WAKE_REASON_E;

int app_main(void);

char * app_get_version_string(void);
char * app_get_board_name_string(void);
char * app_get_camera_string(void);

uint32_t app_getElapsedMs(TickType_t startTime);

void app_onInactivityDetection(void);

// sets a flag so we reset instead of entering DPD
void app_setResetRequest(bool resetPlease);

bool app_getResetRequest(void);

#ifdef __cplusplus
}
#endif

#endif // WW500_MD_H_
