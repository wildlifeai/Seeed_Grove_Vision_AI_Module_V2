/*
 * if_task.h
 *
 *  Created on: 12 Aug 2024
 *      Author: CGP
 *
 * This task handles communications between the Seeed board and the WW130
 */

#ifndef APP_WW_PROJECTS_WW500_MD_IF_TASK_H_
#define APP_WW_PROJECTS_WW500_MD_IF_TASK_H_

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include "WE2_device.h"
#include "WE2_core.h"
#include "board.h"

#include "queue.h"
#include "i2c_comm.h"
#include "ww500_md.h"


// Although Himax allows 256, this gives a total length of 256 + 32
// The WW130 can't handle more than 255
// On the WW130 I have chosen 244 which matches the max length for the BLE NUS payload.
// But choose a number which is a multiple of 32 (I don't understand the cache invalidation...)
// TODO check for any connection with FreeRTOS configCOMMAND_INT_MAX_OUTPUT_SIZE (256)
#define WW130_MAX_PAYLOAD_SIZE			244
#define PADDING_ALIGN_SCB_DCACHE (256 - (I2CCOMM_HEADER_SIZE + WW130_MAX_PAYLOAD_SIZE + I2CCOMM_CHECKSUM_SIZE))

#define WW130_MAX_WBUF_SIZE   (I2CCOMM_HEADER_SIZE + WW130_MAX_PAYLOAD_SIZE + I2CCOMM_CHECKSUM_SIZE + PADDING_ALIGN_SCB_DCACHE)
#define WW130_MAX_RBUF_SIZE   (I2CCOMM_HEADER_SIZE + WW130_MAX_PAYLOAD_SIZE + I2CCOMM_CHECKSUM_SIZE + PADDING_ALIGN_SCB_DCACHE)

/**
 * The states for the if_task
 * Must match the ifTaskStateString[] array in if_task.c
 *
 * Earlier we had states APP_IF_STATE_I2C_SLAVE_TX and APP_IF_STATE_I2C_SLAVE_RX
 * but they were not used, and so removed together with other dead code
 * relating to these states.
 *
 * APP_IF_STATE_PA0 seems only used for testing. We might want to delete it later.
 *
 * APP_IF_STATE_NUMSTATES is only used to establish the number of states
 */
typedef enum {
	APP_IF_STATE_UNINIT						=0x0000,	// Uninitialised - before task starts
	APP_IF_STATE_IDLE						=0x0001,	// While nothing else is happening
	APP_IF_STATE_I2C_RX						=0x0002,	// I2C data arrives from master (exchange initiated by master)
	APP_IF_STATE_I2C_TX						=0x0003,	// I2C is transmitting to master (exchange initiated by master)
	APP_IF_STATE_PA0						=0x0004,	// Used in testing inter-processor communications interrupt
	APP_IF_STATE_DISK_OP					=0x0005,
	APP_IF_STATE_NUMSTATES					=0x0006
} APP_IF_STATE_E;

/**
 * \enum I2CCOMM_FEATURE_E
 *
 * This is borrowed from evt_i2ccomm.h - we don't need all of the features from that.
 *
 * \brief this enumeration use in i2c communication library, define the supported feature.
 */
typedef enum
{
    I2CCOMM_FEATURE_SYS                 = 0x00, /**< SUPPORT FEATURE: system information*/
    I2CCOMM_FEATURE_REG_ACCES           = 0x10, /**< SUPPORT FEATURE: WE-I Register read/write*/
    I2CCOMM_FEATURE_GPIO_CTRL           = 0x11,
    I2CCOMM_FEATURE_SENSOR_REG_ACCESS   = 0x20,
    I2CCOMM_FEATURE_QUANTA_ISH          = 0x30, /**< SUPPORT FEATURE: Quanta NB Product - ISH communication*/
    I2CCOMM_FEATURE_SPI                 = 0x40,
    I2CCOMM_FEATURE_OTA_RESERVED        = 0x50,
    I2CCOMM_FEATURE_OTA_ALL             = 0x51,
    I2CCOMM_FEATURE_OTA_MEM_DSP         = 0x52,
    I2CCOMM_FEATURE_OTA_APP             = 0x53,
    I2CCOMM_FEATURE_OTA_APP_CONFIG      = 0x54,
    I2CCOMM_FEATURE_OTA_EMZA_CONFIG     = 0x55,
    I2CCOMM_FEATURE_OTA_CNNLUT          = 0x56,
    I2CCOMM_FEATURE_AUDIO_TEST          = 0x57,
    I2CCOMM_FEATURE_CSTM_SECURE_DGB     = 0x70,

    I2CCOMM_FEATURE_CUSTOMER_MIN        = 0x80,
    I2CCOMM_FEATURE_CUSTOMER_MAX        = 0x8F,
    I2CCOMM_FEATURE_MAX
} I2CCOMM_FEATURE_E;

// 1st byte in incoming I2C messages designate where they should be routed
#define WW130_CMD_FEATURE	I2CCOMM_FEATURE_CUSTOMER_MIN

