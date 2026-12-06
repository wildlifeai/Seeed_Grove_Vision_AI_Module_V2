/*
 * error_log.c
 *
 *  Created on: 2 Dec 2026
 *      Author: Claude, for Charles Palmer
 *
 *  A log of rare faults on the SD card. See error_log.h.
 *
 *  An entry is formatted by the caller into one of a few slots, and the slot number is sent to the
 *  FatFS task, which appends the line and frees the slot. FatFS is not re-entrant here
 *  (FF_FS_REENTRANT is 0), so only the FatFS task may touch the card. If every slot is in use, or the
 *  FatFS task's queue is full, the entry goes to the console only.
 */

/*********************************************** Includes ****************************************************/

#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdbool.h>

#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

#include "printf_x.h"
#include "xprintf.h"

#include "ff.h"
#include "app_msg.h"
#include "error_log.h"
#include "fatfs_task.h"
#include "exif_utc.h"
#include "ww500_md.h"

/*********************************************** Local Defines ***********************************************/

#define ERROR_LOG_SLOTS		4	// entries waiting for the FatFS task

/*********************************************** Local Types *************************************************/

typedef struct {
	volatile bool inUse;
	char line[ERROR_LOG_LINE_LEN];
} errorLogSlot_t;

/*********************************************** External Variables ******************************************/

extern QueueHandle_t xFatTaskQueue;

/*********************************************** Local Variables *********************************************/

static errorLogSlot_t slots[ERROR_LOG_SLOTS];

/*********************************************** Local Function Declarations *********************************/

static int8_t claimSlot(void);

/*********************************************** Local Function Definitions **********************************/

/**
 * @brief Finds a free slot and marks it in use.
 *
 * Safe from any task: the test and the claim are in a critical section.
 *
 * @return the slot number, or -1 if every slot is in use
 */
static int8_t claimSlot(void) {
	int8_t found = -1;

	taskENTER_CRITICAL();
	for (int8_t i = 0; i < ERROR_LOG_SLOTS; i++) {
		if (!slots[i].inUse) {
			slots[i].inUse = true;
			found = i;
			break;
		}
	}
	taskEXIT_CRITICAL();

	return found;
}

/*********************************************** Global Function Definitions *********************************/

/**
 * @brief Prints a fault to the console and queues it for ERRORS.CSV.
 *
 * The entry is a CSV row: the UTC time, the board name, the firmware version (build time), the camera, then the
 * text given in double quotes, as in
 * 2026-12-02T04:50:44Z,WW500_C02,17:45:07 Dec  2 2026,HM0360,"Stuck: IF task in 'I2C RX State' for 30s, ..."
 * The text may contain commas. Any double quote in it is changed to a single quote.
 * Does not wait: if the entry cannot be queued it is printed only.
 *
 * Task context only, not an ISR.
 *
 * @param format printf-style format for the fault text, with no line ending
 * @param ...    values for the format
 */
void errorLog_add(const char *format, ...) {
	char timeString[UTCSTRINGLENGTH];
	rtc_time now;
	char *line;
	size_t used;
	va_list args;
	int8_t slot;
	APP_MSG_T msg;

	// Format straight into the slot, not on the stack: some callers' stacks are small
	slot = claimSlot();
	if (slot < 0) {
		XP_LT_RED;
		xprintf("Error log busy, entry lost: '%s'\n", format);
		XP_WHITE;
		return;
	}
	line = slots[slot].line;

	if ((exif_utc_get_time(&now) != RTC_NO_ERROR) ||
			(exif_utc_time_to_utc_string(&now, timeString, sizeof(timeString)) != RTC_NO_ERROR)) {
		strcpy(timeString, "time-unknown");
	}

	// A CSV row. The fault text is quoted, so it may contain commas. Room is kept for the closing quote
	snprintf(line, ERROR_LOG_LINE_LEN, "%s,%s,%s,%s,\"", timeString, app_get_board_name_string(),
			app_get_version_string(), app_get_camera_string());
	used = strlen(line);

	va_start(args, format);
	vsnprintf(&line[used], ERROR_LOG_LINE_LEN - used - 1, format, args);
	va_end(args);

	// A double quote inside the quoted text would end the field: make it a single quote
	for (char *c = &line[used]; *c != '\0'; c++) {
		if (*c == '"') {
			*c = '\'';
		}
	}
	strcat(line, "\"");

	XP_LT_RED;
	xprintf("Error log: %s\n", line);
	XP_WHITE;

	msg.msg_event = APP_MSG_FATFSTASK_LOG_ERROR;
	msg.msg_data = (uint32_t) slot;
	msg.msg_parameter = 0;

	if (xQueueSend(xFatTaskQueue, (void *) &msg, 0) != pdTRUE) {
		xprintf("FatFS task queue full: error log entry not saved\n");
		slots[slot].inUse = false;
	}
}

/**
 * @brief Appends a queued entry to ERRORS.CSV and frees its slot.
 *
 * Called by the FatFS task only. Writes nothing if the card is not mounted, or the file has reached
 * ERROR_LOG_MAX_BYTES. Writes the header row first if the file is new. Uses an absolute path, so the current
 * directory is not changed.
 *
 * @param slot the slot number from errorLog_add()
 */
void errorLog_write(uint32_t slot) {
	FIL file;
	FRESULT res;
	UINT written;

	if (slot >= ERROR_LOG_SLOTS) {
		return;
	}

	if (!fatfs_mounted()) {
		xprintf("SD card not mounted: error log entry not saved\n");
	}
	else {
		res = f_open(&file, ERROR_LOG_PATH, FA_OPEN_APPEND | FA_WRITE);
		if (res != FR_OK) {
			xprintf("Error %d opening %s\n", res, ERROR_LOG_PATH);
		}
		else {
			if (f_size(&file) >= ERROR_LOG_MAX_BYTES) {
				xprintf("%s is full: entry not saved\n", ERROR_LOG_PATH);
			}
			else {
				res = FR_OK;
				if (f_size(&file) == 0) {
					// A new file: the header row, so a spreadsheet names the columns
					res = f_write(&file, ERROR_LOG_HEADER "\r\n", strlen(ERROR_LOG_HEADER "\r\n"), &written);
				}
				if (res == FR_OK) {
					res = f_write(&file, slots[slot].line, strlen(slots[slot].line), &written);
				}
				if (res == FR_OK) {
					res = f_write(&file, "\r\n", 2, &written);
				}
				if (res != FR_OK) {
					xprintf("Error %d writing %s\n", res, ERROR_LOG_PATH);
				}
				else {
					xprintf("Error log entry saved to %s\n", ERROR_LOG_PATH);
				}
			}
			f_close(&file);
		}
	}

	slots[slot].inUse = false;
}
