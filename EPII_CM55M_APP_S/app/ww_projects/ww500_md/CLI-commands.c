/**
 * CLI-commands.c
 *
 * Modified by CGP
 *
 * See CLI-commands.h
 */

/*
	FreeRTOS V8.2.1 - Copyright (C) 2015 Real Time Engineers Ltd.
	All rights reserved

	VISIT http://www.FreeRTOS.org TO ENSURE YOU ARE USING THE LATEST VERSION.

	This file is part of the FreeRTOS distribution.

	FreeRTOS is free software; you can redistribute it and/or modify it under
	the terms of the GNU General Public License (version 2) as published by the
	Free Software Foundation >>!AND MODIFIED BY!<< the FreeRTOS exception.

 ***************************************************************************
	>>!   NOTE: The modification to the GPL is included to allow you to     !<<
	>>!   distribute a combined work that includes FreeRTOS without being   !<<
	>>!   obliged to provide the source code for proprietary components     !<<
	>>!   outside of the FreeRTOS kernel.                                   !<<
 ***************************************************************************

	FreeRTOS is distributed in the hope that it will be useful, but WITHOUT ANY
	WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
	FOR A PARTICULAR PURPOSE.  Full license text is available on the following
	link: http://www.freertos.org/a00114.html

 ***************************************************************************
 *                                                                       *
 *    FreeRTOS provides completely free yet professionally developed,    *
 *    robust, strictly quality controlled, supported, and cross          *
 *    platform software that is more than just the market leader, it     *
 *    is the industry's de facto standard.                               *
 *                                                                       *
 *    Help yourself get started quickly while simultaneously helping     *
 *    to support the FreeRTOS project by purchasing a FreeRTOS           *
 *    tutorial book, reference manual, or both:                          *
 *    http://www.FreeRTOS.org/Documentation                              *
 *                                                                       *
 ***************************************************************************

	http://www.FreeRTOS.org/FAQHelp.html - Having a problem?  Start by reading
	the FAQ page "My application does not run, what could be wrong?".  Have you
	defined configASSERT()?

	http://www.FreeRTOS.org/support - In return for receiving this top quality
	embedded software for free we request you assist our global community by
	participating in the support forum.

	http://www.FreeRTOS.org/training - Investing in training allows your team to
	be as productive as possible as early as possible.  Now you can receive
	FreeRTOS training directly from Richard Barry, CEO of Real Time Engineers
	Ltd, and the world's leading authority on the world's leading RTOS.

	http://www.FreeRTOS.org/plus - A selection of FreeRTOS ecosystem products,
	including FreeRTOS+Trace - an indispensable productivity tool, a DOS
	compatible FAT file system, and our tiny thread aware UDP/IP stack.

	http://www.FreeRTOS.org/labs - Where new FreeRTOS products go to incubate.
	Come and try FreeRTOS+TCP, our new open source TCP/IP stack for FreeRTOS.

	http://www.OpenRTOS.com - Real Time Engineers ltd. license FreeRTOS to High
	Integrity Systems ltd. to sell under the OpenRTOS brand.  Low cost OpenRTOS
	licenses offer ticketed support, indemnification and commercial middleware.

	http://www.SafeRTOS.com - High Integrity Systems also provide a safety
	engineered and independently SIL3 certified version for use in safety and
	mission critical applications that require provable dependability.

	1 tab == 4 spaces!
 */

/*************************************** Includes *******************************************/

/* Modified by Maxim Integrated 26-Jun-2015 to quiet compiler warnings */
#include <string.h>
#include <stdio.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdarg.h>

/* FreeRTOS includes. */
#include "FreeRTOS.h"
#include "FreeRTOSConfig.h"
#include "task.h"
#include "queue.h"
#include "timers.h"
#include "semphr.h"


/* FreeRTOS+CLI includes. */
#include "FreeRTOS_CLI.h"

// Himax board UART driver
#include "hx_drv_uart.h"

#include "hx_drv_rtc.h"
// I2C master driver - used by the vcm (focus lens) command
#include "hx_drv_iic.h"
// Staged camera register table - used by the camreg command
#include "cis_file.h"

// Other includes required by the individual CLI commands here:

#include "xprintf.h"
#include "printf_x.h"

#include "app_msg.h"
#include "if_task.h"
#include "error_log.h"
#include "CLI-commands.h"
#include "fatfs_task.h"
#include "image_task.h"

#include "exif_gps.h"
#include "hx_drv_rtc.h"
#include "hx_drv_scu_export.h"

#include "hx_drv_scu.h"
#include "sleep_mode.h"

#include "sleep_mode.h"
#include "exif_utc.h"
#include "hx_drv_rtc.h"
#include "ww500_md.h"
#include "xip_manager.h"
#include "xip_state.h"
#include "rtc_cal.h"
#include "camera_switch.h"
#include "hm0360_md.h"
#include "lightSensor.h"

#include "barrier.h"
#include "cisdp_sensor.h"
#include "preview.h"

#include "inactivity.h"
#include "watchdog.h"

#include "ledFlash.h"

#include "cvapp.h"
#include "common_config.h"
#include "selfTest.h"
#include "ff.h"

/*************************************** Definitions *******************************************/

#define USEQUEUE

/* Array sizes */

#define CLI_TASK_QUEUE_LEN 10

#define NUMRXCHARACTERS 1

#define CLIFILELEN (1024)

// Used to indicate that a buffer contains a string
#define NOTBINARY -1

// Longest wait, in ms, for xI2CTxSemaphore before a reply to the BLE processor is sent anyway. A message normally
// holds it until the BLE processor reads it, or the IF task's no-read timeout (MISSINGMASTERTIME, 4 s) gives it up.
// Longer than that means the semaphore was lost: waiting for ever left the CLI task, console and I2C commands
// dead, and the device never slept (field hang, 2 Dec 2026).
// 6 s, not 10 s: the BLE processor gives up on a reply after 10 s (AI_RESPONSE_TIMEOUT_MS in ww-hardware), and on the
// bench a reply after a 10 s wait arrived only 50 ms before that and was still counted as a failure (2 Dec 2026)
#define I2C_TX_WAIT_MS	6000

/*************************************** External variables *******************************************/

// These are the handles for the input queues of the two tasks. So we can send them messages
extern QueueHandle_t xIfTaskQueue;
extern QueueHandle_t xFatTaskQueue;
extern QueueHandle_t xImageTaskQueue;

extern internal_state_t internalStates[NUMBEROFTASKS];
// Number of internalStates[] entries actually populated in app_main() - NUMBEROFTASKS
// is just the array's capacity (sized to include the optional, usually-compiled-out
// timer task), not a count of what's really there.
extern uint8_t numTasksRegistered;

// GPS location of device can be set by this file
extern GPS_Coordinate exif_gps_deviceLat;
extern GPS_Coordinate exif_gps_deviceLon;
extern GPS_Altitude exif_gps_deviceAlt;

extern Barrier_t startupBarrier;  // Object that calls a function when all tasks are ready

/*************************************** Local variables *******************************************/

// Task ID
// This is the handle of the CmdLineTask and is used by the UART callback vCmdLineTask_cb()
// to wake up the task, when a character arrives

TaskHandle_t cli_task_id;
QueueHandle_t xCliTaskQueue;

// Why we are awake. Used to refuse captures after a cold boot - see captureRefused()
static APP_WAKE_REASON_E woken;

// Strings for expected messages. Values must match Messages directed to Task 2 in app_msg.h
const char *cliTaskEventString[APP_MSG_CLITASK_LAST - APP_MSG_CLITASK_FIRST] = {
	"Console Char",
	"I2C String",
	"Disk Write Complete",
	"Disk Read Complete"
};

// One byte more than the longest line, for the terminating NUL written when Enter arrives (#250)
static char cliInBuffer[CLI_CMD_LINE_BUF_SIZE + 1];	/* Buffer for input */
static char cliOutBuffer[WW130_MAX_PAYLOAD_SIZE]; /* Buffer for output */

static bool processingWW130Command;

// What the CLI task is doing, for 'states' and the IF task's stuck summary (2 Dec 2026). A string constant
static const char * cliState = "Idle";

// 'simfault noreply': the next command from the BLE processor gets no reply
static bool simNoReply = false;

// These for disk operation - probably only for testing?
static fileOperation_t fileOp;
static char fName[FNAMELEN];
static char fContents[CLIFILELEN]; // just for testing

// For binary responses this is set to a value between 0 and WW130_MAX_PAYLOAD_SIZE
// For string responses this is set to -1
int16_t binaryLength;

// These for the RP3 staged regsiter settings

// Register writes staged by the 'camreg' command live in cis_file.c, which loads them
// from CAMERA_EXTRA_FILE at every sensor init (so they survive DPD cycles and reboots).
// This command edits that table and re-saves the file.
static char camRegFileName[] = CAMERA_EXTRA_FILE;
static fileOperation_t camRegFileOp;

// True while a camreg save is queued/being written by the fatfs_task. Guards
// camRegFileOp against being overwritten before the previous write completes.
// Cleared when APP_MSG_CLITASK_DISK_WRITE_COMPLETE arrives.
static volatile bool camRegWritePending = false;

/*************************************** Local routine prototypes  *************************************/

// The task code.
static void vCmdLineTask(void *pvParameters);

// UART ISR callback.
static void vCmdLineTask_cb(void);

// Register the CLI commands.
static void vRegisterCLICommands(void);

/*
 * Defines a command that returns a table showing the state of each task at the
 * time the command is called.
 */
static BaseType_t prvTaskStatsCommand(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);

/*
 * Defines a command that returns a table showing the
 * WW-defined state
 */
static BaseType_t prvTaskStateCmd(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);

// Force an assert and backtrace
static BaseType_t prvAssert(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);

// Force a reset
static BaseType_t prvReset(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);

// Enter Deep Power Down
static BaseType_t prvDpd(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);
static BaseType_t prvHardFault(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);
static BaseType_t prvWdt(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);
static BaseType_t prvFreeze(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);

// Report of some status
static BaseType_t prvStatus(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);

// Report, or clear, the "BLE processor unresponsive" flag (see if_task.c, BLE_PROBE_TIME)
static BaseType_t prvBle(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);

// Test the error diagnostics: write a message to ERRORS.CSV, or simulate a fault (2026-12-02_errorRecovery)
static BaseType_t prvSimFault(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);

// Pulse PA0
static BaseType_t prvI2C(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);

static BaseType_t prvEnable(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);
static BaseType_t prvDisable(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);
static BaseType_t prvGetUtc(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);
static BaseType_t prvPrintRTCN(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);
static BaseType_t prvSetUtc(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);
static BaseType_t prvExifUtcTests(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);
static BaseType_t prvWriteFile(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);
static BaseType_t prvReadFile(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);
static BaseType_t prvNnFiles(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);
static BaseType_t prvSend(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);
static BaseType_t prvCapture(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);
static BaseType_t prvInterval(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);
// Live image preview streaming over the console UART (see preview.c)
static BaseType_t prvPreview(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);
static BaseType_t prvSetgps(char *pcWriteBuffer, size_t writeBufferLen, const char *pcCommandString);
static BaseType_t prvGetgps(char *writeBuffer, size_t writeBufferLen, const char *commandString);
static BaseType_t prvSetdid(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);
static BaseType_t prvGetdid(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);
static BaseType_t prvExifGpsTests(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);
static BaseType_t prvLoadModel(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);
static BaseType_t prvEraseModel(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);
static BaseType_t prvGetSelfTest(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);
static BaseType_t prvSdUsed(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);

static BaseType_t prvSetOpParam(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);
static BaseType_t prvGetOpParam(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);

static BaseType_t prvFormatCommand( char * pcWriteBuffer, size_t xWriteBufferLen, const char * pcCommandString );


// In the RP builds too, where the HM0360 is the motion detector (issue #211, 2 Oct 2026)
#if defined(USE_HM0360) || defined(USE_HM0360_MD)
static BaseType_t prvMd(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) ;
static BaseType_t prvReinitHM0360(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) ;
#endif // defined(USE_HM0360) || defined(USE_HM0360_MD)

// A few commands to make the AI processor consistent with the MKL62BA
static BaseType_t prvVer(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);
static BaseType_t prvCamera(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);

// On-demand light-sensor check for bench tuning - see light_sensor.md §6.4
static BaseType_t prvLight(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);

// Camera sensor register access for field/bench tuning (exposure, gain, white balance etc.)
static BaseType_t prvCamReg(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);
#ifdef USE_RP3
// Focus lens (VCM) control - only the RP v3 camera module has a focus actuator
static BaseType_t prvVcm(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);
#endif // USE_RP3

// Day/night dual-image camera switching (see camera_switch.c)
static BaseType_t prvSlots(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);
static BaseType_t prvXipState(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);
static BaseType_t prvRtcCal(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);
static BaseType_t prvSwitchSlot(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);

#ifdef WW500_C00
static BaseType_t prvLedFlash(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString);
#endif //  WW500_C00

static void processSingleCharacter(char rxChar);
static void processCommand(char *rxString);
static void waitForSettingsIfNeeded(const char *rxString);
static bool startsWith(char *a, const char *b);

/********************************** Structures that define CLI commands  *************************************/

/* Structure that defines the "ps" command line command. */
static const CLI_Command_Definition_t xTaskStats = {
	"ps", /* The command string to type. */
	"ps:\r\n Displays a table showing the state of each FreeRTOS task\r\n",
	prvTaskStatsCommand, /* The function to run. */
	0					 /* No parameters are expected. */
};

/* Structure that defines the "state" command line command. */
static const CLI_Command_Definition_t xTaskState = {
	"states", /* The command string to type. */
	"states:\r\n Displays a table showing the internal states of WW tasks\r\n",
	prvTaskStateCmd, /* The function to run. */
	0				 /* No parameters are expected. */
};

/* Structure that defines the "assert" command line command. */
static const CLI_Command_Definition_t xAssert = {
	"assert", /* The command string to type. */
	"assert:\r\n Forces an assert error\r\n",
	prvAssert, /* The function to run. */
	0		   /* No parameters are expected. */
};

/* Structure that defines the "reset" command line command. */
static const CLI_Command_Definition_t xReset = {
	"reset", /* The command string to type. */
	"reset:\r\n Forces a reset\r\n",
	prvReset, /* The function to run. */
	0		  /* No parameters are expected. */
};

/* Structure that defines the "dpd" command line command. */
static const CLI_Command_Definition_t xDpd = {
	"dpd", /* The command string to type. */
	"dpd:\r\n Enter Deep Power Down\r\n",
	prvDpd, /* The function to run. */
	0		  /* No parameters are expected. */
};

/* Structure that defines the "wdt" command line command. */
static const CLI_Command_Definition_t xWdt = {
	"wdt", /* The command string to type. */
	"wdt <0|1>:\r\n Stop (0) or start (1) the awake watchdog, until the next boot. For testing\r\n",
	prvWdt, /* The function to run. */
	1		  /* One parameter expected */
};

/* Structure that defines the "freeze" command line command. */
static const CLI_Command_Definition_t xFreeze = {
	"freeze", /* The command string to type. */
	"freeze:\r\n Mask interrupts and loop for ever, to test the awake watchdog (the processor resets)\r\n",
	prvFreeze, /* The function to run. */
	0		  /* No parameters are expected. */
};

/* Structure that defines the "hardfault" command line command. */
static const CLI_Command_Definition_t xHardFault = {
	"hardfault", /* The command string to type. */
	"hardfault:\r\n Forces a hard fault, to test the fault handler (the processor resets)\r\n",
	prvHardFault, /* The function to run. */
	0		  /* No parameters are expected. */
};

/* Structure that defines the "status" command line command. */
static const CLI_Command_Definition_t xStatus = {
	"status", /* The command string to type. */
	"status:\r\n Send a status report\r\n",
	prvStatus, /* The function to run. */
	0		   /* No parameters expected */
};

/* Structure that defines the "ble" command line command. */
static const CLI_Command_Definition_t xBle = {
	"ble", /* The command string to type. */
	"ble [clear]:\r\n Reports whether the BLE processor is treated as unresponsive (it did not read the first message), or clears that\r\n",
	prvBle, /* The function to run. */
	-1		/* Zero or one parameter */
};

/* Structure that defines the "simfault" command line command. */
static const CLI_Command_Definition_t xSimFault = {
	"simfault", /* The command string to type. */
	"simfault log [message] | crc | sem | noreply:\r\n"
	" Test the error diagnostics. One of:\r\n"
	"  log [message]  Write the message (or a standard test message) to /MANIFEST/ERRORS.CSV now\r\n"
	"  crc            The next 'AI' command from the BLE processor is treated as corrupted: ignored, no reply, logged\r\n"
	"  sem            The next reply to the BLE processor does not release the I2C TX semaphore,\r\n"
	"                 so the reply after that waits 6 s, is sent anyway and is logged\r\n"
	"  noreply        The next 'AI' command from the BLE processor gets no reply: the AI processor hangs awake,\r\n"
	"                 as in the field hang of 2 Dec 2026. Logged as stuck after 30 s. Only a reset ends it\r\n",
	prvSimFault, /* The function to run. */
	-1		/* One parameter, then any number of words for 'log' */
};

/* Structure that defines the "ver" command line command. */
static const CLI_Command_Definition_t xVer = {
	"ver", /* The command string to type. */
	"ver:\r\n Report software version\r\n",
	prvVer, /* The function to run. */
	0		   /* No parameters expected */
};

/* Structure that defines the "camera" command line command. */
static const CLI_Command_Definition_t xCamera = {
	"camera", /* The command string to type. */
	"camera:\r\n Report main camera type\r\n",
	prvCamera, /* The function to run. */
	0		   /* No parameters expected */
};

/* Structure that defines the "xipstate" command line command. */
static const CLI_Command_Definition_t xXipState = {
	"xipstate", /* The command string to type. */
	"xipstate [test]:\r\n Show the saved-state records in flash. 'xipstate test' runs the bench test of the fast-start sector\r\n",
	prvXipState, /* The function to run. */
	-1		   /* Variable number of parameters */
};

/* Structure that defines the "rtccal" command line command. */
static const CLI_Command_Definition_t xRtcCal = {
	"rtccal", /* The command string to type. */
	"rtccal [measure | on | off]:\r\n Show the RTC calibration (the RC32K clock's error against the crystal, kept in the board record and used to correct the sleep). 'measure' measures now (busy up to 3 s), 'off' stops the correction, 'on' restores it\r\n",
	prvRtcCal, /* The function to run. */
	-1		   /* Variable number of parameters */
};