/**
 * List of messages types used for messages between the BLE prcessor and the AI processor.
 * IMPORTANT: Both processors must use the same list, in the same sequence! (ww-hardware aiProcessor.h)
 *
 * Strings to the BLE processor (#314, ww-hardware #99): each command gets exactly one reply line, sent as
 * AI_PROCESSOR_MSG_RX_STRING (4). Everything else is AI_PROCESSOR_MSG_RX_EVENT (12): lines nobody asked for, and
 * every line of a command's output except the last. The type follows why a line is sent, not its text.
 */
typedef enum {
    AI_PROCESSOR_MSG_NONE,           // 0
    AI_PROCESSOR_MSG_TX_STRING,      // 1
    AI_PROCESSOR_MSG_TX_BASE64,      // 2
    AI_PROCESSOR_MSG_TX_BINARY,      // 3
    AI_PROCESSOR_MSG_RX_STRING,      // 4
    AI_PROCESSOR_MSG_RX_BASE64,      // 5
    AI_PROCESSOR_MSG_RX_BINARY,      // 6

    AI_PROCESSOR_MSG_FILE_START,     // 7  — begin file transfer (app → nRF52832 → HX6538)
    AI_PROCESSOR_MSG_FILE_DATA,      // 8  — file data chunk
    AI_PROCESSOR_MSG_FILE_END,       // 9  — end of file, carries CRC16-CCITT
    AI_PROCESSOR_MSG_FILE_LOOPBACK,  // 10 - app to BLE processor only, echoed back over BLE; never on I2C
    AI_PROCESSOR_MSG_RESERVED_11,    // 11 - unused, never reuse (was FILE_ERROR: errors are "ftx err <n>" strings)
    AI_PROCESSOR_MSG_RX_EVENT,       // 12 - AI to BLE processor: an unprompted line (#314, ww-hardware #99)

    // This is used just to check on the end of the list
    AI_PROCESSOR_MSG_END
} aiProcessor_msg_type_t;

// Set in msg_parameter of APP_MSG_IFTASK_I2CCOMM_CLI_STRING_RESPONSE/_CONTINUES when the line is not the command's
// reply, so the IF task sends it as AI_PROCESSOR_MSG_RX_EVENT: more lines of the output follow, or the reply has
// already gone ('writefile', 'readfile'). Clear on the reply itself, the last line (AI_PROCESSOR_MSG_RX_STRING).
// The rest of msg_parameter is the length.
#define IFTASK_LINE_IS_EVENT	0x80000000u


// Declare strings for each of these states. Values are in if_task.c
//extern const char* ifTaskStateString[APP_IF_STATE_ERROR + 1];

// Create the task and all its support pieces
// I have changed APP_WAKE_REASON_E to uint8_t to resolve "error: unknown type name 'APP_WAKE_REASON_E'"
//TaskHandle_t ifTask_createTask(int8_t priority, APP_WAKE_REASON_E wakeReason);
TaskHandle_t ifTask_createTask(int8_t priority, uint8_t wakeReason);

// Return the internal state (as a number)
uint16_t ifTask_getState(void);

// Return the internal state (as a string)
const char * ifTask_getStateString(void);

// True if the BLE processor did not read the first message after this boot (nothing is then sent to it)
bool ifTask_isBleUnresponsive(void);

// Clears that flag, so that messages are sent to the BLE processor again
void ifTask_clearBleUnresponsive(void);

// Callback for when all tasks have started and done their initialisation
void ifTask_allTasksReady(void);

// Sets up /IP_INT, pulled up and high. Call early in app_main()
void ifTask_ipIntInit(void);

// Download (txfile) timing, added 7 Oct 2026 to find where the time goes (see the 2026-10-06_speedImageTx
// development report). One of these per part of the per-packet cycle. FreeRTOS tick resolution (1 ms), so
// a single time is +/- 1 ms but the average over a whole download is good to a fraction of a ms.
typedef struct {
	uint32_t count;
	uint32_t totalMs;
	uint32_t maxMs;
} ifTask_timeStat_t;

// Adds one time to a stat
void ifTask_timeStatAdd(ifTask_timeStat_t * stat, uint32_t ms);

// Clears the download timing. Call at the start of a download.
void ifTask_resetDownloadTiming(void);

// Copies the download timing: aiTime is from the BLE processor reading one binary packet to us signalling
// the next one; bleTime is from signalling a binary packet to the BLE processor reading it
void ifTask_getDownloadTiming(ifTask_timeStat_t * aiTime, ifTask_timeStat_t * bleTime);

// Permission to send a message to the BLE processor (xI2CTxSemaphore). Take and give through these, so that the
// stuck summary can say who last took and gave it (2 Dec 2026). 'who' must be a string constant
bool ifTask_takeI2cTx(const char * who, uint32_t waitMs);
void ifTask_giveI2cTx(const char * who);
// Describes xI2CTxSemaphore: free or taken, and who last took and gave it
void ifTask_describeI2cTx(char * buf, size_t bufLen);

// Fault simulation, for the 'simfault' command
void ifTask_simSkipGive(void);
void ifTask_simCrcFail(void);

#endif /* APP_WW_PROJECTS_WW500_MD_IF_TASK_H_ */
