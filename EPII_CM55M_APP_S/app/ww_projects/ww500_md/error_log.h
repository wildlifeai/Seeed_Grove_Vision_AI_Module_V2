/*
 * error_log.h
 *
 *  Created on: 2 Dec 2026
 *      Author: Claude, for Charles Palmer
 *
 *  A log of rare faults on the SD card, /MANIFEST/ERRORS.CSV, so that the evidence survives a reset
 *  and can be read from a camera collected from the field.
 *
 *  Only faults that never happen in normal running are logged, so the file stays empty on a healthy
 *  camera. Each entry is one CSV row: UTC time, board name, firmware version (build time), camera, then the fault
 *  in double quotes, so the fault text may contain commas. The file opens in a spreadsheet. The FatFS task
 *  writes it, so a caller never waits on the card. The file stops growing at ERROR_LOG_MAX_BYTES.
 *
 *  See _Documentation/development reports/2026-12-02_errorRecovery
 */

#ifndef ERROR_LOG_H_
#define ERROR_LOG_H_

/*********************************************** Includes ****************************************************/

#include <stdint.h>
#include "directory_manager.h"	// ERROR_LOG_FILE and CONFIG_DIR

/*********************************************** Global Defines **********************************************/

#define ERROR_LOG_PATH			CONFIG_DIR "/" ERROR_LOG_FILE	// "/MANIFEST/ERRORS.CSV"
#define ERROR_LOG_HEADER		"UTC time,Board,Build,Camera,Fault"	// the first row, written when the file is created
#define ERROR_LOG_MAX_BYTES		32768	// the file stops growing at this size
#define ERROR_LOG_LINE_LEN		384		// one entry, including the time, board, version and camera

/*********************************************** Global Types ************************************************/

/*********************************************** Global Variables ********************************************/

/*********************************************** Global Function Declarations ********************************/

/** @brief Prints a fault to the console and queues it for ERRORS.CSV. Task context only, not an ISR. */
void errorLog_add(const char *format, ...);

/** @brief Appends a queued entry to ERRORS.CSV. Called by the FatFS task only. */
void errorLog_write(uint32_t slot);

#endif /* ERROR_LOG_H_ */