/* Structure that defines the "slots" command line command. */
static const CLI_Command_Definition_t xSlots = {
	"slots", /* The command string to type. */
	"slots:\r\n Report the active firmware slot and the camera variant in each slot\r\n",
	prvSlots, /* The function to run. */
	0		   /* No parameters expected */
};

/* Structure that defines the "switchslot" command line command. */
static const CLI_Command_Definition_t xSwitchSlot = {
	"switchslot", /* The command string to type. */
	"switchslot:\r\n Boot the firmware in the other slot (day/night camera change)."
	"\r\n The device resets when it next sleeps\r\n",
	prvSwitchSlot, /* The function to run. */
	0		   /* No parameters expected */
};

/* Structure that defines the "light" command line command. */
static const CLI_Command_Definition_t xLight = {
	"light", /* The command string to type. */
	"light:\r\n Take a fresh light-sensor reading and report the AE value and dark/bright state\r\n",
	prvLight, /* The function to run. */
	0		   /* No parameters expected */
};

/* Structure that defines the "enable" command line command. */
static const CLI_Command_Definition_t xEnable = {
	"enable", /* The command string to type. */
	"enable:\r\n Enable camera\r\n",
	prvEnable, /* The function to run. */
	0		   /* No parameters expected */
};

/* Structure that defines the "disable" command line command. */
static const CLI_Command_Definition_t xDisable = {
	"disable", /* The command string to type. */
	"disable:\r\n Disable camera\r\n",
	prvDisable, /* The function to run. */
	0			/* No parameters expected */
};


/* Structure that defines the "getutc" command line command. */
static const CLI_Command_Definition_t xGetUtc = {
	"getutc", /* The command string to type. */
	"getutc:\r\n Print time as a UTC string\r\n",
	prvGetUtc, /* The function to run. */
	0			/* No parameters expected */
};

/* Structure that defines the "setutc" command line command. */
static const CLI_Command_Definition_t xSetUtc = {
	"setutc", /* The command string to type. */
	"setutc <utcString>:\r\n Set time from UTC string like '2025-03-21T09:05:00Z'\n",
	prvSetUtc, /* The function to run. */
	1			/* No parameters expected */
};

/* Structure that defines the "utctests" command line command. */
static const CLI_Command_Definition_t xUtcTests = {
	"utctests", /* The command string to type. */
	"utctests:\r\n Runs exif_utc tests\n",
	prvExifUtcTests, /* The function to run. */
	0			/* No parameters expected */
};


/* Structure that defines the "time" command line command. */
static const CLI_Command_Definition_t xTimeN = {
	"testtime", /* The command string to type. */
	"testtime <n> <m>:\r\n Print time as a UTC string - <n> times with <m>s interval\r\n",
	prvPrintRTCN, /* The function to run. */
	2			/* No parameters expected */
};

#ifdef WW500_C00
/* Structure that defines the "flash" command line command. */
static const CLI_Command_Definition_t xLedFlash = {
	"flash", /* The command string to type. */
	"flash <n> <m>:\r\n Flash LED at brightness <n> for <m>ms \r\n",
	prvLedFlash, /* The function to run. */
	2			/* No parameters expected */
};

#endif // WW500_C00

/* structure that defines the "setgps: command line command */
static const CLI_Command_Definition_t xSetGps = {
    "setgps",
    "setgps \"<gps_string>\": Set GPS data from a formatted string. Replace spaces with '_'\r\n",
    prvSetgps,
    1 // Number of expected parameters
};

/* structure that defines the "getgps: command line command */
static const CLI_Command_Definition_t xGetGps = {
    "getgps",
    "getgps: Get device GPS location\r\n",
    prvGetgps,
    0 // Number of expected parameters
};

/* structure that defines the "setdid" command line command */
static const CLI_Command_Definition_t xSetDid = {
    "setdid",
    "setdid <uuid>:\r\n Set deployment ID UUID string (xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx)\r\n",
    prvSetdid,
    1 // One parameter expected
};

/* structure that defines the "getdid" command line command */
static const CLI_Command_Definition_t xGetDid = {
    "getdid",
    "getdid:\r\n Get current deployment ID UUID string\r\n",
    prvGetdid,
    0 // No parameters expected
};

/* Structure that defines the "gpstests" command line command. */
static const CLI_Command_Definition_t xGpsTests = {
	"gpstests", /* The command string to type. */
	"gpstests:\r\n Runs exif_gps tests\n",
	prvExifGpsTests, /* The function to run. */
	0			/* No parameters expected */
};

/* Structure that defines the "loadmodel" command line command. */
static const CLI_Command_Definition_t xLoadModel = {
	"loadmodel", /* The command string to type. */
	"loadmodel <ID> <version>:\r\n Specify NN model to load from SD card (e.g., loadmodel 12 34 loads 21V34.TFL).\n",
	prvLoadModel, /* The function to run. */
	2			  /* Two parameters expected */
};

/* Structure that defines the "erasemodel" command line command. */
static const CLI_Command_Definition_t xEraseModel = {
	"erasemodel", /* The command string to type. */
	"erasemodel:\r\n Erases model from flash\n",
	prvEraseModel, /* The function to run. */
	0			  /* No parameters expected */
};


/* Structure that defines the "i2c" command line command. */
static const CLI_Command_Definition_t xI2C = {
	"i2c", /* The command string to type. */
	"i2c <address>:\r\n Check for I2C device at <address> (7-bit, decimal)\r\n",
	prvI2C, /* The function to run. */
	1		/* One parameter expected */
};

/* Structure that defines the "camreg" command line command. */
static const CLI_Command_Definition_t xCamReg = {
	"camreg", /* The command string to type. */
	"camreg <addr> [<val>]:\r\n Read or write a camera sensor register (hex values)."
	"\r\n Writes are saved and re-applied at every sensor init."
	"\r\n 'camreg list' shows saved writes. 'camreg clear' removes them\r\n",
	prvCamReg, /* The function to run. */
	-1		   /* Variable number of parameters */
};

#ifdef USE_RP3
/* Structure that defines the "vcm" command line command. */
static const CLI_Command_Definition_t xVcm = {
	"vcm", /* The command string to type. */
	"vcm <position>:\r\n Set focus lens position (0-1023, 0 = infinity)."
	"\r\n 'vcm probe' checks the focus actuator is present. Camera must be powered\r\n",
	prvVcm, /* The function to run. */
	1		/* One parameter expected */
};
#endif // USE_RP3

/* Structure that defines the "writefile" command line command. */
static const CLI_Command_Definition_t xWriteFile = {
	"writefile", /* The command string to type. */
	"writefile <fileName>:\r\n Write test data to <fileName>\r\n",
	prvWriteFile, /* The function to run. */
	1			  /* One parameter expected */
};

/* Structure that defines the "readfile" command line command. */
static const CLI_Command_Definition_t xReadFile = {
	"readfile", /* The command string to type. */
	"readfile <fileName>:\r\n Read from <fileName>\r\n",
	prvReadFile, /* The function to run. */
	1			 /* One parameter expected */
};

/* Structure that defines the "send" command line command. */
static const CLI_Command_Definition_t xSend = {
	"send", /* The command string to type. */
	"send <numBytes>:\r\n Send <numBytes> characters to the WW130\r\n",
	prvSend, /* The function to run. */
	1		 /* One parameter expected */
};

/* Structure that defines the "capture" command line command. */
static const CLI_Command_Definition_t xCapture = {
	"capture", /* The command string to type. */
	"capture <numCaptures> <timerDelay>:\r\n Capture <numCaptures> images at interval of <timerDelay> milliseconds\r\n",
	prvCapture, /* The function to run. */
	2			/* Two parameters expected */
};

/* Structure that defines the "interval" command line command. */
static const CLI_Command_Definition_t xInterval = {
	"interval", /* The command string to type. */
	"interval <timerDelay>:\r\n Change the interval (ms) of the capture in progress, from its next image\r\n",
	prvInterval, /* The function to run. */
	1			/* One parameter expected */
};

/* Structure that defines the "preview" command line command. */
static const CLI_Command_Definition_t xPreview = {
	"preview", /* The command string to type. */
	"preview <mode>:\r\n Live image preview on the console UART. 0=off, 1=stream (skip SD save), 2=stream+save.\r\n Then use 'capture <n> <ms>' to stream frames. View with _Tools/live_view.py\r\n",
	prvPreview, /* The function to run. */
	1			/* One parameter expected */
};

/* Structure that defines the "nnfiles" command line command. */
static const CLI_Command_Definition_t xNnFiles = {
	"nnfiles", /* The command string to type. */
	"nnfiles <folder> [first]:\r\n Run the loaded model on <folder>/F0001.BIN, F0002.BIN... (raw 640x480 grayscale frames on the SD card)\r\n and write <folder>/RESULTS.CSV. See _Documentation/nn_files_bench.md\r\n",
	prvNnFiles, /* The function to run. */
	-1			/* One or two parameters */
};

/* Structure that defines the "setop" command line command. */
static const CLI_Command_Definition_t xSetOpParam = {
	"setop", /* The command string to type. */
	"setop <index> <value>:\r\n Set Operational Parameter <index> to <value>\r\n",
	prvSetOpParam, /* The function to run. */
	2			/* Two parameters expected */
};

/* Structure that defines the "getop" command line command. */
static const CLI_Command_Definition_t xGetOpParam = {
	"getop", /* The command string to type. */
	"getop <index>:\r\n Get Operational Parameter <index> -1 for all\r\n",
	prvGetOpParam, /* The function to run. */
	1			/* One parameter expected */
};

/* Structure that defines the "selftest" command line command. */
static const CLI_Command_Definition_t xGetSelfTest = {
	"selftest", /* The command string to type. */
	"selftest:\r\n Get Self Test bits\r\n",
	prvGetSelfTest, /* The function to run. */
	0			/* No parameters expected */
};

// Registered here, not with the SD card commands in CLI-FATFS-commands.c, so it answers when there is no card
static const CLI_Command_Definition_t xSdUsed = {
	"sdused", /* The command string to type. */
	"sdused:\r\n % of the SD card used (0-100, 255 = unknown or no card)\r\n",
	prvSdUsed, /* The function to run. */
	0			/* No parameters expected */
};


/* Structure that defines the 'format' command. */
static const CLI_Command_Definition_t xFormat = {
    "format",
    "format:\r\n Formats the SD card as FAT32. Run twice to confirm — operation takes several seconds.\r\n",
    prvFormatCommand,
    0
};

/**
 * Format the SD card as FAT32.
 *
 * Must be run twice: the first invocation prints a warning and arms the command;
 * the second invocation performs the format.  This prevents accidental data loss.
 * After a successful format the card must be remounted — reboot to do so.
 *
 * See https://elm-chan.org/fsw/ff/doc/mkfs.html
 */
static BaseType_t prvFormatCommand( char * pcWriteBuffer,
                                    size_t xWriteBufferLen,
                                    const char * pcCommandString ) {
    static bool armed = false;

    if (!armed) {
        armed = true;
        cli_append(&pcWriteBuffer, &xWriteBufferLen,
                   "WARNING: all data on the SD card will be erased.\r\n"
                   "Run 'format' again to confirm. This will take several seconds.");
        return pdFALSE;
    }

    armed = false;

    /* Static to avoid allocating 1 KB on the CLI task stack. */
    static uint8_t work[FF_MAX_SS * 2];

    MKFS_PARM mkfs_params = {
        .fmt     = FM_FAT32,
        .n_fat   = 2,    /* Two FAT tables — standard for FAT32 */
        .align   = 0,    /* Auto-align */
        .au_size = 0,    /* Default cluster size */
        .n_root  = 512   /* Ignored for FAT32 */
    };

    FRESULT res = f_mkfs("0:", &mkfs_params, work, sizeof(work));

    if (res) {
        cli_append(&pcWriteBuffer, &xWriteBufferLen, "Format failed (FRESULT %d).", res);
    } else {
        cli_append(&pcWriteBuffer, &xWriteBufferLen, "Formatted OK. Reboot to remount.");
    }
    return pdFALSE;
}


#if defined(USE_HM0360) || defined(USE_HM0360_MD)
/* Structure that defines the "md" command line command. */
static const CLI_Command_Definition_t xMd = {
	"md", /* The command string to type. */
	"md <sensitivity>:\r\n Set sensitivity (values 1, 2, 3 = low, med, high). 'setop 11 0' switches MD off\r\n",
	prvMd, /* The function to run. */
	1		 /* One parameter expected */
};

/* Structure that defines the "inithm0360" command line command. */
static const CLI_Command_Definition_t xReinitHM0360 = {
	"inithm0360", /* The command string to type. */
	"inithm0360:\r\n Reinitialise HM0360\r\n",
	prvReinitHM0360, /* The function to run. */
	0			/* No parameters expected */
};

#endif // defined(USE_HM0360) || defined(USE_HM0360_MD)

/********************************** Private Functions - for CLI commands *************************************/

// One of these commands for each activity invoked by the CLI


// Print the task list and some stats
static BaseType_t prvTaskStatsCommand(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString)
{
	const char *const pcHeader = "Task          State  Priority  Stack	#\r\n************************************************\r\n";

	/* Remove compile time warnings about unused parameters, and check the
	write buffer is not NULL.  NOTE - for simplicity, this example assumes the
	write buffer length is adequate, so does not check for buffer overflows. */
	(void)pcCommandString;
	(void)xWriteBufferLen;
	configASSERT(pcWriteBuffer);

	/* Generate a table of task stats. */

	strcpy(pcWriteBuffer, pcHeader);
	vTaskList(pcWriteBuffer + strlen(pcHeader));

	/* There is no more data to return after this single string, so return pdFALSE. */
	return pdFALSE;
}

// Displays a table showing the internal states of WW tasks
// This function has hard-coded calls to functions within the tasks themselves,
// So must be updated to reflect the actual tasks and functions in use.
static BaseType_t prvTaskStateCmd(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	const char *const pcHeader = "Task  State #    State Name	Priority\r\n*************************************";
	static bool listing = false;
	static uint8_t i = 0;

	if (!listing) { // Do this the first time through
		listing = true;
		strcpy(pcWriteBuffer, pcHeader);
		// Return for the task details one at a time
		return pdTRUE;
	}

	if (i < numTasksRegistered) {
		// for some reason this returns 0 always, so no point in printing it:
		// uxTaskGetTaskNumber(internalStates[i].task_id)
		snprintf(pcWriteBuffer, xWriteBufferLen, "%s\t%d\t%s\t%d",
								  pcTaskGetTaskName(internalStates[i].task_id),
								  (int)internalStates[i].getState(),
								  internalStates[i].stateString(),
								  internalStates[i].priority);
		i++;
	}

	if (i == numTasksRegistered) {
		// Done. reset static variables
		listing = false;
		i = 0;
		return pdFALSE;
	}
	else {
		// Return for more
		return pdTRUE;
	}
}

//// Set or clear a boolean called verbose (not used at the moment, but could be!
// static BaseType_t prvVerbose( char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString ) {
//	const char *pcParameter;
//	BaseType_t lParameterStringLength;
//
//	/* Get parameter */
//	pcParameter = FreeRTOS_CLIGetParameter(pcCommandString, 1, &lParameterStringLength);
//	if (pcParameter != NULL) {
//		if (pcParameter[0] == '0') {
//			verbose = false;
//			cli_append(&pcWriteBuffer, &xWriteBufferLen, "Verbose is off\r\n");
//		} else if (pcParameter[0] == '1') {
//			cli_append(&pcWriteBuffer, &xWriteBufferLen, "Verbose is on\r\n");
//			verbose = true;
//		} else {
//			cli_append(&pcWriteBuffer, &xWriteBufferLen, "Must supply 0 (Disable) or 1 (Enable)\r\n");
//		}
//	} else {
//		cli_append(&pcWriteBuffer, &xWriteBufferLen, "Must supply 0 (Disable) or 1 (Enable)\r\n");
//	}
//
//	return pdFALSE;
// }

static BaseType_t prvAssert(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString)
{

	/* Remove compile time warnings about unused parameters, and check the
	write buffer is not NULL.  NOTE - for simplicity, this example assumes the
	write buffer length is adequate, so does not check for buffer overflows. */
	(void)pcCommandString;
	(void)xWriteBufferLen;
	configASSERT(pcWriteBuffer);

	xprintf("Forcing error:\r\n");
	configASSERT(xWriteBufferLen == 1235); // call if argument is false. Called if configASSERT is defined

	/* There is no more data to return after this single string, so return pdFALSE. */
	return pdFALSE;
}

// Resets the device
static BaseType_t prvReset(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {

	(void)pcCommandString;
	(void)xWriteBufferLen;
	configASSERT(pcWriteBuffer);

	cli_append(&pcWriteBuffer, &xWriteBufferLen, "Forcing reset soon.");

	app_setResetRequest(true);	// sets a flag so we reset immediately instead of entering DPD

	/* There is no more data to return after this single string, so return pdFALSE. */
	return pdFALSE;
}

// Enter Deep Power Down
static BaseType_t prvDpd(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	(void)pcCommandString;
	(void)xWriteBufferLen;
	configASSERT(pcWriteBuffer);

	cli_append(&pcWriteBuffer, &xWriteBufferLen, "Forcing DPD by clearing inactivity period");
	inactivity_setPeriod(1);	// small number > 0

	// There is no more data to return after this single string, so return pdFALSE.
	return pdFALSE;
}

/**
 * Forces a hard fault, to test the fault handler
 *
 * HardFault_Handler() in hardfault_handler.c should print a report and then reset the processor
 * with the watchdog. Expect a cold boot about a second later.
 *
 * There is no reply, as the processor resets before one can be sent.
 */
static BaseType_t prvHardFault(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	(void)pcCommandString;
	(void)xWriteBufferLen;
	configASSERT(pcWriteBuffer);

	xprintf("Forcing a hard fault. Expect a fault report, then a reset.\n");

	// An undefined instruction gives a usage fault. With interrupts masked the usage fault can't be taken,
	// so it becomes a hard fault (as happens when a fault occurs inside an interrupt handler).
	__asm volatile (
			"cpsid i    \n"
			"udf   #255 \n"
	);

	// Not reached
	return pdFALSE;
}

/**
 * Stops or starts the awake watchdog (watchdog.c), for testing
 *
 * Parameter: 0 to stop it, 1 to start it.
 *
 * The watchdog is started at every boot, so stopping it only lasts until the next boot.
 * Use this to compare power consumption with and without it.
 */
static BaseType_t prvWdt(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	const char *pcParameter;
	BaseType_t xParameterStringLength;

	pcParameter = FreeRTOS_CLIGetParameter(pcCommandString, 1, &xParameterStringLength);
	if ((pcParameter == NULL) || ((pcParameter[0] != '0') && (pcParameter[0] != '1'))) {
		snprintf(pcWriteBuffer, xWriteBufferLen, "Error: 0 (stop) or 1 (start) required.");
		return pdFALSE;
	}

	if (pcParameter[0] == '0') {
		watchdog_stop();
	}
	else {
		watchdog_start();
	}

	snprintf(pcWriteBuffer, xWriteBufferLen, "Watchdog %s.", watchdog_isRunning() ? "running" : "stopped");
	return pdFALSE;
}

/**
 * Masks interrupts and loops for ever, to test the awake watchdog
 *
 * This imitates a dead processor: no task runs and nothing feeds the watchdog.
 * The watchdog should reset the processor within about 20s (twice WATCHDOG_PERIOD_MS).
 * If the watchdog is not running, press RESET.
 *
 * There is no reply, as the processor never returns from this.
 */
static BaseType_t prvFreeze(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	(void)pcCommandString;
	(void)xWriteBufferLen;
	configASSERT(pcWriteBuffer);

	xprintf("Freezing: interrupts masked, looping for ever. Watchdog is %s.\n",
			watchdog_isRunning() ? "running" : "stopped");

	__asm volatile ("cpsid i \n");
	for (;;) {
	}

	// Not reached
	return pdFALSE;
}

// Reports on some status
static BaseType_t prvStatus(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	(void)pcCommandString;
	(void)xWriteBufferLen;
	configASSERT(pcWriteBuffer);
	bool enabled;

	enabled = image_getEnabled();

	cli_append(&pcWriteBuffer, &xWriteBufferLen, "Status: %s", enabled ? "enabled" : "disabled");

	/* There is no more data to return after this single string, so return pdFALSE. */
	return pdFALSE;
}

/**
 * Implements the "ble" command.
 *
 * With no parameter, reports whether the BLE processor is treated as unresponsive: it did not read the first message
 * after this boot within BLE_PROBE_TIME (if_task.c), so nothing is being sent to it. With 'clear', clears that flag so
 * messages are sent to it again. Added 28 Sep 2026 for boards with no BLE processor.
 */
static BaseType_t prvBle(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	const char *pcParameter;
	BaseType_t lParameterStringLength;

	configASSERT(pcWriteBuffer);

	pcParameter = FreeRTOS_CLIGetParameter(pcCommandString, 1, &lParameterStringLength);

	if (pcParameter == NULL) {
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "BLE processor %s",
				ifTask_isBleUnresponsive() ? "unresponsive: messages to it are not sent" : "responsive");
	}
	else if ((lParameterStringLength == 5) && (strncmp(pcParameter, "clear", 5) == 0)) {
		ifTask_clearBleUnresponsive();
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "BLE processor flag cleared: messages to it will be sent");
	}
	else {
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "Usage: ble [clear]");
	}

	return pdFALSE;
}

/**
 * @brief Tests the error diagnostics: 'simfault log [message]', 'simfault crc', 'simfault sem' or 'simfault noreply'.
 *
 * Added 2 Dec 2026 (2026-12-02_errorRecovery). Works from the console or from the BLE processor ('AI simfault ...').
 *
 *  - log [message]: writes an entry to ERRORS.CSV now (error_log.c), with the usual time, version and camera.
 *    The message is the rest of the line, e.g. 'simfault log bench test 3'. Without one, a standard test message.
 *  - crc: the next message from the BLE processor is treated as if its CRC failed. It is ignored and logged, and
 *    the BLE processor gets no reply. Tests fix 4 (i2cRxDataReady() returns to IDLE).
 *  - sem: the next reply to the BLE processor does not give xI2CTxSemaphore back when it has been read. The reply
 *    after that waits I2C_TX_WAIT_MS, is sent anyway and is logged. Tests fix 3 and the semaphore bookkeeping.
 *  - noreply: the next command from the BLE processor gets no reply, so the IF task waits in I2C_RX for ever, as
 *    in the field hang of 2 Dec 2026 (but the console still works). After STUCK_MS (if_task.c) the stuck summary
 *    is printed and logged. Only a reset ends it.
 *
 * crc, sem and noreply only set up the fault: send another 'AI' command (e.g. 'AI ver') from the BLE processor to
 * trigger it. Typed at the console they still wait for the next command from the BLE processor.
 *
 * @param pcWriteBuffer   output: the reply
 * @param xWriteBufferLen size of pcWriteBuffer
 * @param pcCommandString the command line
 * @return pdFALSE: no more output
 */
static BaseType_t prvSimFault(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	const char *pcParameter;
	BaseType_t lParameterStringLength;
	const char *message;
	BaseType_t messageLength;

	configASSERT(pcWriteBuffer);

	pcParameter = FreeRTOS_CLIGetParameter(pcCommandString, 1, &lParameterStringLength);

	if ((lParameterStringLength == 3) && (strncmp(pcParameter, "sem", 3) == 0)) {
		ifTask_simSkipGive();
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "simfault sem: the next reply to the BLE processor will not release the I2C TX semaphore");
	}
	else if ((lParameterStringLength == 7) && (strncmp(pcParameter, "noreply", 7) == 0)) {
		simNoReply = true;
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "simfault noreply: the next command from the BLE processor will get no reply (hang)");
	}
	else if ((lParameterStringLength == 3) && (strncmp(pcParameter, "crc", 3) == 0)) {
		ifTask_simCrcFail();
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "simfault crc: the next command from the BLE processor will be treated as corrupted");
	}
	else if ((lParameterStringLength == 3) && (strncmp(pcParameter, "log", 3) == 0)) {
		// The message is the rest of the line, from the second word (NULL if there is none)
		message = FreeRTOS_CLIGetParameter(pcCommandString, 2, &messageLength);
		if (message == NULL) {
			message = "Test entry from 'simfault log'";
		}
		errorLog_add("%s", message);
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "simfault log: entry written to %s", ERROR_LOG_PATH);
	}
	else {
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "Usage: simfault log [message] | crc | sem | noreply");
	}

	return pdFALSE;
}

// Reports on software version - something like: 'WW500-A00 V 00.08.00 18:29:31 Mar 26 2025'
static BaseType_t prvVer(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	(void)pcCommandString;
	(void)xWriteBufferLen;
	configASSERT(pcWriteBuffer);

	cli_append(&pcWriteBuffer, &xWriteBufferLen, "%s %s", app_get_board_name_string(), app_get_version_string());

	return pdFALSE;
}

// Reports on camera type  - something like: 'RP3'
static BaseType_t prvCamera(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	(void)pcCommandString;
	(void)xWriteBufferLen;
	configASSERT(pcWriteBuffer);

	cli_append(&pcWriteBuffer, &xWriteBufferLen, "%s", app_get_camera_string());

	return pdFALSE;
}

/**
 * Refuses a capture between a cold boot and the first DPD, or when the image task is preparing to sleep
 *
 * A cold boot is meant to set things up and then enter DPD quickly. Captures are only expected
 * after a wake from DPD, so one requested before that is refused. This removes one variable:
 * the first frame after a cold boot has sometimes not arrived.
 * See _Documentation/development reports/2026-10-12_cameraErrors
 *
 * Note that the 'reset' and 'switchslot' commands and a firmware update all end in a cold boot.
 *
 * Once the image task is preparing to sleep it does not capture again before DPD. Since #296 that time includes
 * the RTC work (up to about 5 s), during which the BLE processor still sends commands to us rather than waking us.
 * Refused with a reply rather than ignored, so the app can try again after the sleep.
 *
 * @param pcWriteBuffer - the error message is written here if the capture is refused
 * @param xWriteBufferLen - size of that buffer
 * @return true if the capture is refused
 */
static bool captureRefused(char *pcWriteBuffer, size_t xWriteBufferLen) {
	if (woken == APP_WAKE_REASON_COLD) {
		snprintf(pcWriteBuffer, xWriteBufferLen, "Error: no captures until after the first sleep.");
		return true;
	}
	if (image_isGoingToSleep()) {
		snprintf(pcWriteBuffer, xWriteBufferLen, "Error: going to sleep, try again.");
		return true;
	}
	return false;
}

/**
 * Refuses a change to a saved setting once the image task is preparing to sleep (#207)
 *
 * From then on the state is being saved, or has been: CONFIG.TXT written and the card unmounted, the flash
 * records written. A change made now would be acknowledged but lost at the next wake (issue #207). Since #296
 * this time includes the RTC work, up to about 5 s, during which commands reach us. Refused with an error, so
 * the sender knows to try again: after "Sleep" the command wakes us and is saved as usual.
 *
 * Used by the commands that change what is saved: setop, setdid, setgps and md.
 *
 * @param pcWriteBuffer - the error message is written here if the change is refused
 * @param xWriteBufferLen - size of that buffer
 * @return true if the change is refused
 */
static bool settingRefused(char *pcWriteBuffer, size_t xWriteBufferLen) {
	if (image_isGoingToSleep()) {
		snprintf(pcWriteBuffer, xWriteBufferLen, "Error: going to sleep, try again.");
		return true;
	}
	return false;
}

/**
 * Implements "light" command.
 *
 * Triggers a fresh light-sensor reading on demand (ignoring whether the AE
 * flash or auto camera-switch would normally want one) - see light_sensor.md
 * §6.4. The actual result is reported asynchronously, on the console (the
 * "[LS] AE light check: ..." line, printed unconditionally by
 * lightSensor.c regardless of trigger source) and to the app via the normal
 * "HM0360 AE regs" telemetry - not as this command's own CLI response.
 *
 * Deliberately fire-and-forget, like prvCapture(): sends
 * APP_MSG_IMAGETASK_STARTCAPTURE with msg_data = 0 (see handleEventForInit())
 * and returns immediately, rather than blocking for the image task's result.
 * An earlier version blocked here on a semaphore given once the reading was
 * ready - that deadlocked when 'light' was invoked over BLE: the IF task's
 * I2C_RX state doesn't clear until the CLI produces a reply for the command
 * that arrived, but the image task's own reply-enabling step
 * (sendMsgToMaster(), for the AE-regs telemetry) needs that same I2C link
 * free to run - so a blocking reply here and an async telemetry send there
 * waited on each other. Firing the request and replying immediately (like
 * every other capture-triggering command) avoids that entirely.
 *
 * The msg_data = 0 sentinel still routes through exactly the same real
 * (throwaway) single-frame capture path the periodic AE-check-interval timer
 * wake already uses (aeCheckOnlyWake) - one path for both triggers - while
 * aeCheckCliTriggered keeps this specific call forced and side-effect-free
 * (no flash arming, no camera-switch check). Doing this on the image task
 * also keeps all HM0360 I2C access serialised through one task - calling it
 * directly from here could otherwise race a real capture's own HM0360 access
 * from the image task at the same time.
 */
static BaseType_t prvLight(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	APP_MSG_T send_msg;

	(void)pcCommandString;
	configASSERT(pcWriteBuffer);

	// A light check takes one frame, so it is a capture
	if (captureRefused(pcWriteBuffer, xWriteBufferLen)) {
		return pdFALSE;
	}

	send_msg.msg_data = 0;	// 0 = light-check only, see handleEventForInit()
	send_msg.msg_parameter = 0;
	send_msg.msg_event = APP_MSG_IMAGETASK_STARTCAPTURE;

	if (xQueueSend(xImageTaskQueue, (void *)&send_msg, __QueueSendTicksToWait) != pdTRUE) {
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "Failed to queue light check");
		return pdFALSE;
	}

	cli_append(&pcWriteBuffer, &xWriteBufferLen, "Checking light level...");

	return pdFALSE;
}

/**
 * Implements "slots" command
 *
 * Report the active firmware slot and the camera type recorded for each slot.
 *
 * Example response:
 *   Active slot 0 running 'RP3 (day/colour)'. Slot A: 'RP3 (day/colour)', Slot B: 'HM0360 (night/IR)'. Auto-switch: on
 */
static BaseType_t prvSlots(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	(void)pcCommandString;
	configASSERT(pcWriteBuffer);

	int activeSlot = xip_get_active_slot();

	if (activeSlot < 0) {
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "Slots error: cannot read slot selector");
		return pdFALSE;
	}

	int variantA = xip_get_slot_variant(0);
	int variantB = xip_get_slot_variant(1);

	cli_append(&pcWriteBuffer, &xWriteBufferLen,
			"Active slot %d running '%s'. Slot A: '%s', Slot B: '%s'. Auto-switch: %s",
			activeSlot,
			cameraSwitch_variantName(cameraSwitch_thisVariant()),
			cameraSwitch_variantName((uint8_t) ((variantA < 0) ? 0 : variantA)),
			cameraSwitch_variantName((uint8_t) ((variantB < 0) ? 0 : variantB)),
			(fatfs_getOperationalParameter(OP_PARAMETER_SLOT_SWITCH) == 1) ? "on" : "off");

	return pdFALSE;
}

/**
 * Implements "xipstate" command
 *
 * 'xipstate' prints every slot of the saved-state sectors on the console (xip_state_dump()).
 * 'xipstate test' runs the bench test of the fast-start sector (xip_state_test()): about 35
 * writes and 4 erases, then the record that was there before is written back.
 *
 * Both switch XIP off while they read or write the flash, so they are refused unless the image
 * task is idle: the NN model runs from the XIP window.
 */
static BaseType_t prvXipState(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	const char *pcParameter;
	BaseType_t xParameterStringLength;

	if (image_getState() != APP_IMAGE_TASK_STATE_INIT) {
		snprintf(pcWriteBuffer, xWriteBufferLen, "Error: not while the camera is busy (%s).", image_getStateString());
		return pdFALSE;
	}

	pcParameter = FreeRTOS_CLIGetParameter(pcCommandString, 1, &xParameterStringLength);
	if (pcParameter == NULL) {
		xip_state_dump();
		snprintf(pcWriteBuffer, xWriteBufferLen, "Done.");
	}
	else if ((xParameterStringLength == 4) && (strncmp(pcParameter, "test", 4) == 0)) {
		snprintf(pcWriteBuffer, xWriteBufferLen, "xipstate test: %s", xip_state_test() ? "PASS" : "FAIL");
	}
	else {
		snprintf(pcWriteBuffer, xWriteBufferLen, "Error: 'xipstate' or 'xipstate test'.");
	}
	return pdFALSE;
}

/**
 * Implements "rtccal" command (#245)
 *
 * 'rtccal' shows the RTC calibration saved in the board record. 'rtccal measure' measures now (the core
 * is busy for up to 3 s) and saves it. 'rtccal off' stops the alarm correction and the measuring, for
 * measuring the uncorrected sleep; 'rtccal on' restores them. See rtc_cal.c.
 *
 * Reading or writing the board record switches XIP off, so this is refused unless the image task is idle.
 */
static BaseType_t prvRtcCal(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	const char *pcParameter;
	BaseType_t xParameterStringLength;
	XipStateBoard_t board;
	int32_t ppm = 0;
	uint32_t now = 0;
	char percent[12];

	if (image_getState() != APP_IMAGE_TASK_STATE_INIT) {
		snprintf(pcWriteBuffer, xWriteBufferLen, "Error: not while the camera is busy (%s).", image_getStateString());
		return pdFALSE;
	}

	pcParameter = FreeRTOS_CLIGetParameter(pcCommandString, 1, &xParameterStringLength);
	if (pcParameter == NULL) {
		xip_state_readBoard(&board);
		if (!board.rtcCalValid) {
			snprintf(pcWriteBuffer, xWriteBufferLen, "RTC calibration: not measured yet.%s",
					board.rtcCalOff ? " Off ('rtccal on' to restore)." : "");
		}
		else {
			exif_utc_get_rtc_as_seconds(&now);
			rtc_cal_ppmToPercent(board.rtcPpm, percent, sizeof(percent));
			if (now >= board.rtcMeasuredAt) {
				snprintf(pcWriteBuffer, xWriteBufferLen, "RTC calibration: %ld ppm (%s %%), measured %lu RTC s ago.%s",
						(long) board.rtcPpm, percent, (unsigned long) (now - board.rtcMeasuredAt),
						board.rtcCalOff ? " Off ('rtccal on' to restore)." : "");
			}
			else {
				snprintf(pcWriteBuffer, xWriteBufferLen, "RTC calibration: %ld ppm (%s %%), measured before the RTC was set back.%s",
						(long) board.rtcPpm, percent, board.rtcCalOff ? " Off ('rtccal on' to restore)." : "");
			}
		}
	}
	else if ((xParameterStringLength == 7) && (strncmp(pcParameter, "measure", 7) == 0)) {
		if (rtc_cal_measureAndSave(&ppm)) {
			rtc_cal_ppmToPercent(ppm, percent, sizeof(percent));
			snprintf(pcWriteBuffer, xWriteBufferLen, "RTC calibration: %ld ppm (%s %%), saved.", (long) ppm, percent);
		}
		else {
			snprintf(pcWriteBuffer, xWriteBufferLen, "Error: the measurement failed. Try again.");
		}
	}
	else if (((xParameterStringLength == 2) && (strncmp(pcParameter, "on", 2) == 0))
			|| ((xParameterStringLength == 3) && (strncmp(pcParameter, "off", 3) == 0))) {
		bool off = (xParameterStringLength == 3);

		if (rtc_cal_setOff(off) == 0) {
			snprintf(pcWriteBuffer, xWriteBufferLen, "RTC calibration %s from the next sleep.", off ? "off" : "on");
		}
		else {
			snprintf(pcWriteBuffer, xWriteBufferLen, "Error: could not write the board record.");
		}
	}
	else {
		snprintf(pcWriteBuffer, xWriteBufferLen, "Error: 'rtccal', 'rtccal measure', 'rtccal on' or 'rtccal off'.");
	}
	return pdFALSE;
}

/**
 * Implement "switchslot" command
 *
 * Manually boot the firmware image in the other slot (day/night camera change).
 *
 * Unlike the automatic switch (camera_switch.c) this does not require the other
 * slot to be labelled - only that it contains a programmed image. The reset
 * happens when the device next sleeps, so the response reaches the app first.
 */
static BaseType_t prvSwitchSlot(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	(void)pcCommandString;
	configASSERT(pcWriteBuffer);

	int otherVariant;
	int newSlot;

	// get the firmware image slot
	int activeSlot = xip_get_active_slot();

	if (activeSlot < 0) {
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "Slot switch failed: cannot read slot selector");
		return pdFALSE;
	}

	// Report the camera we believe is in the other slot before switching
	otherVariant = xip_get_slot_variant((activeSlot == 0) ? 1 : 0);

	newSlot = xip_switch_slot();

	if (newSlot < 0) {
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "Slot switch failed (%d)%s",
				newSlot, (newSlot == -2) ? ": other slot has no image" : "");
		return pdFALSE;
	}

	// Sets a flag so we do a cold-boot reset instead of entering DPD (leave via a warm-boot).
	app_setResetRequest(true);

	cli_append(&pcWriteBuffer, &xWriteBufferLen,
			"Switched to slot %d ('%s'). Reset scheduled.",
			newSlot, cameraSwitch_variantName((uint8_t) ((otherVariant < 0) ? 0 : otherVariant)));

	return pdFALSE;
}

// Sets some state
static BaseType_t prvEnable(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	/* Remove compile time warnings about unused parameters, and check the
	write buffer is not NULL.  NOTE - for simplicity, this example assumes the
	write buffer length is adequate, so does not check for buffer overflows. */
	(void)pcCommandString;
	(void)xWriteBufferLen;
	configASSERT(pcWriteBuffer);

	APP_MSG_T send_msg;

	cli_append(&pcWriteBuffer, &xWriteBufferLen, "Enabled Camera System");

	// Inform the ImageTask message queue
	send_msg.msg_data = 1;	// 0 means disabled; 1 means enabled
	send_msg.msg_event = APP_MSG_IMAGETASK_CHANGE_ENABLE;

	if (xQueueSend(xImageTaskQueue, (void *)&send_msg, __QueueSendTicksToWait) != pdTRUE) {
		xprintf("Failed to send 0x%x to imageTask\r\n", send_msg.msg_event);
	}

	/* There is no more data to return after this single string, so return pdFALSE. */
	return pdFALSE;
}

// Sets some state
static BaseType_t prvDisable(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {

	/* Remove compile time warnings about unused parameters, and check the
	write buffer is not NULL.  NOTE - for simplicity, this example assumes the
	write buffer length is adequate, so does not check for buffer overflows. */
	(void)pcCommandString;
	(void)xWriteBufferLen;
	configASSERT(pcWriteBuffer);

	APP_MSG_T send_msg;

	cli_append(&pcWriteBuffer, &xWriteBufferLen, "Disabled Camera System");

	// Inform the ImageTask message queue
	send_msg.msg_data = 0;	// 0 means disabled; 1 means enabled
	send_msg.msg_event = APP_MSG_IMAGETASK_CHANGE_ENABLE;

	if (xQueueSend(xImageTaskQueue, (void *)&send_msg, __QueueSendTicksToWait) != pdTRUE) {
		xprintf("Failed to send 0x%x to imageTask\r\n", send_msg.msg_event);
	}

	/* There is no more data to return after this single string, so return pdFALSE. */
	return pdFALSE;
}


/**
 * prints time as a ISO string
 *
 * The UTC format is  "YYYY-MM-DDTHH:MM:SSZ" - So an example is:
 *
 * 	2025-03-05T21:52:04Z
 *
 * https://en.wikipedia.org/wiki/ISO_8601
 *
 */
static BaseType_t prvGetUtc(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	rtc_time time = {0};
	RTC_ERROR_E ret;
	char timeString[UTCSTRINGLENGTH];

	/* Remove compile time warnings about unused parameters, and check the
	write buffer is not NULL.  NOTE - for simplicity, this example assumes the
	write buffer length is adequate, so does not check for buffer overflows. */
	(void)pcCommandString;
	(void)xWriteBufferLen;
	configASSERT(pcWriteBuffer);

    ret = exif_utc_get_time(&time);	// this wake's time, as the photos (#56)

    if (ret != RTC_NO_ERROR) {
    	snprintf(pcWriteBuffer, xWriteBufferLen, "Error %d", ret);
    	return pdFALSE;
    }

    // convert to a string
    ret = exif_utc_time_to_utc_string(&time, timeString, sizeof(timeString));
    if (ret == RTC_NO_ERROR) {
    	snprintf(pcWriteBuffer, xWriteBufferLen, "%s", timeString);
    }
    else {
    	snprintf(pcWriteBuffer, xWriteBufferLen, "Error %d", ret);
    }

	/* There is no more data to return after this single string, so return pdFALSE. */
	return pdFALSE;
}


/**
 * prints time as a UTC string
 *
 * This is a nasty command only for soak testing of RTC accuracy
 *
 * It prints the time <n> times at an interval of <m> seconds
 * e.g. testtime 6 10 will print the time 6 times with a 10s interval (takes 1 minute)
 * e.g. testtime 3600 10 does it 3600 time at 10s (10 hours)
 *
 * Experiment with WILD_TJQC showed it clock ran fast: 3600 cycles time changed 12:31:43 - 22:54:05
 *
 * It does hang up the CLI task....
 *
 */
static BaseType_t prvPrintRTCN(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	rtc_time time;
	uint16_t rtcTimes;
	uint16_t rtcInterval;
	const char * pcParameter;
	BaseType_t lParameterStringLength;
	RTC_ERROR_E ret;

	TickType_t xLastWakeTime;

	/* Remove compile time warnings about unused parameters, and check the
	write buffer is not NULL.  NOTE - for simplicity, this example assumes the
	write buffer length is adequate, so does not check for buffer overflows. */
	//(void)pcCommandString;
	(void)xWriteBufferLen;
	configASSERT(pcWriteBuffer);

	pcParameter = FreeRTOS_CLIGetParameter(pcCommandString, 1, &lParameterStringLength);
	rtcTimes = atoi(pcParameter);	// Consider using strtol for safer parsing and error checking.

	pcParameter = FreeRTOS_CLIGetParameter(pcCommandString, 2, &lParameterStringLength);
	rtcInterval = atoi(pcParameter);	// Consider using strtol for safer parsing and error checking.

	xLastWakeTime = xTaskGetTickCount();

	while (rtcTimes > 0) {
		ret = exif_utc_get_rtc_as_time(&time);

		if (ret == RTC_NO_ERROR) {
			// "YYYY-MM-DDTHH:MM:SSZ"
			xprintf("[%d] %04d-%02d-%02dT%02d:%02d:%02dZ\n",
					rtcTimes,
					time.tm_year, time.tm_mon, time.tm_mday,
					time.tm_hour, time.tm_min, time.tm_sec);
		}
		else {
			xprintf("Error %d\n", ret);
		}

		rtcTimes--;

		vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(rtcInterval  * 1000)); // Convert timer_period to milliseconds
	}

	/* There is no more data to return after this single string, so return pdFALSE. */
	return pdFALSE;
}


#ifdef WW500_C00
/**
 * Test ledFlash functions.
 *
 * parameters are flash brightness (0-15) and duration (ms)
 *
 */
static BaseType_t prvLedFlash(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	uint16_t brightness;
	uint16_t duration;
	const char * pcParameter;
	BaseType_t lParameterStringLength;

	int32_t paramLong;
	char *endptr;

	pcParameter = FreeRTOS_CLIGetParameter(pcCommandString, 1, &lParameterStringLength);

	paramLong = strtol(pcParameter, &endptr, 10);

	if (endptr == pcParameter || paramLong < 0 || paramLong > 100) {
		cli_append(&pcWriteBuffer, &xWriteBufferLen,
				"Must supply brightness in range 0-100");
		return pdFALSE;
	}
	brightness = (uint16_t)paramLong;

	// TBP added second parameter for duration
	pcParameter = FreeRTOS_CLIGetParameter(pcCommandString, 2, &lParameterStringLength);
	paramLong = strtol(pcParameter, &endptr, 10);

	if (endptr == pcParameter || paramLong < 1 || paramLong > 1000) {
		cli_append(&pcWriteBuffer, &xWriteBufferLen,
				"Must supply duration in range 1-1000ms");
		return pdFALSE;
	}
	else {
		duration = (uint16_t)paramLong;
		cli_append(&pcWriteBuffer, &xWriteBufferLen,
						"Flash at %d%% for %dms", brightness, duration);
	}

	// Else OK
	ledFlashInit();
	ledFlashBrightness(brightness);	// Call before ledFlashSelectLED()
	ledFlashSelectLED(VIS_LED);
	// set duration OP_PARAMETER_FLASH_DURATION
	fatfs_setOperationalParameter(OP_PARAMETER_FLASH_DURATION, duration);
	ledFlashEnable();

#ifndef TIMER_TURNS_OFF_FLASH
	// Stay here until it is time to turn it off.
	vTaskDelay(pdMS_TO_TICKS(duration));
	ledFlashDisable();
#endif // TIMER_TURNS_OFF_FLASH
	/* There is no more data to return after this single string, so return pdFALSE. */
	return pdFALSE;
}

#endif // WW500_C00

/**
 * Sets the time from a UTC ISO 8601 string ("YYYY-MM-DDTHH:MM:SSZ"), e.g. setutc 2025-03-21T09:05:00Z
 *
 * Since 1 Nov 2026 (#56) the time is used at once (photos, file dates, getutc) but the RTC is only written at
 * sleep, and only when far out (exif_utc_before_sleep()): the write blocks interrupts for about 1.4 s, and the
 * BLE processor now sends setutc on every wake. The reply keeps its "RTC set " prefix, which the BLE processor
 * matches.
 */
static BaseType_t prvSetUtc(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	const char *pcParameter;
	BaseType_t lParameterStringLength;
	RTC_ERROR_E ret;
	int32_t rtcOutBy;
	bool rtcOutByKnown;

	(void)pcCommandString;
	(void)xWriteBufferLen;
	configASSERT(pcWriteBuffer);

	/* Get parameter */
	pcParameter = FreeRTOS_CLIGetParameter(pcCommandString, 1, &lParameterStringLength);
	if (pcParameter != NULL) {

		ret = exif_utc_set_reference(pcParameter, &rtcOutBy, &rtcOutByKnown);
		if (ret != RTC_NO_ERROR) {
			snprintf(pcWriteBuffer, xWriteBufferLen, "Error %d\n", ret);
			return pdFALSE;
		}

		// The time just changed - refresh the flash decision immediately if
		// it depends on time of day, rather than waiting for the next wake.
		ledFlash_reevaluateTimeOfDay();
		if (rtcOutByKnown) {
			snprintf(pcWriteBuffer, xWriteBufferLen, "RTC set to %s (was out by %ds)", pcParameter, (int) rtcOutBy);
		}
		else {
			snprintf(pcWriteBuffer, xWriteBufferLen, "RTC set to %s", pcParameter);
		}
	}

	/* There is no more data to return after this single string, so return pdFALSE. */
	return pdFALSE;
}

/**
 * Runs exif_utc tests from within the CLI
 *
 */
static BaseType_t prvExifUtcTests(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	(void)pcCommandString;
	(void)xWriteBufferLen;
	configASSERT(pcWriteBuffer);

	XP_GREEN;
	xprintf("\nTest of exif_utc_test_set_rtc() - with valid string\n");
	XP_WHITE;
	exif_utc_test_set_rtc("2025-03-21T09:05:00Z");	// correctly formed

	XP_GREEN;
	xprintf("Test of exif_utc_test_get_rtc()\n");
	XP_WHITE;
	exif_utc_test_get_rtc();

	XP_GREEN;
	xprintf("Test of exif_utc_test_set_rtc() - with invalid string\n");
	XP_WHITE;

	exif_utc_test_set_rtc("2025-03-21T09:05:00");	// incorrectly formed

	XP_GREEN;
	xprintf("exif_utc  tests finished\n\n");
	XP_WHITE;

	/* There is no more data to return after this single string, so return pdFALSE. */
	return pdFALSE;
}


// Check for I2C device at an address (7-bit, decimal number)
static BaseType_t prvI2C(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	const char *pcParameter;
	BaseType_t lParameterStringLength;
	uint16_t address;

	/* Get parameter */
	pcParameter = FreeRTOS_CLIGetParameter(pcCommandString, 1, &lParameterStringLength);
	if (pcParameter != NULL) {

		address = atoi(pcParameter); // Consider using strtol for safer parsing and error checking.

		if ((address >= 0) && (address <= 127)) {
			if (hm0360_md_isSensorPresent(address)) {
				cli_append(&pcWriteBuffer, &xWriteBufferLen, "Present");
			}
			else {
				cli_append(&pcWriteBuffer, &xWriteBufferLen, "Not present");
			}
			return pdFALSE;
		}
	}

	cli_append(&pcWriteBuffer, &xWriteBufferLen, "Must supply an address >=0 and <=127");

	return pdFALSE;
}

/********************** camreg & vcm - camera tuning commands **********************/

/**
 * Ask the fatfs_task to (re)write CAMERA_EXTRA_FILE with the staged register table.
 * The result arrives later as a APP_MSG_CLITASK_DISK_WRITE_COMPLETE message.
 *
 * @return true if the request was queued
 */
static bool camRegSaveTable(void) {
	APP_MSG_T sendMsg;

	if (camRegWritePending) {
		// The fatfs_task is still writing the previous save; camRegFileOp
		// must not be touched until that completes
		return false;
	}

	camRegFileOp.fileName = camRegFileName;
	camRegFileOp.buffer = (uint8_t *) cis_file_getStagedTable();
	camRegFileOp.length = cis_file_getStagedCount() * sizeof(HX_CIS_SensorSetting_t);
	camRegFileOp.closeWhenDone = true;
	camRegFileOp.unmountWhenDone = false;
	camRegFileOp.senderQueue = xCliTaskQueue;

	sendMsg.msg_event = APP_MSG_FATFSTASK_WRITE_FILE;
	sendMsg.msg_data = (uint32_t) &camRegFileOp;

	camRegWritePending = true;

	if (xQueueSend(xFatTaskQueue, (void *) &sendMsg, __QueueSendTicksToWait) != pdTRUE) {
		camRegWritePending = false;
		return false;
	}

	return true;
}

/**
 * Implements the "camreg"command.
 *
 * Read or write camera sensor registers, for bench/field tuning of exposure, gain,
 * white balance etc. without rebuilding the firmware.
 *
 * camreg <addr>          read a register now (sensor must be powered)
 * camreg <addr> <val>    write a register now (best effort) and stage it so it is
 *                        re-applied at every sensor init
 * camreg list            show the registers staged this session
 * camreg clear           remove all staged registers
 *
 * <addr> and <val> are hex, e.g. 'camreg 0202 09'
 */
static BaseType_t prvCamReg(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	const char *pcParam1;
	const char *pcParam2;
	BaseType_t lParam1Length;
	BaseType_t lParam2Length;
	uint16_t address;
	uint8_t value;
	uint16_t i;
	HX_CIS_ERROR_E ret;

	pcParam1 = FreeRTOS_CLIGetParameter(pcCommandString, 1, &lParam1Length);

	if (pcParam1 == NULL) {
		cli_append(&pcWriteBuffer, &xWriteBufferLen,
				"Usage: camreg <addr> [<val>] (hex) | camreg list | camreg clear");
		return pdFALSE;
	}

	// Implements 'list' -
	if ((lParam1Length == 4) && (strncmp(pcParam1, "list", 4) == 0)) {
		uint16_t stagedCount = cis_file_getStagedCount();
		HX_CIS_SensorSetting_t *stagedTable = cis_file_getStagedTable();

		if (!cis_file_isStagedLoaded()) {
			cli_append(&pcWriteBuffer, &xWriteBufferLen, "Register file not loaded (no SD card?)");
		}
		else if (stagedCount == 0) {
			cli_append(&pcWriteBuffer, &xWriteBufferLen, "No registers staged");
		}
		else {
			cli_append(&pcWriteBuffer, &xWriteBufferLen, "%d staged: ", stagedCount);
			for (i = 0; i < stagedCount; i++) {
				cli_append(&pcWriteBuffer, &xWriteBufferLen, "%04x=%02x ",
						stagedTable[i].RegAddree, stagedTable[i].Value);
			}
		}
		return pdFALSE;
	}

	// Implements 'clear'
	if ((lParam1Length == 5) && (strncmp(pcParam1, "clear", 5) == 0)) {
		if (camRegWritePending) {
			// fatfs_task is still reading the staged table for the previous save
			cli_append(&pcWriteBuffer, &xWriteBufferLen, "Save in progress - try again shortly");
			return pdFALSE;
		}
		if (!cis_file_isStagedLoaded()) {
			cli_append(&pcWriteBuffer, &xWriteBufferLen, "Register file not loaded (no SD card?) - nothing to clear");
			return pdFALSE;
		}
		cis_file_clearStaged();
		if (camRegSaveTable()) {
			cli_append(&pcWriteBuffer, &xWriteBufferLen, "Cleared. Emptying '%s'", camRegFileName);
		}
		else {
			cli_append(&pcWriteBuffer, &xWriteBufferLen,
					"Cleared in memory, but the file save was NOT queued (previous save still in progress?) - run 'camreg clear' again");
		}
		return pdFALSE;
	}

	// First parameter is the regsiter address
	address = (uint16_t) strtol(pcParam1, NULL, 16);

	pcParam2 = FreeRTOS_CLIGetParameter(pcCommandString, 2, &lParam2Length);

	// If there is no parameter 2 then read the register
	if (pcParam2 == NULL) {
		// Read the register
		ret = hx_drv_cis_get_reg(address, &value);
		if (ret == HX_CIS_NO_ERROR) {
			cli_append(&pcWriteBuffer, &xWriteBufferLen, "Camera reg 0x%04x = 0x%02x", address, value);
		}
		else {
			cli_append(&pcWriteBuffer, &xWriteBufferLen,
					"Camera reg 0x%04x read failed (%d). Is the sensor powered?", address, ret);
		}
		return pdFALSE;
	}

	// If there is a parameter 2 then it is the value to write to the register
	value = (uint8_t) strtol(pcParam2, NULL, 16);

	if (camRegWritePending) {
		// fatfs_task is still reading the staged table for the previous save -
		// modifying the table now could save a torn copy to the SD card
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "Save in progress - try again shortly");
		return pdFALSE;
	}

	// Write now (best effort - fails harmlessly if the sensor is not powered;
	// the staged copy is still applied at the next sensor init)
	ret = hx_drv_cis_set_reg(address, value, 0);

	// Stage: replace an existing entry for this address, or append
	if (!cis_file_stageReg(address, value)) {
		if (!cis_file_isStagedLoaded()) {
			cli_append(&pcWriteBuffer, &xWriteBufferLen,
					"Register file not loaded (no SD card?) - not staged. Immediate write %s",
					(ret == HX_CIS_NO_ERROR) ? "OK" : "failed");
		}
		else {
			cli_append(&pcWriteBuffer, &xWriteBufferLen,
					"Staging table full (%d entries). Use 'camreg clear'", CIS_FILE_MAX_STAGED);
		}
		return pdFALSE;
	}

	if (camRegSaveTable()) {
		cli_append(&pcWriteBuffer, &xWriteBufferLen,
				"Camera reg 0x%04x = 0x%02x (immediate write %s). %d staged, saving to '%s'",
				address, value, (ret == HX_CIS_NO_ERROR) ? "OK" : "failed",
				cis_file_getStagedCount(), camRegFileName);
	}
	else {
		cli_append(&pcWriteBuffer, &xWriteBufferLen,
				"Camera reg 0x%04x = 0x%02x (immediate write %s). %d staged, but save NOT queued (previous save still in progress?) - retry with 'camreg %04x %02x'",
				address, value, (ret == HX_CIS_NO_ERROR) ? "OK" : "failed",
				cis_file_getStagedCount(), address, value);
	}

	return pdFALSE;
}

#ifdef USE_RP3

// Focus lens actuator (VCM) on the RP v3 camera module: DW9817-type at I2C address 0x0c.
// Register map (as the Linux dw9807-vcm driver): 0x02 control (0 = power on, bit 0 = power down),
// 0x03 = DAC code bits [9:8], 0x04 = DAC code bits [7:0]
#define VCM_I2C_ADDRESS 0x0c
#define VCM_REG_CONTROL 0x02
#define VCM_REG_MSB 	0x03
#define VCM_REG_LSB 	0x04

/**
 * Set the focus lens position, for bench/field verification of manual focus.
 *
 * vcm <position>    move the lens: 0-1023 (0 = infinity, larger = closer focus)
 * vcm probe         check the actuator responds at its I2C address
 *
 * The position is not retained through a camera power cycle; re-apply after each wake.
 * (Making this persistent is a Phase 3 task - see the camera field-tuning roadmap.)
 */
static BaseType_t prvVcm(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	const char *pcParameter;
	BaseType_t lParameterStringLength;
	int32_t position;
	uint8_t regAddr;
	uint8_t data;
	IIC_ERR_CODE_E ret;

	pcParameter = FreeRTOS_CLIGetParameter(pcCommandString, 1, &lParameterStringLength);

	// FreeRTOS_CLI enforces the expected parameter count before dispatching,
	// but be defensive in case that ever changes
	if (pcParameter == NULL) {
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "Usage: vcm <position> (0-1023) | vcm probe");
		return pdFALSE;
	}

	// Implement 'probe' command
	if ((lParameterStringLength == 5) && (strncmp(pcParameter, "probe", 5) == 0)) {
		// Generic 1-byte I2C read probe - avoids a dependency on the HM0360 driver
		// for what is an RP v3 camera module part
		if (hx_drv_i2cm_read_data(USE_DW_IIC_1, VCM_I2C_ADDRESS, &data, 1) == IIC_ERR_OK) {
			cli_append(&pcWriteBuffer, &xWriteBufferLen, "VCM present at 0x%02x", VCM_I2C_ADDRESS);
		}
		else {
			cli_append(&pcWriteBuffer, &xWriteBufferLen,
					"VCM not detected at 0x%02x. Is the camera powered?", VCM_I2C_ADDRESS);
		}
		return pdFALSE;
	}

	// Implement manual focus command
	position = atoi(pcParameter);

	if ((position < 0) || (position > 1023)) {
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "Position must be 0-1023, or 'probe'");
		return pdFALSE;
	}

	// Power on (clear the power-down bit), then write the 10-bit DAC code
	regAddr = VCM_REG_CONTROL;
	data = 0x00;
	ret = hx_drv_i2cm_write_data(USE_DW_IIC_1, VCM_I2C_ADDRESS, &regAddr, 1, &data, 1);

	if (ret == IIC_ERR_OK) {
		regAddr = VCM_REG_MSB;
		data = (uint8_t) ((position >> 8) & 0x03);
		ret = hx_drv_i2cm_write_data(USE_DW_IIC_1, VCM_I2C_ADDRESS, &regAddr, 1, &data, 1);
	}
	if (ret == IIC_ERR_OK) {
		regAddr = VCM_REG_LSB;
		data = (uint8_t) (position & 0xff);
		ret = hx_drv_i2cm_write_data(USE_DW_IIC_1, VCM_I2C_ADDRESS, &regAddr, 1, &data, 1);
	}

	if (ret == IIC_ERR_OK) {
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "VCM position set to %d", (int) position);
	}
	else {
		cli_append(&pcWriteBuffer, &xWriteBufferLen,
				"VCM write failed (%d). Is the camera powered?", ret);
	}

	return pdFALSE;
}

#endif // USE_RP3

/**
 * Write a test file to the SD card.
 *
 * This illustrates how a "real" JPEG image might be written. It uses the APP_MSG_FATFSTASK_WRITE_FILE message to the fatfs_task.
 * The fileOperation_t structure is initialised and passed to the fatfs_task.
 *
 * In this CLI implementation as "About to write..." message is returned to the console (and the BLE app).
 * When the fatfs_task completes the operation it generates a APP_MSG_CLITASK_DISK_WRITE_COMPLETE message, with status info
 */
static BaseType_t prvWriteFile(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString)
{
	const char *pcParameter;
	BaseType_t lParameterStringLength;
	APP_MSG_T send_msg;
	char ch;

	XP_LT_RED;
	xprintf("TODO: writefile uses APP_MSG_FATFSTASK_WRITE_FILE which truncates on every call.\r\n");
	XP_WHITE;

	/* Get parameter */
	pcParameter = FreeRTOS_CLIGetParameter(pcCommandString, 1, &lParameterStringLength);
	if ((pcParameter != NULL) && (lParameterStringLength <= FNAMELEN)) {
		// TODO should really check for a valid file name...
		// prepare the file operation structure
		strncpy(fName, pcParameter, FNAMELEN-1);	// Ensure there is space for string terminator
		fName[FNAMELEN-1] = '\0';
		fileOp.fileName = fName;
		fileOp.buffer = (uint8_t *)fContents;
		fileOp.closeWhenDone = true;
		fileOp.unmountWhenDone = false;
		fileOp.senderQueue = xCliTaskQueue; // This is the queue for this task. It provides the destination for the result message
		fileOp.length = CLIFILELEN;

		// Write a test pattern to the buffer...
		ch = ' '; // first printable character
		for (uint16_t i = 0; i < CLIFILELEN; i++)
		{
			fileOp.buffer[i] = ch++;
			if (ch == 0x80)
			{
				// No longer a printable character. Next time, add a string delimited
				ch = '\0';
			}
			else if (ch == 1)
			{
				// We have just written the '\0', so start the sequence again
				ch = ' ';
			}
		}

		// Send this file write message to the fatfs_task. When the operation completes the fatsfs_task will send a
		send_msg.msg_event = APP_MSG_FATFSTASK_WRITE_FILE;
		send_msg.msg_data = (uint32_t)&fileOp;

		if (xQueueSend(xFatTaskQueue, (void *)&send_msg, __QueueSendTicksToWait) != pdTRUE)
		{
			xprintf("Failed to send 0x%x to FatTask\r\n", send_msg.msg_event);
		}
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "About to write '%s'", fName);
	}
	else
	{
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "Must supply a <fileName> (%d bytes max)", FNAMELEN);
	}

	return pdFALSE;
}

/**
 * Read a file to a buffer.
 *
 * This illustrates how a "real" JPEG image might be read. It uses the APP_MSG_FATFSTASK_READ_FILE message to the fatfs_task.
 * The fileOperation_t structure is initialised and passed to the fatfs_task.
 *
 * In this CLI implementation as "About to read..." message is returned to the console (and the BLE app).
 * When the fatfs_task completes the operation it generates a APP_MSG_CLITASK_DISK_READ_COMPLETE message, with status info
 */
static BaseType_t prvReadFile(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString)
{
	const char *pcParameter;
	BaseType_t lParameterStringLength;
	APP_MSG_T sendMsg;

	/* Get parameter */
	pcParameter = FreeRTOS_CLIGetParameter(pcCommandString, 1, &lParameterStringLength);
	if ((pcParameter != NULL) && (lParameterStringLength <= FNAMELEN))
	{
		// TODO should really check for a valid file name...

		// prepare the file operation structure
		strncpy(fName, pcParameter, FNAMELEN-1);	// Ensure there is space for string terminator
		fName[FNAMELEN-1] = '\0';
		fileOp.fileName = fName;
		fileOp.buffer = (uint8_t *)fContents;
		fileOp.closeWhenDone = true;
		fileOp.unmountWhenDone = false;
		fileOp.senderQueue = xCliTaskQueue; // This is the queue for this task. It provides the destination for the result message
		fileOp.length = CLIFILELEN;

		sendMsg.msg_event = APP_MSG_FATFSTASK_READ_FILE;
		sendMsg.msg_data = (uint32_t)&fileOp;

		if (xQueueSend(xFatTaskQueue, (void *)&sendMsg, __QueueSendTicksToWait) != pdTRUE)
		{
			xprintf("Failed to send 0x%x to FatTask\r\n", sendMsg.msg_event);
		}
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "About to read '%s'", fName);
	}
	else
	{
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "Must supply a <fileName> (%d bytes max)", FNAMELEN);
	}

	return pdFALSE;
}

/*************************************** nnfiles: run the model on frames from the SD card ****************************/

// 'nnfiles <folder> [first]' reads <folder>/F0001.BIN, F0002.BIN, ... (raw 8-bit grayscale frames of the
// camera's size, 640x480 = 307200 bytes) into the raw frame buffer, runs the loaded model on each exactly
// as a capture does (img_rescale() then Invoke(), in cv_run()), and appends one line per frame to
// <folder>/RESULTS.CSV: frame, ms, the int8 output per class, the percentage per class. It stops at the
// first missing frame. The frames are prepared by _Tools/nnfiles_prepare.py. For comparing candidate
// models on the same frames on the real camera (the rat challenge, 5 Oct 2026).
//
// The CLI task drives it as a small state machine on the FatFS task's replies, so the console stays
// responsive and the FatFS task keeps sole ownership of the card. The CSV goes through the open/append/
// close path that file transfers from the app use, so the two cannot run at the same time.
typedef enum {
	NN_FILES_IDLE = 0,
	NN_FILES_OPEN_CSV,		// waiting for RESULTS.CSV to be opened
	NN_FILES_HEADER,		// waiting for the two header lines to be written
	NN_FILES_READ,			// waiting for a frame to be read into the raw buffer
	NN_FILES_LINE,			// waiting for a result line to be written
	NN_FILES_CLOSE			// waiting for RESULTS.CSV to be closed
} NN_FILES_STATE_E;

#define NN_FILES_PATH_LEN	32		// "/<8.3 folder>/RESULTS.CSV"
#define NN_FILES_LINE_LEN	400		// the label line: 16 labels of up to 20 bytes

static NN_FILES_STATE_E nnFilesState = NN_FILES_IDLE;
static fileOperation_t nnFileOp;			// one operation at a time; the fatfs_task echoes its address back
static char nnFolder[9];					// 8.3 folder name at the root of the card
static char nnFramePath[NN_FILES_PATH_LEN];	// "/<folder>/F0001.BIN"
static char nnCsvPath[NN_FILES_PATH_LEN];	// "/<folder>/RESULTS.CSV"
static char nnLine[NN_FILES_LINE_LEN];
static uint16_t nnIndex;					// frame number being processed
static uint16_t nnDone;						// frames classified in this run
static TickType_t nnRunStart;

/**
 * Sends one file operation to the FatFS task. Replies come back as APP_MSG_CLITASK_DISK_READ_COMPLETE or
 * APP_MSG_CLITASK_DISK_WRITE_COMPLETE with msg_parameter == &nnFileOp.
 */
static void nnFilesSend(APP_MSG_EVENT_E event, char *path, uint8_t *buffer, uint32_t length) {
	APP_MSG_T sendMsg;

	nnFileOp.fileName = path;
	nnFileOp.buffer = buffer;
	nnFileOp.length = length;
	nnFileOp.closeWhenDone = true;
	nnFileOp.unmountWhenDone = false;
	nnFileOp.deleteOnClose = false;
	nnFileOp.senderQueue = xCliTaskQueue;
	sendMsg.msg_event = event;
	sendMsg.msg_data = (uint32_t) &nnFileOp;
	sendMsg.msg_parameter = 0;
	if (xQueueSend(xFatTaskQueue, (void *) &sendMsg, __QueueSendTicksToWait) != pdTRUE) {
		xprintf("nnfiles: failed to send 0x%x to the FatFS task\n", sendMsg.msg_event);
		nnFilesState = NN_FILES_IDLE;
	}
}

/**
 * Ends the run: closes RESULTS.CSV and reports.
 */
static void nnFilesFinish(const char *why) {
	xprintf("nnfiles: %s. %d frames classified in %lus, results in %s\n",
			why, (int) nnDone, (unsigned long) (app_getElapsedMs(nnRunStart) / 1000), nnCsvPath);
	nnFilesState = NN_FILES_CLOSE;
	nnFilesSend(APP_MSG_FATFSTASK_CLOSE_FILE, nnCsvPath, NULL, 0);
}

/**
 * Asks the FatFS task for the next frame, straight into the raw buffer where a capture would land.
 * On the RP3 image the raw buffer is YUV420; the frame fills its Y plane, which is all the model reads.
 */
static void nnFilesReadNext(void) {
	snprintf(nnFramePath, sizeof(nnFramePath), "/%s/F%04d.BIN", nnFolder, (int) nnIndex);
	nnFilesState = NN_FILES_READ;
	nnFilesSend(APP_MSG_FATFSTASK_READ_FILE, nnFramePath, (uint8_t *) app_get_raw_addr(),
			app_get_raw_width() * app_get_raw_height());
}

/**
 * A frame is in the raw buffer: run the model as a capture would, and queue the result line.
 */
static void nnFilesClassify(void) {
	int8_t raw[MAX_CLASSES];
	uint8_t count = 0;
	ClassConfidenceData conf;
	TickType_t t0;
	uint32_t ms;
	int n;

	inactivity_reset();		// a long run must not put the board to sleep
	t0 = xTaskGetTickCount();
	if (cv_run(raw, &count) != kTfLiteOk) {
		nnFilesFinish("model error");
		return;
	}
	ms = app_getElapsedMs(t0);
	cv_get_confidence_data(&conf);

	n = snprintf(nnLine, sizeof(nnLine), "F%04d.BIN,%lu", (int) nnIndex, (unsigned long) ms);
	for (uint8_t i = 0; (i < count) && (n < NN_FILES_LINE_LEN - 8); i++) {
		n += snprintf(nnLine + n, sizeof(nnLine) - n, ",%d", (int) raw[i]);
	}
	for (uint8_t i = 0; (i < count) && (n < NN_FILES_LINE_LEN - 8); i++) {
		n += snprintf(nnLine + n, sizeof(nnLine) - n, ",%u", (unsigned) conf.confidence_percent[i]);
	}
	n += snprintf(nnLine + n, sizeof(nnLine) - n, "\n");
	xprintf("nnfiles: %s", nnLine);
	nnDone++;
	nnFilesState = NN_FILES_LINE;
	nnFilesSend(APP_MSG_FATFSTASK_APPEND_FILE, nnCsvPath, (uint8_t *) nnLine, (uint32_t) n);
}

/**
 * The FatFS task has finished reading a frame (or failed to find one).
 */
static void nnFilesReadComplete(void) {
	uint32_t expected = app_get_raw_width() * app_get_raw_height();

	if ((nnFileOp.res == FR_NO_FILE) || (nnFileOp.res == FR_NO_PATH)) {
		nnFilesFinish("no more frames");
	}
	else if (nnFileOp.res != FR_OK) {
		xprintf("nnfiles: reading %s failed (%d)\n", nnFramePath, (int) nnFileOp.res);
		nnFilesFinish("read error");
	}
	else if (nnFileOp.length != expected) {
		xprintf("nnfiles: %s is %lu bytes, expected %lu (%lux%lu 8-bit grayscale)\n", nnFramePath,
				(unsigned long) nnFileOp.length, (unsigned long) expected,
				(unsigned long) app_get_raw_width(), (unsigned long) app_get_raw_height());
		nnFilesFinish("wrong frame size");
	}
	else {
		nnFilesClassify();
	}
}

/**
 * The FatFS task has finished an open, append or close on RESULTS.CSV.
 */
static void nnFilesWriteComplete(void) {
	int n;

	if (nnFileOp.res != FR_OK) {
		xprintf("nnfiles: writing %s failed (%d)\n", nnCsvPath, (int) nnFileOp.res);
		nnFilesState = NN_FILES_IDLE;
		return;
	}
	switch (nnFilesState) {
	case NN_FILES_OPEN_CSV:
		// Two header lines: the class order from the model's labels, then the column names
		n = snprintf(nnLine, sizeof(nnLine), "# labels:");
		for (uint8_t i = 0; (i < metaDataFlash->class_count) && (i < MAX_CLASSES) && (n < NN_FILES_LINE_LEN - 24); i++) {
			n += snprintf(nnLine + n, sizeof(nnLine) - n, "%s%s", (i == 0) ? " " : ",", cv_getLabel(i));
		}
		n += snprintf(nnLine + n, sizeof(nnLine) - n, "\nframe,ms,raw...,pct...\n");
		xprintf("nnfiles: %s", nnLine);
		nnFilesState = NN_FILES_HEADER;
		nnFilesSend(APP_MSG_FATFSTASK_APPEND_FILE, nnCsvPath, (uint8_t *) nnLine, (uint32_t) n);
		break;
	case NN_FILES_HEADER:
		nnFilesReadNext();
		break;
	case NN_FILES_LINE:
		nnIndex++;
		nnFilesReadNext();
		break;
	case NN_FILES_CLOSE:
	default:
		nnFilesState = NN_FILES_IDLE;
		break;
	}
}

/**
 * Processes the 'nnfiles <folder> [first]' command: checks, then opens RESULTS.CSV and lets the replies drive the run.
 */
static BaseType_t prvNnFiles(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	const char *pcFolder;
	const char *pcFirst;
	BaseType_t folderLength;
	BaseType_t firstLength;

	pcFolder = FreeRTOS_CLIGetParameter(pcCommandString, 1, &folderLength);
	pcFirst = FreeRTOS_CLIGetParameter(pcCommandString, 2, &firstLength);

	if (nnFilesState != NN_FILES_IDLE) {
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "nnfiles is already running (frame %d)", (int) nnIndex);
	}
	else if ((pcFolder == NULL) || (folderLength < 1) || (folderLength > 8)) {
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "Usage: nnfiles <folder> [first]. The folder is at the root of the card, 8 characters at most");
	}
	else if (!cv_modelLoaded()) {
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "No model loaded");
	}
	else if (image_getState() != APP_IMAGE_TASK_STATE_INIT) {
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "Image task is '%s', not idle", image_getStateString());
	}
	else if ((app_get_raw_width() == 0) || (app_get_raw_height() == 0)) {
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "Camera not initialised, no raw buffer");
	}
	else {
		strncpy(nnFolder, pcFolder, (size_t) folderLength);
		nnFolder[folderLength] = '\0';
		nnIndex = (pcFirst != NULL) ? (uint16_t) atoi(pcFirst) : 1;
		if (nnIndex == 0) {
			nnIndex = 1;
		}
		nnDone = 0;
		nnRunStart = xTaskGetTickCount();
		snprintf(nnCsvPath, sizeof(nnCsvPath), "/%s/RESULTS.CSV", nnFolder);
		nnFilesState = NN_FILES_OPEN_CSV;
		nnFilesSend(APP_MSG_FATFSTASK_OPEN_FILE, nnCsvPath, NULL, 0);
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "nnfiles: starting at /%s/F%04d.BIN, %lux%lu frames",
				nnFolder, (int) nnIndex, (unsigned long) app_get_raw_width(), (unsigned long) app_get_raw_height());
	}
	return pdFALSE;
}

/**
 * Sends bytes to the WW130 to test the interface
 *
 */
static BaseType_t prvSend(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString)
{
	const char *pcParameter;
	BaseType_t lParameterStringLength;
	uint16_t numBytes;
	char ch;

	/* Get parameter */
	pcParameter = FreeRTOS_CLIGetParameter(pcCommandString, 1, &lParameterStringLength);
	if (pcParameter != NULL)
	{
		numBytes = atoi(pcParameter); // Consider using strtol for safer parsing and error checking.
		if ((numBytes > 0) && (numBytes <= WW130_MAX_PAYLOAD_SIZE))
		{
			// Write a test pattern to the buffer...
			ch = ' '; // first printable character
			for (uint16_t i = 0; i < numBytes; i++)
			{
				pcWriteBuffer[i] = ch++;
				if (ch == 0x80)
				{
					// No longer a printable character.  so start the sequence again
					ch = ' ';
				}

				// This version breaks the message into several strings, once ch reaches 0x80
				//				if (ch == 0x80) {
				//					// No longer a printable character. Next time, add a string delimiter
				//					ch = '\0';
				//				}
				//				else if (ch == 1) {
				//					// We have just written the '\0', so start the sequence again
				//					ch = ' ';
				//				}
			}
		}
		else
		{
			cli_append(&pcWriteBuffer, &xWriteBufferLen, "Must supply an integer between 1 and %d", WW130_MAX_PAYLOAD_SIZE);
		}
	}
	else
	{
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "Must supply an integer between 1 and %d", WW130_MAX_PAYLOAD_SIZE);
	}

	return pdFALSE;
}

/**
 * Capture X images
 *
 * Parameters: <numCaptures> <timerDelay>
 *
 * When the CLI capture command is run, the sensor will get initialized if it hasn't been already
 * and will "start capture". Captures one image at a time with a <timerDelay> in seconds & saves that image to SDcard and then captures the next,
 * until it reaches the total <numCaptures> set by the user.
 *
 * Once completed, the sensor state goes back to IDLE, until state changed again.
 */
static BaseType_t prvCapture(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	const char *pcParameter1;
	const char *pcParameter2;
	BaseType_t xParameter1StringLength;
	BaseType_t xParameter2StringLength;
	APP_MSG_T send_msg;
	uint16_t captures = 0;
	uint16_t timerInterval = 0;

	/* Get the first parameter */
	pcParameter1 = FreeRTOS_CLIGetParameter(pcCommandString, 1, &xParameter1StringLength);
	if (pcParameter1 != NULL)
	{
		// TODO check the parameter is a number e.g. isnumber()
		captures = atoi(pcParameter1); // Consider using strtol for safer parsing and error checking.
	}
	else
	{
		snprintf(pcWriteBuffer, xWriteBufferLen, "Error: Number of images required.\r\n");
		return pdFALSE;
	}

	if ((captures < MIN_IMAGE_CAPTURES) || (captures > MAX_IMAGE_CAPTURES)) {
		snprintf(pcWriteBuffer, xWriteBufferLen, "Error: number of images must be between %d and %d.\r\n",
				MIN_IMAGE_CAPTURES, MAX_IMAGE_CAPTURES);
		return pdFALSE;
	}

	/* Get the second parameter */
	pcParameter2 = FreeRTOS_CLIGetParameter(pcCommandString, 2, &xParameter2StringLength);
	if (pcParameter2 != NULL)
	{
		// TODO check the parameter is a number e.g. isnumber()
		timerInterval = atoi(pcParameter2); // Consider using strtol for safer parsing and error checking.
	}
	else
	{
		snprintf(pcWriteBuffer, xWriteBufferLen, "Error: Timer interval required.\r\n");
		return pdFALSE;
	}

	if ((timerInterval < MIN_IMAGE_INTERVAL) || (timerInterval > MAX_IMAGE_INTERVAL)) {
		snprintf(pcWriteBuffer, xWriteBufferLen, "Error: interval must be between %d and %d.\r\n",
				MIN_IMAGE_INTERVAL, MAX_IMAGE_INTERVAL);
		return pdFALSE;
	}

	// Parameters are valid

	if (captureRefused(pcWriteBuffer, xWriteBufferLen)) {
		return pdFALSE;
	}

	if (captures == 1) {
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "About to capture 1 image with an interval of '%u' milliseconds", timerInterval);
	}
	else {
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "About to capture %u images with an interval of '%u' milliseconds", captures, timerInterval);
	}

	// Pass the parameters in the ImageTask message queue
	send_msg.msg_data = captures;
	send_msg.msg_parameter = timerInterval;
	send_msg.msg_event = APP_MSG_IMAGETASK_STARTCAPTURE;

	if (xQueueSend(xImageTaskQueue, (void *)&send_msg, __QueueSendTicksToWait) != pdTRUE) {
		xprintf("Failed to send 0x%x to imageTask\r\n", send_msg.msg_event);
	}

	return pdFALSE;
}

/**
 * Changes the interval of the capture burst in progress, from its next image.
 *
 * executes 'interval <timerDelay>'. For the live viewer: a burst cannot be cancelled, so without
 * this a new interval would only apply from the next 'capture'. The image task applies it at its
 * next frame (image_setCaptureInterval()).
 */
static BaseType_t prvInterval(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	const char *pcParameter;
	BaseType_t lParameterStringLength;
	char *endptr;
	long interval;

	pcParameter = FreeRTOS_CLIGetParameter(pcCommandString, 1, &lParameterStringLength);
	if (pcParameter == NULL) {
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "Error: Timer interval required.");
		return pdFALSE;
	}

	interval = strtol(pcParameter, &endptr, 10);

	// Not 0: the RP camera's captureTimer cannot have a zero period (FreeRTOS asserts)
	if ((endptr == pcParameter) || (*endptr != '\0') || (interval < 1) || (interval > MAX_IMAGE_INTERVAL)) {
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "Error: interval must be between 1 and %d.", MAX_IMAGE_INTERVAL);
		return pdFALSE;
	}

	if (image_setCaptureInterval((uint32_t) interval)) {
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "Interval %ld ms from the next image", interval);
	}
	else {
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "No capture in progress: the next 'capture' sets the interval");
	}

	return pdFALSE;
}

/**
 * Turn live preview streaming on or off (see preview.c).
 *
 * Parameter: 0 = off, 1 = stream frames and skip the SD card save,
 * 2 = stream frames and save to SD as normal.
 *
 * Streaming itself is driven by captures, e.g. 'capture 1000 0'.
 */
static BaseType_t prvPreview(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	const char *pcParameter;
	BaseType_t xParameterStringLength;
	int mode;

	pcParameter = FreeRTOS_CLIGetParameter(pcCommandString, 1, &xParameterStringLength);
	if (pcParameter == NULL) {
		snprintf(pcWriteBuffer, xWriteBufferLen,
				"Error: mode required. 0=off, 1=stream (skip SD save), 2=stream+save.\r\n");
		return pdFALSE;
	}

	mode = atoi(pcParameter);
	if ((mode < PREVIEW_OFF) || (mode > PREVIEW_STREAM_AND_SAVE)) {
		snprintf(pcWriteBuffer, xWriteBufferLen,
				"Error: mode must be 0, 1 or 2.\r\n");
		return pdFALSE;
	}

	preview_setMode((PREVIEW_MODE_E)mode);

	if (mode == PREVIEW_OFF) {
		snprintf(pcWriteBuffer, xWriteBufferLen, "Preview off.\r\n");
	}
	else {
		snprintf(pcWriteBuffer, xWriteBufferLen,
				"Preview mode %d (%s). Start frames with e.g. 'capture 1000 0'.\r\n",
				mode,
				(mode == PREVIEW_STREAM) ? "SD save skipped" : "SD save kept");
	}

	return pdFALSE;
}

/**
 * Set Operational Parameter
 *
 * Parameters: <index> <value>
 *
 * An array of "operational parameters" is initialised from the configuration.txt file.
 * These are written back to the file before entering PDP.
 *
 * The values may be changed by events and by this command
 */
static BaseType_t prvSetOpParam(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	const char *pcParameter1;
	const char *pcParameter2;
	BaseType_t xParameter1StringLength;
	BaseType_t xParameter2StringLength;
	uint16_t index = 0;
	uint16_t value = 0;

	if (settingRefused(pcWriteBuffer, xWriteBufferLen)) {
		return pdFALSE;
	}

	/* Get the first parameter */
	pcParameter1 = FreeRTOS_CLIGetParameter(pcCommandString, 1, &xParameter1StringLength);
	if (pcParameter1 != NULL) {
		// TODO check the parameter is a number e.g. isnumber()
		index = atoi(pcParameter1); // Consider using strtol for safer parsing and error checking.
	}
	else {
		snprintf(pcWriteBuffer, xWriteBufferLen, "Error: Index required.\r\n");
		return pdFALSE;
	}

	if ((index < 0) || (index >= OP_PARAMETER_NUM_ENTRIES)) {
		snprintf(pcWriteBuffer, xWriteBufferLen, "Error: index must be between 0 and %d.\r\n",OP_PARAMETER_NUM_ENTRIES - 1);
		return pdFALSE;
	}

	/* Get the second parameter */
	pcParameter2 = FreeRTOS_CLIGetParameter(pcCommandString, 2, &xParameter2StringLength);
	if (pcParameter2 != NULL) {
		// TODO check the parameter is a number e.g. isnumber()
		value = atoi(pcParameter2); // Consider using strtol for safer parsing and error checking.
	}
	else {
		snprintf(pcWriteBuffer, xWriteBufferLen, "Error: value required.\r\n");
		return pdFALSE;
	}

	if (!fatfs_isValidOperationalParameter(index, value)) {
		snprintf(pcWriteBuffer, xWriteBufferLen, "Error: %d is not a valid value for op %d.\r\n", value, index);
		return pdFALSE;
	}

	// Parameters are valid
	fatfs_setOperationalParameter(index, value);

	// With automatic switching possible, op25 starts from the running camera,
	// whatever was written: the deployment's reset writes op25 = 0 on the night
	// image too, and a stale op25 would let one reading switch the camera. The
	// reply below shows the value kept.
	if ((index == OP_PARAMETER_AE_FLASH_STATE) || (index == OP_PARAMETER_SLOT_SWITCH)) {
		cameraSwitch_alignDecisionToImage();
	}

#if defined(USE_HM0360) || defined(USE_HM0360_MD)
	// The MD settings take effect on the HM0360 at once, not only at the next sleep,
	// so a viewer (or the app) sees the effect of the change straight away
	if ((index == OP_PARAMETER_MD_SENSITIVITY) || (index == OP_PARAMETER_MD_BLOCK_THRESHOLD)) {
		hm0360_md_applyMDSettings();
	}
#endif // defined(USE_HM0360) || defined(USE_HM0360_MD)

	// Persist the change to CONFIG.TXT now, so it survives the next sleep even
	// if no capture (which normally triggers the state save) happens first.
	// This is a user/app-initiated change (setop over console or BLE); runtime
	// state written directly via fatfs_setOperationalParameter (e.g. the AE
	// flash decision) deliberately does NOT persist on every write.
	{
		APP_MSG_T saveMsg;
		saveMsg.msg_event = APP_MSG_FATFSTASK_SAVE_CONFIG;
		saveMsg.msg_data = 0;
		saveMsg.msg_parameter = 0;
		if (xQueueSend(xFatTaskQueue, (void *)&saveMsg, __QueueSendTicksToWait) != pdTRUE) {
			xprintf("setop: failed to queue config save\n");
		}
	}

	snprintf(pcWriteBuffer, xWriteBufferLen, "Set OpParam %d = %d", index, fatfs_getOperationalParameter(index));
	return pdFALSE;
}

/**
 * Set Operational Parameter
 *
 * Parameters: <index> <value>
 *
 * An array of "operational parameters" is initialised from the configuration.txt file.
 * These are written back to the file before entering PDP.
 *
 * The values may be changed by events and by this command
 */
static BaseType_t prvGetOpParam(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	const char *pcParameter1;
	BaseType_t xParameter1StringLength;
	int16_t index = 0;
	uint16_t value = 0;

	/* Get the first parameter */
	pcParameter1 = FreeRTOS_CLIGetParameter(pcCommandString, 1, &xParameter1StringLength);
	if (pcParameter1 != NULL) {
		// TODO check the parameter is a number e.g. isnumber()
		index = atoi(pcParameter1); // Consider using strtol for safer parsing and error checking.
	}
	else {
		 cli_append(&pcWriteBuffer, &xWriteBufferLen, "Error: Index required.\r\n");
		 return pdFALSE;
	}

	if ((index < -1) || (index >= OP_PARAMETER_NUM_ENTRIES)) {
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "Error: index (%d) must be between -1 and %d.\r\n",
				index, OP_PARAMETER_NUM_ENTRIES - 1);

		return pdFALSE;
	}

	// Valid parameters
	if (index == -1) {
		// Send them all
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "OpParams ");
		for (uint8_t i = 0; i < OP_PARAMETER_NUM_ENTRIES; i++) {
			cli_append(&pcWriteBuffer, &xWriteBufferLen, "%d ", fatfs_getOperationalParameter(i));
		}
	}
	else {
		value = fatfs_getOperationalParameter(index);
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "OpParam %d = %d", index, value);
	}

	return pdFALSE;
}


/**
 * Return current self test bits
 *
 * Bit 14 (SELF_TEST_AI_NO_BLE) is cleared once a final reply has carried it, whoever asked (#246). It records that the
 * BLE processor missed the first message after boot; nothing else clears it, so a BLE processor that was only late
 * still learns of it from its 'selftest' on that wake.
 *
 * Bit 15 (SELF_TEST_AI_PROVISIONAL) is set if the SD card start-up has not finished, so bit 11 is not known yet
 * (warm boot, #290). The IF task then sends the final 'selfTest' unprompted once it has.
 */
static BaseType_t prvGetSelfTest(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	(void)pcCommandString;
	(void)xWriteBufferLen;
	configASSERT(pcWriteBuffer);

	// Bit 15 set if the SD card start-up has not finished; bit 14 cleared only by a final reply (selfTest.c)
	cli_append(&pcWriteBuffer, &xWriteBufferLen, "selfTest %04x", selfTest_getReplyBits());

	/* There is no more data to return after this single string, so return pdFALSE. */
	return pdFALSE;
}

/**
 * Reply with the % of the SD card used: 'sdused <n>'
 *
 * n is 0 to 100, or 255 (FATFS_SD_USED_UNKNOWN) when there is no card, the mount failed or the value cannot be
 * read. 100 means no free cluster is left. Asked for by the BLE processor for the LoRaWAN health message. Early in
 * a wake this waits for the SD card start-up (up to about 720 ms with no card), so it is not for the path to the
 * first photo.
 *
 * @param pcWriteBuffer - buffer for the reply
 * @param xWriteBufferLen - size of the buffer
 * @param pcCommandString - the command line (no parameters)
 * @return pdFALSE: the reply is complete
 */
static BaseType_t prvSdUsed(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	(void)pcCommandString;
	configASSERT(pcWriteBuffer);

	cli_append(&pcWriteBuffer, &xWriteBufferLen, "sdused %u", (unsigned int) fatfs_getSdUsedPercent());

	/* There is no more data to return after this single string, so return pdFALSE. */
	return pdFALSE;
}


/**
 * Extract a GPS string and set the device GPS coordinates
 *
 * The string must have spaces replaced by underscores, so this:
 * 	"37°48'30.50\" N 122°25'10.22\" W 500.75 Above"
 * is represented as:
 * 		"37°48'30.50\"_N_122°25'10.22\"_W_500.75_Above"
 *
 * Issue the command with enclosing quotes, so like this:
 * 		setgps "37°48'30.50\"_N_122°25'10.22\"_W_500.75_Above"
 */
static BaseType_t prvSetgps(char *pcWriteBuffer, size_t writeBufferLen, const char *pcCommandString) {
    char gpsString[128];
    char parsedGpsString[128] = {0};

    (void)pcWriteBuffer;
    (void)writeBufferLen;

    if (settingRefused(pcWriteBuffer, writeBufferLen)) {
        return pdFALSE;
    }

    const char *param;
    BaseType_t paramLen;

    // Extract the first parameter (expected to be a quoted string)
    param = FreeRTOS_CLIGetParameter(pcCommandString, 1, &paramLen);
    if (!param || paramLen == 0) {
        snprintf(pcWriteBuffer, writeBufferLen, "Error: No GPS string provided.");
        return pdFALSE;
    }

    // Copy extracted parameter into a null-terminated buffer
    if (paramLen >= sizeof(gpsString)) {
        snprintf(pcWriteBuffer, writeBufferLen, "Error: GPS string too long.");
        return pdFALSE;
    }

    strncpy(gpsString, param, paramLen);
    gpsString[paramLen] = '\0'; // Null-terminate the extracted string

    // Process the GPS string (remove escape characters if necessary)
    // Remove first and last enclosing quotes
    int j = 0;
    for (int i = 0; i < paramLen; i++) {
    	if (param[i] == '"') {
    		// skip it
    	}
    	else if (param[i] == '\\' && param[i + 1] == '"') {
            parsedGpsString[j++] = '"';
            i++; // Skip the escaped quote
        }
        else if (param[i] == '_') {
        	// replace underscore with space
        	parsedGpsString[j++] = ' ';
        }
        else {
            parsedGpsString[j++] = param[i];
        }
    }
    parsedGpsString[j] = '\0';

    xprintf("Parsed GPS string is '%s'\n", parsedGpsString);
    // Call the EXIF GPS parsing function to set coordinates
	exif_gps_parse_full_string(&exif_gps_deviceLat, &exif_gps_deviceLon, &exif_gps_deviceAlt, parsedGpsString);

	// String to return to the app
	cli_append(&pcWriteBuffer, &writeBufferLen, "Device GPS set");

    return pdFALSE; // Command execution complete
}

/**
 * Return current device GPS location
 */
static BaseType_t prvGetgps(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	(void)pcCommandString;
	(void)xWriteBufferLen;
	configASSERT(pcWriteBuffer);

	char str[30];

	exif_gps_get_coordinate_as_string(&exif_gps_deviceLat, str, sizeof(str));
	cli_append(&pcWriteBuffer, &xWriteBufferLen, "Device Location: %s ", str);

	exif_gps_get_coordinate_as_string(&exif_gps_deviceLon, str, sizeof(str));
	cli_append(&pcWriteBuffer, &xWriteBufferLen, "%s ", str);

	exif_gps_get_altitude_as_string(&exif_gps_deviceAlt, str, sizeof(str));
	cli_append(&pcWriteBuffer, &xWriteBufferLen, "%s", str);

	/* There is no more data to return after this single string, so return pdFALSE. */
	return pdFALSE;
}

/**
 * Set the deployment ID UUID string.
 * Processes the 'setdid <uuid>' command.
 */
static BaseType_t prvSetdid(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
    const char *param;
    BaseType_t paramLen;

    if (settingRefused(pcWriteBuffer, xWriteBufferLen)) {
        return pdFALSE;
    }

    param = FreeRTOS_CLIGetParameter(pcCommandString, 1, &paramLen);
    if (!param || paramLen == 0) {
        snprintf(pcWriteBuffer, xWriteBufferLen, "Error: No UUID string provided.");
        return pdFALSE;
    }
    if (paramLen != UUIDLENGTH - 1) {
        snprintf(pcWriteBuffer, xWriteBufferLen,
                 "Error: UUID must be %d characters (got %d).",
                 UUIDLENGTH - 1, (int)paramLen);
        return pdFALSE;
    }
    // TODO - possibly add further checks on the format of the UUID string.

    char uuid[UUIDLENGTH];
    strncpy(uuid, param, UUIDLENGTH - 1);
    uuid[UUIDLENGTH - 1] = '\0';

    fatfs_setDeploymentId(uuid);
    cli_append(&pcWriteBuffer, &xWriteBufferLen, "Deployment ID set to %s", uuid);
    return pdFALSE;
}

/**
 * Return the current deployment ID UUID string.
 * Processes the 'getdid' command.
 */
static BaseType_t prvGetdid(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
    (void)pcCommandString;
    char uuid[UUIDLENGTH];
    fatfs_getDeploymentId(uuid, sizeof(uuid));
    cli_append(&pcWriteBuffer, &xWriteBufferLen, "Deployment ID: %s", uuid);
    return pdFALSE;
}

/**
 * Runs exif_gps tests from within the CLI
 *
 */
static BaseType_t prvExifGpsTests(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	(void)pcCommandString;
	(void)xWriteBufferLen;
	configASSERT(pcWriteBuffer);

	exif_gps_test_all();

	/* There is no more data to return after this single string, so return pdFALSE. */
	return pdFALSE;
}

/**
 * Specify the NN projectID and version to use
 * Processes the 'loadmodel <ID> <version>' command
 */
static BaseType_t prvLoadModel(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	const char *pcParameter;
	BaseType_t lParameterStringLength;
	uint16_t projectId;
	uint16_t deploy_version;
	APP_MSG_T send_msg;
	int32_t paramLong;
	char *endptr;

	// Process first parameter for project ID
	pcParameter = FreeRTOS_CLIGetParameter(pcCommandString, 1, &lParameterStringLength);

	paramLong = strtol(pcParameter, &endptr, 10);

	if (endptr == pcParameter || paramLong < 0 || paramLong > 65535) {
		snprintf(pcWriteBuffer, xWriteBufferLen, "Must supply project ID in range 0-65535");
		return pdFALSE;
	}
	projectId = (uint16_t)paramLong;

	// Process first parameter for deploy_version
	pcParameter = FreeRTOS_CLIGetParameter(pcCommandString, 2, &lParameterStringLength);
	paramLong = strtol(pcParameter, &endptr, 10);

	if (endptr == pcParameter || paramLong < 1 || paramLong > 65535) {
		snprintf(pcWriteBuffer, xWriteBufferLen, "Must supply deploy_version in range 0-65535");
		return pdFALSE;
	}
	deploy_version = (uint16_t)paramLong;

	// Now send a message to Image Task Queue
	send_msg.msg_event = APP_MSG_IMAGETASK_NN_UPDATE_MODEL;
	send_msg.msg_data = projectId;			 // Pass project_id in msg_data
	send_msg.msg_parameter = deploy_version; // Pass deploy_version in msg_parameter

	if (xQueueSend(xImageTaskQueue, (void *)&send_msg, __QueueSendTicksToWait) == pdTRUE) {
		snprintf(pcWriteBuffer, xWriteBufferLen, "Requested model update to %dV%d.TFL", projectId, deploy_version);
	}
	else {
		snprintf(pcWriteBuffer, xWriteBufferLen, "Failed to send model update request");
	}

	return pdFALSE;
}


/**
 * Erase the NN model
 * Processes the 'erasemodel' command
 */
static BaseType_t prvEraseModel(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	(void)pcCommandString;
	(void)xWriteBufferLen;
	configASSERT(pcWriteBuffer);

	APP_MSG_T send_msg;

	// Now send a message to Image Task Queue
	send_msg.msg_event = APP_MSG_IMAGETASK_NN_ERASE_MODEL;

	if (xQueueSend(xImageTaskQueue, (void *)&send_msg, __QueueSendTicksToWait) == pdTRUE) {
		snprintf(pcWriteBuffer, xWriteBufferLen, "Requested NN model is erased");
	}
	else {
		snprintf(pcWriteBuffer, xWriteBufferLen, "Failed to send model erase request");
	}

	/* There is no more data to return after this single string, so return pdFALSE. */
	return pdFALSE;
}

#if defined(USE_HM0360) || defined(USE_HM0360_MD)
/**
 * Sets motion detection sensitivity (op 17):
 *
 * 1 = low
 * 2 = medium
 * 3 = high
 *
 * There is no 'off' (24 Oct 2026): op 11 = 0 switches motion detection off.
 */
static BaseType_t prvMd(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {
	const char *pcParameter;
	BaseType_t lParameterStringLength;
	uint16_t sensitivity;

	if (settingRefused(pcWriteBuffer, xWriteBufferLen)) {
		return pdFALSE;
	}

	/* Get parameter */
	pcParameter = FreeRTOS_CLIGetParameter(pcCommandString, 1, &lParameterStringLength);
	if (pcParameter != NULL) {
		char *endptr;
		long sensitivity_long = strtol(pcParameter, &endptr, 10);

		if (endptr == pcParameter || *endptr != '\0'
				|| !fatfs_isValidOperationalParameter(OP_PARAMETER_MD_SENSITIVITY, (uint16_t) sensitivity_long)) {
			cli_append(&pcWriteBuffer, &xWriteBufferLen, "Error: Sensitivity must be 1, 2 or 3 (op 11 = 0 switches MD off).");
		}
		else {
			sensitivity = (uint16_t)sensitivity_long;
			fatfs_setOperationalParameter(OP_PARAMETER_MD_SENSITIVITY, sensitivity);
			if (hm0360_md_setSensitivity(sensitivity) == HX_CIS_NO_ERROR) {
				cli_append(&pcWriteBuffer, &xWriteBufferLen, "MD sensitivity set to %u", sensitivity);
			}
			else {
				// op 17 is saved anyway: image_sleepNow() applies it before the next DPD
				cli_append(&pcWriteBuffer, &xWriteBufferLen, "MD sensitivity saved as %u, but the HM0360 did not respond", sensitivity);
			}
		}
	}
	else {
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "Error: Missing sensitivity parameter.");
	}

	return pdFALSE;
}

/**
 * Reinitialise HM0360 registers
 *
 * executes 'inithm0360' command
 *
 */
static BaseType_t prvReinitHM0360(char *pcWriteBuffer, size_t xWriteBufferLen, const char *pcCommandString) {

	HX_CIS_ERROR_E ret;

	(void)pcCommandString;
	(void)xWriteBufferLen;
	configASSERT(pcWriteBuffer);

	ret = hm0360_md_reInitialise();

	if (ret == HX_CIS_NO_ERROR) {
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "OK");
	}
	else {
		cli_append(&pcWriteBuffer, &xWriteBufferLen, "Error.");
	}

	/* There is no more data to return after this single string, so return pdFALSE. */
	return pdFALSE;
}

#endif // defined(USE_HM0360) || defined(USE_HM0360_MD)

/********************************** Private Functions - Other *************************************/

/**
 * UART interrupt callback.
 *
 * Called after a character is received and placed in rxChar.
 * Wakes the waiting command processor task
 *
 * cli_task_id was set by the xTaskCreate()
 */
static void vCmdLineTask_cb(void)
{
	BaseType_t xHigherPriorityTaskWoken;

#ifdef USEQUEUE
	APP_MSG_T send_msg;
	send_msg.msg_data = 0; // TODO - put the character here?
	send_msg.msg_event = APP_MSG_CLITASK_RXCHAR;

	xQueueSendFromISR(xCliTaskQueue, &send_msg, &xHigherPriorityTaskWoken);
	if (xHigherPriorityTaskWoken)
	{
		taskYIELD();
	}

#else
	xHigherPriorityTaskWoken = pdFALSE;
	vTaskNotifyGiveFromISR(cli_task_id, &xHigherPriorityTaskWoken);
	portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
#endif // USEQUEUE
}

/**
 * Process a single character that has arrived from the console UART.
 *
 * The characters are accumulated in cliInBuffer[]
 *
 * When a \n arrives FreeRTOS_CLIProcessCommand() processes cliInBuffer[]
 * and places the result in cliOutBuffer[], which is then printed to the console.
 *
 */
static void processSingleCharacter(char rxChar)
{
	static uint16_t index = 0; /* Index into cliBuffer */
	BaseType_t xMore;

#ifdef ORIGINAL
	uint16_t i;
	char outChar;
#endif // ORIGINAL

	switch (rxChar)
	{
	case (0x08):
		// Backspace
		if (index > 0)
		{
			index--;
			xprintf("\x08 \x08");
		}
		fflush(stdout);
		break;

	case (0x03):
		//^C abort
		index = 0;
		xprintf("^C");
		XP_YELLOW;
		xprintf("\ncmd> ");
		XP_WHITE;
		break;

	case '\r':
		// Ignore. Take action on '\n' only
		break;

	case '\n': {
		xprintf("\r\n");
		// Null terminate the string in the receive buffer for safety
		cliInBuffer[index] = '\0';

		// Evaluate the command - loop while the registered command returns true.
		// e.g. a "dir" command loops through for every directory entry
		do {
			memset(cliOutBuffer, 0, CLI_OUTPUT_BUF_SIZE);
			binaryLength = NOTBINARY; // This is the default if the response is a string. A function returning binary data will set this to the length of the bainary data
			xMore = FreeRTOS_CLIProcessCommand(cliInBuffer, cliOutBuffer, CLI_OUTPUT_BUF_SIZE);
			/* If xMore == pdTRUE, then output buffer contains no null termination, so
			 *  we know it is OUTPUT_BUF_SIZE. If pdFALSE, we can use strlen.
			 */
			//						for (x = 0; x < (xMore == pdTRUE ? OUTPUT_BUF_SIZE : strlen(output)) ; x++) {
			//							char outChar = *(output + x);
			//							if (outChar != 0) {
			//								putchar(outChar);
			//							}
			//						}
#ifdef ORIGINAL
			// print the output[] cliBuffer until the first zero
			for (i = 0; i < CLI_OUTPUT_BUF_SIZE; i++)
			{
				outChar = *(cliOutBuffer + i);
				if (outChar == 0)
				{
					break;
				}
				putchar(outChar);
			}
#else
			// Surely this is the same at the putchar loop?
			xprintf("%s\n", cliOutBuffer);
#endif // ORIGINAL
		} while (xMore != pdFALSE);

		// New prompt
		index = 0;
		XP_YELLOW;
		xprintf("cmd> ");
		XP_WHITE;
		fflush(stdout);
		break;
	} // '\n\'

	default:
		// 'normal' characters
		if (index < CLI_CMD_LINE_BUF_SIZE)
		{
			putchar(rxChar);
			cliInBuffer[index++] = rxChar;
			fflush(stdout);
		}
		else
		{
			// Throw away data and beep terminal
			putchar(0x07);
			fflush(stdout);
		}
		break;

	} // switch
}

/**
 * String utility
 */
static bool startsWith(char *a, const char *b)
{
	if (strncmp(a, b, strlen(b)) == 0)
		return 1;
	return 0;
}

/**
 * Holds a command from the BLE processor until the settings are final, unless it is safe to run at once
 *
 * Since the wake message goes first (#56), the BLE processor sends its queued app commands (e.g. setop) while the
 * FatFS task may still be loading CONFIG.TXT, which would then overwrite them. So everything except the commands
 * of the wake sequence and plain reads waits until the FatFS task has finished with the card (CONFIG.TXT loaded,
 * or no card: the fast-start record). That is about 300 ms after the boot; the BLE processor waits up to 10 s.
 *
 * @param rxString = the command line
 */
static void waitForSettingsIfNeeded(const char *rxString) {
	static const char * const runAtOnce[] = { "selftest", "setutc", "getutc", "ver" };
	size_t wordLength;
	uint8_t i;

	if (fatfs_isSdReady()) {
		return;
	}

	wordLength = strcspn(rxString, " ");
	for (i = 0; i < (sizeof(runAtOnce) / sizeof(runAtOnce[0])); i++) {
		if ((wordLength == strlen(runAtOnce[i])) && (strncmp(rxString, runAtOnce[i], wordLength) == 0)) {
			return;
		}
	}

	xprintf("Holding '%s' until the settings are loaded\n", rxString);
	while (!fatfs_isSdReady()) {
		vTaskDelay(pdMS_TO_TICKS(10));
	}
}

/**
 * Process a whole line of characters received from the WW130 over I2C.
 *
 * Calls FreeRTOS_CLIProcessCommand() to process the command.
 *
 * This places the result in cliOutBuffer[], which is then printed to the console.
 * The response is also queued an sent back to the WW130 via the if_task.
 *
 * An unrecognised command will receive: 'Command not recognised.  Enter 'help' to view a list of available commands.'
 * Note: NOT in ISR.
 *
 * TODO - fix the case when FreeRTOS_CLIProcessCommand() returns > 1 line.
 */
static void processCommand(char *rxString) {
	BaseType_t xMore = false;
	APP_MSG_T send_msg;

	char semaphore[120];

	if (simNoReply) {
		// 'simfault noreply': the IF task now waits in I2C_RX for a reply that never comes
		simNoReply = false;
		XP_LT_RED;
		xprintf("simfault: no reply to '%s'\n", rxString);
		XP_WHITE;
		return;
	}

	processingWW130Command = true;

	do {
		// Wait till previous I2C comms transmission is done. If it never is, reply anyway (see I2C_TX_WAIT_MS): the IF
		// task is waiting in I2C_RX for this reply, and its read gives the semaphore back.
		cliState = "Waiting for the I2C TX semaphore";
		if (!ifTask_takeI2cTx("CLI reply", I2C_TX_WAIT_MS)) {
			ifTask_describeI2cTx(semaphore, sizeof(semaphore));
			errorLog_add("CLI reply to '%s' waited %ums for the I2C TX semaphore, sent anyway. Semaphore %s",
					rxString, (unsigned) I2C_TX_WAIT_MS, semaphore);
		}
		cliState = "Running a command from the BLE processor";

		memset(cliOutBuffer, 0, CLI_OUTPUT_BUF_SIZE);
		binaryLength = NOTBINARY; // This is the default if the response is a string. A function returning binary data will set this to the length of the binary data
		xMore = FreeRTOS_CLIProcessCommand(rxString, cliOutBuffer, CLI_OUTPUT_BUF_SIZE);

		// Truncate the long 'Command not recognised.  Enter 'help' to view a list of available commands.' message
		// TODO manage other error messages that come from the same source
		if (startsWith(cliOutBuffer, "Command not recognised")) {
			strcpy(cliOutBuffer, "Unrecognised");
		}

		// The last line of a string reply is what ends the command for the BLE processor and the app (#314,
		// ww-hardware #98): never send it empty, which may not show in the app
		if ((binaryLength < 0) && (xMore == pdFALSE) && (cliOutBuffer[0] == '\0')) {
			strcpy(cliOutBuffer, "OK");
		}

		// Send back to MKL62BA - msg_data is the string
		send_msg.msg_data = (uint32_t)cliOutBuffer;

		if (processingWW130Command) {
			// the first message in response to a CLI command is this one:
			if (binaryLength >= 0) {
				// This shows that the command is returning binary data, as opposed to a string
				send_msg.msg_event = APP_MSG_IFTASK_I2CCOMM_CLI_BINARY_RESPONSE;
				send_msg.msg_parameter = (uint32_t)binaryLength; // msg_parameter is the length passed to us from the cli-parsing functions.
			}
			else {
				xprintf("%s\n", cliOutBuffer);
				send_msg.msg_parameter = strnlen((char *)cliOutBuffer, CLI_OUTPUT_BUF_SIZE);
				send_msg.msg_event = APP_MSG_IFTASK_I2CCOMM_CLI_STRING_RESPONSE;
			}
		}
		else {
			// If there is more than one line from the CLI response then send this message:
			if (binaryLength >= 0) {
				send_msg.msg_event = APP_MSG_IFTASK_I2CCOMM_CLI_BINARY_CONTINUES;
				send_msg.msg_parameter = (uint32_t)binaryLength; // msg_parameter is the length passed to us from the cli-parsing functions.
			}
			else {
				xprintf("%s\n", cliOutBuffer);
				send_msg.msg_parameter = strnlen((char *)cliOutBuffer, CLI_OUTPUT_BUF_SIZE);
				send_msg.msg_event = APP_MSG_IFTASK_I2CCOMM_CLI_STRING_CONTINUES;
			}
		}

		if ((binaryLength < 0) && (xMore != pdFALSE)) {
			// More lines of this command's output follow: the IF task sends this one as type 12, and only the last
			// as the reply, type 4 (#314)
			send_msg.msg_parameter |= IFTASK_LINE_IS_EVENT;
		}

		if (xQueueSend(xIfTaskQueue, (void *)&send_msg, __QueueSendTicksToWait) != pdTRUE) {
			// The IF task will never see the reply: give the semaphore back, or the next reply waits for it
			ifTask_giveI2cTx("CLI: reply queue send failed");
			errorLog_add("IF task queue full: CLI reply dropped (event 0x%04x)", send_msg.msg_event);
			xMore = pdFALSE;
		}

		processingWW130Command = false;

	} while (xMore != pdFALSE);

	processingWW130Command = false;
	cliState = "Idle";
}


/********************************** FreeRTOS Task  *************************************/

/* =| vCmdLineTask |======================================
 *
 * The command line task provides a prompt on the serial
 *  interface and takes input from the user to evaluate
 *  via the FreeRTOS+CLI parser.
 *
 * NOTE: FreeRTOS+CLI is part of FreeRTOS+ and has
 *  different licensing requirements. Please see
 *  http://www.freertos.org/FreeRTOS-Plus for more information
 *
 *  CGP. Looks like:
 *  (1)		This task enables the interrupt UART interrupt and registers a callback
 *  (2)		It sits in a loop calling MXC_UART_TransactionAsync() which waits for the callback
 *  		to release the task with vTaskNotifyGiveFromISR()
 *  (3)		When released it processes character(s) and calls FreeRTOS_CLIProcessCommand() when appropriate
 *
 * =======================================================
 */
static void vCmdLineTask(void *pvParameters) {
	char rxChar;
	DEV_UART_PTR dev_uart_ptr;
	DEV_BUFFER rx_buffer;
	APP_MSG_T rxMessage;
	// APP_MSG_T       send_msg;
	APP_MSG_EVENT_E event;
	uint32_t rxData;
	APP_MSG_T send_msg;

    XP_CYAN;
    // Observing these messages confirms the initialisation sequence
    xprintf("Starting CLI Task\n");
    XP_WHITE;

	/* Register available CLI commands */
	vRegisterCLICommands();

	xprintf("\nEnter 'help' to view a list of available commands.\n");
	XP_YELLOW;
	xprintf("cmd> ");
	XP_WHITE;
	fflush(stdout);

	// Prepare the console UART for interrupt-driven receive of characters into rxChar
	dev_uart_ptr = hx_drv_uart_get_dev(USE_DW_UART_0);
	dev_uart_ptr->uart_open(UART_BAUDRATE_921600);
	dev_uart_ptr->uart_control(UART_CMD_SET_RXCB, (UART_CTRL_PARAM)vCmdLineTask_cb);

	rx_buffer.buf = (void *)&rxChar;
	rx_buffer.len = NUMRXCHARACTERS;

	// Enable console UART to receive characters, interrupt-driven
	dev_uart_ptr->uart_control(UART_CMD_SET_RXINT_BUF, (UART_CTRL_PARAM)&rx_buffer);
	dev_uart_ptr->uart_control(UART_CMD_SET_RXINT, (UART_CTRL_PARAM)1);

	barrier_ready(&startupBarrier);		// Call a function when every task reaches this point

	for(;;) {
		if (xQueueReceive(xCliTaskQueue, &(rxMessage), __QueueRecvTicksToWait) == pdTRUE) {

			event = rxMessage.msg_event;
			rxData = rxMessage.msg_data;

#if 0
			// If enabled this section of code prints the events received (including CLI characters 1 at a time)

			// convert event to a string
			const char * eventString;
			if ((event >= APP_MSG_CLITASK_FIRST) && (event < APP_MSG_CLITASK_LAST)) {
				eventString = cliTaskEventString[event - APP_MSG_CLITASK_FIRST];
			}
			else {
				eventString = "Unexpected";
			}

			XP_LT_CYAN
			xprintf("\nCLI Task ");
			XP_WHITE;
			xprintf("received event '%s' (0x%04x). RX data = 0x%08x\r\n", eventString, event, rxData);
#endif
			// For now, switch on event
			switch (event) {

			case APP_MSG_CLITASK_RXCHAR:
				// Character has arrived from the UART (user types at console)

				// extend the inactivity period (e.g. from 3s to 60s) so the deveice does not enter DPD while debugging
				inactivity_setPeriod(INACTIVITYTIMEOUTCLI);

				// process the character - calling the CLI command as necessary, for a console output
				processSingleCharacter(rxChar);

				// Reset the cliBuffer then re-enable the interrupts
				rx_buffer.buf = (void *)&rxChar;
				rx_buffer.len = NUMRXCHARACTERS;

				dev_uart_ptr->uart_control(UART_CMD_SET_RXINT_BUF, (UART_CTRL_PARAM)&rx_buffer);
				dev_uart_ptr->uart_control(UART_CMD_SET_RXINT, (UART_CTRL_PARAM)1);

				break;

			case APP_MSG_CLITASK_RXI2C:
				// String has arrived via I2C from BLE processor (IF task)
				// When a CLI command is dispatched it is handled by processSingleCharacter()
				waitForSettingsIfNeeded((char *)rxData);
				processCommand((char *)rxData);
				break;

			case APP_MSG_CLITASK_DISK_WRITE_COMPLETE:
				// An nnfiles run: RESULTS.CSV was opened, appended to or closed
				if ((nnFilesState != NN_FILES_IDLE) && (rxMessage.msg_parameter == (uint32_t) &nnFileOp))
				{
					nnFilesWriteComplete();
					break;
				}
				// xprintf("Res code %d\n", data);	// This is the same as fileOp.res

				// A camreg save uses its own fileOperation_t. The fatfs_task echoes
				// the fileOperation_t pointer in msg_parameter, so a camreg save
				// completion can be told apart from a 'writefile' completion.
				if (camRegWritePending && (rxMessage.msg_parameter == (uint32_t) &camRegFileOp))
				{
					camRegWritePending = false;
					// rxData is the FRESULT (also valid when the SD was not mounted)
					if (rxData) {
						xprintf("Error writing '%s'. Result code: %d\n",
								camRegFileOp.fileName, (int) rxData);
					}
					else {
						xprintf("Saved %d bytes to '%s'\n",
								(int)camRegFileOp.length, camRegFileOp.fileName);
					}
					break;
				}
				// The fileOp structure should have the results
				if (fileOp.res)
				{
					snprintf(cliOutBuffer, WW130_MAX_PAYLOAD_SIZE, "Error writing to '%s'. Result code: %d", fileOp.fileName, fileOp.res);
					xprintf("%s\n", cliOutBuffer);
				}
				else
				{
					snprintf(cliOutBuffer, WW130_MAX_PAYLOAD_SIZE, "Wrote %d bytes to '%s'.", (int)fileOp.length, fileOp.fileName);
					xprintf("%s\n", cliOutBuffer);
					//					// I guess we should print the buffer now...
					//					XP_LT_GREY;
					//					printf_x_printBuffer(fileOp.buffer, fileOp.length);
					//					XP_WHITE;
				}
				// should send APP_MSG_IFTASK_I2CCOMM_CLI_STRING_RESPONSE to ifTask
				// TODO - do we need to take the semaphore?
				// Wait till previous I2C comms transmission is done.
				// xSemaphoreTake(xI2CTxSemaphore, portMAX_DELAY);
				send_msg.msg_data = (uint32_t)cliOutBuffer;
				// The command replied "About to ..." already: this line is extra, type 12 (#314)
				send_msg.msg_parameter = strnlen((char *)cliOutBuffer, CLI_OUTPUT_BUF_SIZE) | IFTASK_LINE_IS_EVENT;
				send_msg.msg_event = APP_MSG_IFTASK_I2CCOMM_CLI_STRING_RESPONSE;
				if (xQueueSend(xIfTaskQueue, (void *)&send_msg, __QueueSendTicksToWait) != pdTRUE)
				{
					xprintf("send_msg=0x%x fail\r\n", send_msg.msg_event);
				}
				break;

			case APP_MSG_CLITASK_DISK_READ_COMPLETE:
				// An nnfiles run: a frame was read into the raw buffer (or was not there)
				if ((nnFilesState == NN_FILES_READ) && (rxMessage.msg_parameter == (uint32_t) &nnFileOp))
				{
					nnFilesReadComplete();
					break;
				}
				// xprintf("Res code %d\n", data);	// This is the same as fileOp.res
				//  the fileOp structure should have the results
				if (fileOp.res)
				{
					snprintf(cliOutBuffer, WW130_MAX_PAYLOAD_SIZE, "Error reading from '%s'. Result code: %d", fileOp.fileName, fileOp.res);
					xprintf("%s\n", cliOutBuffer);
				}
				else
				{
					snprintf(cliOutBuffer, WW130_MAX_PAYLOAD_SIZE, "Read %d bytes from '%s'.", (int)fileOp.length, fileOp.fileName);
					xprintf("%s\n", cliOutBuffer);
					// I guess we should print the buffer now...
					XP_LT_GREY;
					printf_x_printBuffer(fileOp.buffer, fileOp.length);
					XP_WHITE;
				}

				// should send APP_MSG_IFTASK_I2CCOMM_CLI_STRING_RESPONSE to ifTask
				// TO - do wee need to take the semaphore?
				// Wait till previous I2C comms transmission is done.
				// xSemaphoreTake(xI2CTxSemaphore, portMAX_DELAY);
				send_msg.msg_data = (uint32_t)cliOutBuffer;
				// The command replied "About to ..." already: this line is extra, type 12 (#314)
				send_msg.msg_parameter = strnlen((char *)cliOutBuffer, CLI_OUTPUT_BUF_SIZE) | IFTASK_LINE_IS_EVENT;
				send_msg.msg_event = APP_MSG_IFTASK_I2CCOMM_CLI_STRING_RESPONSE;
				if (xQueueSend(xIfTaskQueue, (void *)&send_msg, __QueueSendTicksToWait) != pdTRUE)
				{
					xprintf("send_msg=0x%x fail\r\n", send_msg.msg_event);
				}
				break;

			default:

				break;
			} // switch()
		}

	} // for(;;)
}

/**
 * Register CLI commands
 */
static void vRegisterCLICommands(void)
{
	FreeRTOS_CLIRegisterCommand(&xTaskStats);
	FreeRTOS_CLIRegisterCommand(&xTaskState);

	//	FreeRTOS_CLIRegisterCommand( &xVerbose );
	FreeRTOS_CLIRegisterCommand(&xAssert);
	FreeRTOS_CLIRegisterCommand(&xReset);
	FreeRTOS_CLIRegisterCommand(&xDpd);
	FreeRTOS_CLIRegisterCommand(&xHardFault);
	FreeRTOS_CLIRegisterCommand(&xWdt);
	FreeRTOS_CLIRegisterCommand(&xFreeze);

	FreeRTOS_CLIRegisterCommand(&xStatus);
	FreeRTOS_CLIRegisterCommand(&xBle);			// BLE processor unresponsive flag
	FreeRTOS_CLIRegisterCommand(&xSimFault);	// simulate a fault, to test the error diagnostics
	FreeRTOS_CLIRegisterCommand(&xVer);
	FreeRTOS_CLIRegisterCommand(&xCamera);
	FreeRTOS_CLIRegisterCommand(&xSlots);		// Report firmware slots and camera variants
	FreeRTOS_CLIRegisterCommand(&xXipState);	// Saved-state records in flash, and their bench test
	FreeRTOS_CLIRegisterCommand(&xRtcCal);		// The RTC calibration, kept in the board record (#245)
	FreeRTOS_CLIRegisterCommand(&xSwitchSlot);	// Boot the other slot (day/night camera change)
	FreeRTOS_CLIRegisterCommand(&xLight);		// On-demand light-sensor check
	FreeRTOS_CLIRegisterCommand(&xEnable);
	FreeRTOS_CLIRegisterCommand(&xDisable);

	FreeRTOS_CLIRegisterCommand(&xI2C);

	FreeRTOS_CLIRegisterCommand(&xCamReg);	// Read/write camera sensor registers (staged writes persist)
#ifdef USE_RP3
	FreeRTOS_CLIRegisterCommand(&xVcm);	// Focus lens (VCM) position
#endif // USE_RP3

	FreeRTOS_CLIRegisterCommand(&xWriteFile);
	FreeRTOS_CLIRegisterCommand(&xReadFile);
	FreeRTOS_CLIRegisterCommand(&xSend);
	FreeRTOS_CLIRegisterCommand(&xCapture);
	FreeRTOS_CLIRegisterCommand(&xInterval);	// Changes the interval of the capture in progress
	FreeRTOS_CLIRegisterCommand(&xPreview);	// Live image preview streaming on the console UART
	FreeRTOS_CLIRegisterCommand(&xNnFiles);	// Run the model on frames from the SD card

	FreeRTOS_CLIRegisterCommand(&xSetGps);
	FreeRTOS_CLIRegisterCommand(&xGetGps);
	FreeRTOS_CLIRegisterCommand(&xGpsTests); // Runs several UTC tests
	FreeRTOS_CLIRegisterCommand(&xSetDid);	// Sets deployment ID UUID string
	FreeRTOS_CLIRegisterCommand(&xGetDid);	// Gets deployment ID UUID string
	FreeRTOS_CLIRegisterCommand(&xLoadModel); // Load NN model by project and version number
	FreeRTOS_CLIRegisterCommand(&xEraseModel); // Erase NN model
	FreeRTOS_CLIRegisterCommand(&xSetUtc);		// Sets time from a UTC string
	FreeRTOS_CLIRegisterCommand(&xGetUtc);	// Prints UTC time (once)

	FreeRTOS_CLIRegisterCommand(&xUtcTests); // Runs several UTC tests
	FreeRTOS_CLIRegisterCommand(&xTimeN);	// Prints UTC time (many times)

	FreeRTOS_CLIRegisterCommand(&xSetOpParam);	// Sets an Operational Parameter
	FreeRTOS_CLIRegisterCommand(&xGetOpParam);	// Gets an Operational Parameter
	FreeRTOS_CLIRegisterCommand(&xGetSelfTest);	// Gets self test bits
	FreeRTOS_CLIRegisterCommand(&xSdUsed);		// % of the SD card used (answers with no card too)

	FreeRTOS_CLIRegisterCommand( &xFormat );

#if defined(USE_HM0360) || defined(USE_HM0360_MD)
	FreeRTOS_CLIRegisterCommand(&xMd);	// Sets motion detection sensitivity
	FreeRTOS_CLIRegisterCommand(&xReinitHM0360);	// Reinitialise HM0360 long register list
#endif // defined(USE_HM0360) || defined(USE_HM0360_MD)

#ifdef WW500_C00
	FreeRTOS_CLIRegisterCommand(&xLedFlash);	// Test the ledFlash code
#endif // WW500_C00
}

/********************************** Public Functions  *************************************/

/**
 * Creates the CLI task.
 *
 * The task itself registers the commands and sets up the UART interrupt and ISR callback.
 *
 * Not sure how bug the stack needs to be...
 */
TaskHandle_t cli_createTask(int8_t priority, APP_WAKE_REASON_E wakeReason) {

	woken = wakeReason;

	if (priority < 0)
	{
		priority = 0;
	}

	xCliTaskQueue = xQueueCreate(CLI_TASK_QUEUE_LEN, sizeof(APP_MSG_T));
	if (xCliTaskQueue == 0)
	{
		xprintf("Failed to create xCliTaskQueue\n");
		configASSERT(0); // TODO add debug messages?
	}

	if (xTaskCreate(vCmdLineTask, (const char *)"CLI",
					3 * configMINIMAL_STACK_SIZE + CLI_CMD_LINE_BUF_SIZE + CLI_OUTPUT_BUF_SIZE,
					NULL, priority,
					&cli_task_id) != pdPASS)
	{
		xprintf("Failed to create vCmdLineTask\n");
		configASSERT(0); // TODO add debug messages?
	}

	return cli_task_id;
}

/**
 * Returns the internal state as a number
 * (in this task we have no states)
 */
uint16_t cli_getState(void)
{
	return 0;
}

/**
 * Returns what the task is doing, as a string: idle, running a command from the BLE processor, or waiting for the
 * I2C TX semaphore to reply (2 Dec 2026)
 */
const char *cli_getStateString(void)
{
	return cliState;
}

/**
 * @brief Safely append formatted text into a FreeRTOS CLI output buffer.
 *
 * This helper wraps vsnprintf() and manages both the output pointer and the
 * remaining buffer length. It ensures that:
 *   - Text is only appended if it fits entirely within the remaining space.
 *   - The buffer pointer (*buf) is advanced by the number of characters written.
 *   - The remaining length (*len) is reduced accordingly.
 *   - The buffer is always null-terminated.
 *
 * This function is intended as a safe replacement for patterns like:
 * 	pcWriteBuffer += snprintf(pcWriteBuffer, xWriteBufferLen, ...);
 *
 * @param[in,out] buf   Pointer to the current write pointer within the output buffer.
 *                      On success, this is advanced past the newly written text.
 *
 * @param[in,out] len   Pointer to the remaining buffer length. On success, this is
 *                      reduced by the number of characters written. Set to zero if
 *                      truncation occurs.
 *
 * @param[in]     fmt   printf-style format string.
 *
 * @return pdTRUE  if the formatted text was fully written into the buffer.
 * @return pdFALSE if the output was truncated or an encoding error occurred.
 */

BaseType_t cli_append(char **buf, size_t *len, const char *fmt, ...) {
    if (*len == 0) {
        return pdFALSE; // no space left
    }

    va_list args;
    va_start(args, fmt);
    int written = vsnprintf(*buf, *len, fmt, args);
    va_end(args);

    if (written < 0 || written >= *len) {
        // Truncated or error — stop writing
        (*buf)[*len - 1] = '\0';  // ensure null termination
        *len = 0;
        return pdFALSE;
    }

    *buf += written;
    *len -= written;
    return pdTRUE;
}

