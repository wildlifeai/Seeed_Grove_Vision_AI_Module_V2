/*
 * if_task.c
 *
 *  Created on: 12 Aug 2024
 *      Author: CGP
 *
 * FreeRTOS task
 *
 * This task handles communication with the WW130. This involves setting up and operating as an I2C slave,
 * and operating PA0 as a bidirectional interrupt pin.
 *
 * This uses code from ww130_test,
 *
 */

/*************************************** Includes *******************************************/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// FreeRTOS kernel includes.
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "timers.h"
#include "semphr.h"

#include "WE2_device.h"
#include "WE2_device_addr.h"
#include "WE2_core.h"
#include "board.h"

#include "printf_x.h"
#include "xprintf.h"

#include "app_msg.h"
#include "if_task.h"
#include "fatfs_task.h"
#include "i2c_comm.h"

#include "WE2_debug.h"

#include "hx_drv_gpio.h"
#include "hx_drv_scu.h"

#include "crc16_ccitt.h"
#include "fileRx.h"
#include "image_task.h"
#include "inactivity.h"
#include "ww500_md.h"
#include "exif_utc.h"
#include "barrier.h"
#include "selfTest.h"
#include "preview.h"
#include "CLI-commands.h"
#include "error_log.h"

/*************************************** Definitions *******************************************/

// Uncomment and define to add delay to inter-processor interrupt pulse width 9MS)
//#define INTERRUPT_PULSE_WIDTH 5

// Uncomment to allow testing of the interprocessor interrupt ppin.
// Off since the /IP_INT held-low handshake (3 Nov 2026): a low with no message armed now means "message waiting"
// to the BLE processor, so this test would make it read nothing. The "int" CLI command was removed with it.
//#define TEST_INT_PULSE

#ifdef TEST_INT_PULSE
// Time in ms that the interprocessor interrupt pin is low
#define INTERRUPTPULSEWIDTH	120
#endif	// TEST_INT_PULSE

// /IP_INT handshake (3 Nov 2026, ww-hardware IP_INT_handshake_spec.md): the pin goes low only once a complete message
// is armed, and stays low until the BLE processor has read it (i2csTxDoneEvent() releases it). This is the least
// time the pin is then high before the next message takes it low, so the BLE processor sees the high in between.
// T_HIGH_MIN in the spec.
#define IP_INT_HIGH_MIN_MS	20

// /IP_INT (PB11/GPIO2) was designed to be bidirectional - either side can drive it low
// to interrupt the other - see interprocessor_interrupt_init()'s comment. Confirmed
// 16 Sep 2026 that the BLE processor (nRF52832) never actually drives this pin on this
// board (WW500.C02): it configures it PIN_INPUT-only (main.c:523 in the ww-hardware
// repo). Uncomment to reinstate this side's interrupt-input handling if a future board
// revision or firmware change needs it again.
//#define BIDIRECTIONAL_INTERRUPT

#define EVT_I2CS_0_SLV_ADDR     0x62

#define IFTASK_QUEUE_LEN   		10

// Time in ms before giving up on I2C master read
// Note: when uploading files using the txfile command, some packets were lost:
// This timer timed out, and the ML62BA saw two interprocessor interrupts and gave a 'busy' error.
// See if this is resolved by increasing the timeout
//#define MISSINGMASTERTIME	300
// Raised from 1000ms: while streaming a file, Android periodically re-requests
// CONNECTION_PRIORITY_HIGH to stop the interval decaying (measured: it drops from
// ~15ms to ~200ms ~24s in, collapsing throughput from ~8KB/s to ~1.3KB/s). Each
// re-request renegotiates the link and stalls it ~950ms — right at the old 1000ms
// timeout, so the HX declared "master did not read" and aborted the transfer. A
// 4000ms window rides through the renegotiation while staying under the 5s file
// session inactivity and the app's 15s silence timeout.
#define MISSINGMASTERTIME	4000

// Time in ms for the BLE processor to read the first message after a boot ("Wake ...", "Timer ..." or "Motion ...").
// If it does not, it is treated as unresponsive (bleUnresponsive) and nothing more is sent to it until it contacts
// us. Only the first message uses this short time; every later one uses MISSINGMASTERTIME, so file transfers keep
// their long window. Added 28 Sep 2026 for boards with no BLE processor, where every message would otherwise wait
// MISSINGMASTERTIME and the device never entered DPD.
// Since the /IP_INT handshake (3 Nov 2026) this only sets the flag: /IP_INT stays low, and the message armed, until
// MISSINGMASTERTIME, so a BLE processor that is busy (a flash erase) or still booting can still read the wake message.
#define BLE_PROBE_TIME		300

// Added 16 Sep 2026 while investigating BLE file-transfer round-trip time
// variability (see the "firmware update fails" development report): a single
// disk operation this slow is unusual enough to flag even during a transfer's
// otherwise-quiet g_fileRxActive session - e.g. a periodic f_sync() landing on
// a card that happens to be busy with internal wear-levelling/GC.
#define SLOW_DISK_OP_WARNING_MS	100

// Inactivity period used while a file receive session is active. The standard
// period (1000ms) is shorter than a slow BLE round trip, so the idle hook
// could put the system into DPD between packets, killing the SD subsystem
// mid-transfer (ftx err 7). Saved/restored around each session; if a session
// dies without a CLOSE (e.g. BLE dropped), the extended period simply delays
// the next DPD entry once — the period resets on wake from DPD.
//
// 15000 not 5000: iOS renegotiates the connection interval ~28-30 s into a
// transfer, and CoreBluetooth can stall the in-flight write for >5 s (bench
// 19 Jul 2026: LARGE.BIN died at packet 96/2125 — the HX hit "Inactive for
// 5000ms", aborted the session and entered DPD at the exact moment the phone
// was about to resume; Android stalls are sub-second and never exposed this).
// The app tolerates 15 s of device silence before aborting, so the device
// must extend the same tolerance — a renegotiation stall then becomes a
// pause, not a death. Cost of the larger value: one delayed DPD entry after
// an abandoned session, nothing more.
#define FILERX_SESSION_INACTIVITY_MS 15000

// The least inactivity period once a file receive session ends, so the app's next file (Update software sends
// several) arrives while we are fully awake. With op 8 (1000 ms) restored at once, a gap of more than a second
// between files met a device already going to sleep, and the next file was refused (#305). Applies until DPD:
// the next wake starts again from op 8.
#define FILERX_AFTER_SESSION_INACTIVITY_MS 10000

// Size of the deferred event queue: events we can't deal with in the current state (deferEvent())
#define DEFERRED_EVENTS_MAX 4

// Diagnostics for a stuck IF task (field hang, 2 Dec 2026: see the 2026-12-02_errorRecovery development report).
// 'Inactivity' means every task has been idle for the whole period, so 'Inactivity' while not IDLE, this long after
// entering the state, means the device wants to sleep and something is stopping it.
#define STUCK_MS			30000	// longer than any legitimate stay: the CLI reply wait (6 s), the transfer period (15 s)
#define STUCK_REPEAT_MS		60000	// the console summary is repeated this often while stuck
#define LAST_COMMAND_LEN	40		// characters kept of the last command from the BLE processor

#define DBG_EVT_IICS_CMD_LOG 1
#if DBG_EVT_IICS_CMD_LOG
    // Suppressed by consoleQuiet(): during a file receive (upload) or a binary send (download). The
    // per-packet I2C trace is high-volume and throttles the transfer at 921600 baud.
    #define dbg_evt_iics_cmd(fmt, ...)   do { if (!consoleQuiet()) xprintf(fmt, ##__VA_ARGS__); } while (0)
#else
    #define dbg_evt_iics_cmd(fmt, ...)
#endif

#define DBG_EVT_IICS_CALLBACK_LOG 1
#if DBG_EVT_IICS_CALLBACK_LOG
    #define dbg_evt_iics_cb(fmt, ...)   xprintf(fmt, ##__VA_ARGS__)
#else
    #define dbg_evt_iics_cb(fmt, ...)
#endif

#define TESTFILELEN (20)

/*************************************** Local Function Declarations *****************************/

static void vIfTask(void *pvParameters);

// These are separate event handlers, one for each of the possible state machine state
static APP_MSG_DEST_T  handleEventForIdle(APP_MSG_T rxMessage);
static APP_MSG_DEST_T  handleEventForStateI2CRx(APP_MSG_T rxMessage);
static APP_MSG_DEST_T  handleEventForStateI2CTx(APP_MSG_T rxMessage);
static APP_MSG_DEST_T  handleEventForStatePA0(APP_MSG_T rxMessage);
static APP_MSG_DEST_T  handleEventForStateDiskOp(APP_MSG_T rxMessage);

// This is to process an unexpected event
static APP_MSG_DEST_T  flagUnexpectedEvent(APP_MSG_T rxMessage);

static uint16_t app_i2ccomm_init();
// Functions relating to interprocessor interrupts
static void interprocessor_interrupt_init(void);
static void interprocessor_interrupt_assert(void);
static void interprocessor_interrupt_negate(void);
static void interprocessor_interrupt_release(TickType_t now);
#ifdef BIDIRECTIONAL_INTERRUPT
static void interprocessor_interrupt_cb(uint8_t group, uint8_t aIndex);
#endif // BIDIRECTIONAL_INTERRUPT

// Three callbacks from the I2C module - execute in ISR context
static void i2csTxDoneEvent(void *param);
static void i2csRxReadyEvent(void *param);
static void i2csErrorEvent(void *param);

// Three functions which convert the I2C module callbacks into non-ISR context calls.
static void i2cTransmissionComplete(const char * who);
static void i2cRxDataReady(void);
static void i2cError(void);

static void i2ccomm_write_enable(uint8_t * message, aiProcessor_msg_type_t messageType, uint16_t length);
static void clear_read_buf_header(void);

static void missingMasterExpired(xTimerHandle pxTimer);

//static void deferPA0Pulse(uint32_t pulseWidth);

static void sendI2CMessage(uint8_t * data, aiProcessor_msg_type_t messageType, uint16_t length);
static void sendLockedI2CMessage(uint8_t * data, aiProcessor_msg_type_t messageType, uint16_t length);
static aiProcessor_msg_type_t cliStringType(APP_MSG_T msg);
static void reportReadyToSleep(const char *why);
static void deferEvent(APP_MSG_T rxMessage, const char *when);
static void discardEvent(APP_MSG_T msg, const char *why);
static bool eventHoldsI2cTx(APP_MSG_EVENT_E event);
static void dropDeferredInactivity(void);
static void discardDeferredEvents(const char *why);
static void checkStuck(void);
static void printStuckSummary(uint32_t inStateMs);
static uint32_t secondsSince(TickType_t tick);
static const char * taskStateName(eTaskState state);

// I2C slave address and callbacks - used for initialisation only
I2CCOMM_CFG_T gI2CCOMM_cfg = {
        EVT_I2CS_0_SLV_ADDR,
        i2csTxDoneEvent,
        i2csRxReadyEvent,
        i2csErrorEvent
};

/*************************************** External variables *******************************************/

extern QueueHandle_t     xCliTaskQueue;
extern QueueHandle_t     xFatTaskQueue;
extern Barrier_t startupBarrier;  // Object that calls a function when all tasks are ready
extern Barrier_t shutdownBarrier;  // Object that calls a function when all tasks are ready to shut down
// The tasks and their state functions, for the stuck summary (filled in by app_main())
extern internal_state_t internalStates[NUMBEROFTASKS];
extern uint8_t numTasksRegistered;

/*************************************** Local variables *******************************************/

static APP_WAKE_REASON_E woken;

// which I2C slave instance to use
static USE_DW_IIC_SLV_E iic_id;

// semaphore which grants permission to send messages to the BLE processor
// via the inter-processor I2C port
SemaphoreHandle_t xI2CTxSemaphore;

// This is the handle of the task
TaskHandle_t 	ifTask_task_id;
QueueHandle_t     xIfTaskQueue;

volatile APP_IF_STATE_E if_task_state = APP_IF_STATE_UNINIT;

#ifdef TEST_INT_PULSE
// Timer for pulsing interprocessor interrupt pin to MKL62BA - test only
xTimerHandle timerInterruptPulse;

static void onInterruptTimerExpired(xTimerHandle pxTimer);

#endif	// TEST_INT_PULSE

// Timer to case case if I2C master does not read our data
xTimerHandle timerHndlMissingMaster;

//I2C incoming and outgoing buffers
uint8_t gWrite_buf[WW130_MAX_WBUF_SIZE];
uint8_t gRead_buf[WW130_MAX_RBUF_SIZE];

// Events we can't deal with in the current state, oldest first. Re-issued one at a time when we return to IDLE.
// See deferEvent(). Was a single slot until 3 Nov 2026, where a later event overwrote an earlier one.
static APP_MSG_T deferredEvents[DEFERRED_EVENTS_MAX];
static uint8_t deferredCount = 0;

// Who last took and gave xI2CTxSemaphore, and when (ifTask_takeI2cTx(), ifTask_giveI2cTx()), for the stuck summary.
// Each name must be a string constant
static const char * i2cTxTaker = "none";
static TickType_t i2cTxTakeTick = 0;
static const char * i2cTxGiver = "start-up";
static TickType_t i2cTxGiveTick = 0;

// True while the message in flight was sent by a task that took xI2CTxSemaphore (a CLI reply, a sendMsgToMaster()
// line), so i2cTransmissionComplete() gives it back. False for the IF task's own messages (Wake, Sleep, the final
// selfTest, ftx replies), which never took it: giving it then released the lock of a line still waiting in the
// deferred queue, and the next line overwrote its buffer (#318)
static bool txHoldsLock = false;

// The last command from the BLE processor, and when it arrived, for the stuck summary
static char lastBleCommand[LAST_COMMAND_LEN] = "none";
static TickType_t lastBleCommandTick = 0;

// When the IF task entered its current state, and whether this stay has been reported as stuck (checkStuck())
static TickType_t stateEnteredTick = 0;
static bool stuckReported = false;
static TickType_t stuckReportTick = 0;

// Fault simulation, for the 'simfault' command
static volatile bool simSkipGive = false;	// the next end of a message to the BLE processor keeps xI2CTxSemaphore
static volatile bool simCrcFail = false;	// the next message from the BLE processor is treated as a CRC failure

// Strings for each of these states. Values must match APP_TASK1_STATE_E in task1.h
const char * ifTaskStateString[APP_IF_STATE_NUMSTATES] = {
		"Uninitialised",
		"Idle",
		"I2C RX State",
		"I2C TX State",
		"PA0 State",
		"Disk Op State",
};

// Strings for expected messages. Values must match Messages directed to IF Task in app_msg.h
// If I define xxx_FIRST and xx_LAST a I have done, then this gives the size of the array:
const char* ifTaskEventString[APP_MSG_IFTASK_LAST - APP_MSG_IFTASK_FIRST] = {
		"I2C Rx",
		"I2C Tx",
		"I2C Error",
		"String Response",
		"String Continues",
		"Binary Response",
		"Binary Continues",
		"MKL62BA Interrupt In",
		"MKL62BA Interrupt Out",
		"MKL62BA Int Timer",
		"MM Timer",
		"Disk Write Complete",
		"Disk Read Complete",
		"Message to Master",
		"Inactivity",
		"Awake",
		"FreeRTOS Initialised",
		"Final selfTest",
};

// Strings for the events - must align with aiProcessor_msg_type_t entries
const char *cmdString[] = {
		"None",
		"Received string",
		"Received base64",
		"Received binary",
		"Read string",
		"Read base64",
		"Read binary",
		"File start",
		"File data",
		"File end",
		"File ack",
		"File error"
};

typedef enum {
	DISK_PHASE_FILE_OPEN,
	DISK_PHASE_FILE_DATA,
	DISK_PHASE_FILE_CLOSE,
} diskPhase_t;

static diskPhase_t      diskPhase;
static fileRx_result_t  fileRxPendingErr;
static fileOperation_t  fileRxOp;
static uint8_t          fileRxPacketNum;

// The inactivity period saved while a file receive session uses FILERX_SESSION_INACTIVITY_MS
static uint32_t savedInactivityPeriod;
static bool     inactivityExtended = false;

// This is the final string sent before we enter DPD
//const char * lastMessage = "Sleep";

bool lastMessageSent = false;

// True if the BLE processor did not read the first message after this boot. While set, nothing is sent to it (no
// interrupt pulse, no I2C data): messages to it are dropped and the "Sleep" message is skipped. Cleared when the BLE
// processor sends us a command (it is evidently there), or by the 'ble clear' CLI command. RAM only, so every boot
// tries again.
// Self test bit SELF_TEST_AI_NO_BLE (bit 14) is set with this flag but not cleared with it: it is a record that the
// probe failed, kept until a 'selftest' reply has carried it (prvGetSelfTest() in CLI-commands.c clears it, #246).
static bool bleUnresponsive = false;

// True from sending the first message until it is read (TX_DONE) or times out (MM_TIMER, after BLE_PROBE_TIME)
static bool bleProbePending = false;

// When i2csTxDoneEvent() (or the no-read timeout) last released /IP_INT, so sendI2CMessage() keeps it high for
// IP_INT_HIGH_MIN_MS before the next message. Written from ISR context.
static volatile TickType_t ipIntReleaseTick;
static volatile bool ipIntReleaseValid = false;

// True once the wake message has been queued, so ifTask_allTasksReady() does not queue it again. On a warm boot it
// is queued as this task starts (#56): before the first photo's NN result, AE registers and motion grid, which the
// BLE processor only handles once it has had the wake message, and early enough for its setutc to arrive before
// the first photo is saved. On a cold boot it still waits for every task (and the FatFS task's 1 s wait).
static bool wakeMessageQueued = false;

// True once this task has reported to shutdownBarrier. barrier_ready() counts calls, not tasks, and the inactivity
// detector can fire again after any activity, so the report is made at most once per boot (see reportReadyToSleep()).
static bool readyToSleepReported = false;

bool sendWakeMsg = false;

// True while a file-receive session is active (FILE_START..close). The per-packet
// console logging (hex dumps, state changes, event traces, ACK sends) is very high
// volume at 921600 baud and measurably throttles the transfer loop, so it is
// suppressed while this is set. Cleared at every session end (restoreInactivityPeriod)
// and — belt-and-braces — reset to false on the DPD reboot that follows an abandoned
// transfer, so it can never stay stuck. Read from ISR/callback context too, so volatile.
volatile bool g_fileRxActive = false;

// True from sending a binary message (a txfile download packet) until the next non-binary message is sent.
// Suppresses the same per-packet console output as g_fileRxActive. That output cost 18.5 ms per download
// packet, all of it before the /IP_INT rising edge (measured 7 Oct 2026, 2026-10-06_speedImageTx report).
static bool binaryTxActive = false;

// Measure interval between events
static TickType_t fileRxStartTime;

// Download (txfile) timing - see ifTask_getDownloadTiming()
static ifTask_timeStat_t dlAiTime;		// TX done for one binary packet to /IP_INT for the next
static ifTask_timeStat_t dlBleTime;		// /IP_INT for a binary packet to its TX done
static TickType_t dlPulseTick;			// when the last binary packet was signalled
static TickType_t dlTxDoneTick;			// when the last binary packet was read
static bool dlBinaryInFlight = false;	// a binary packet has been signalled and not yet read
static bool dlTxDoneValid = false;		// dlTxDoneTick belongs to this download

/*********************************** I2C Local Function Definitions ************************************************/

/**
 * True when the per-packet console output should be suppressed: during an upload (g_fileRxActive),
 * a download (binaryTxActive) or while a live preview frame is on the console UART
 * (preview_isSending(): a print there splits the frame line and the viewer drops the frame)
 */
static bool consoleQuiet(void) {
	return (g_fileRxActive || binaryTxActive || preview_isSending());
}

/**
 * Save the inactivity period and raise it to at least FILERX_SESSION_INACTIVITY_MS for a file receive session,
 * so the device does not go to sleep between packets. restoreInactivityPeriod() undoes it.
 *
 * Called when a FILE_START is accepted. Does nothing if an extension is already in force.
 */
static void adjustInactivityPeriod(void) {
	if (!inactivityExtended) {
		savedInactivityPeriod = inactivity_getPeriod();
		inactivityExtended    = true;
		if (savedInactivityPeriod < FILERX_SESSION_INACTIVITY_MS) {
			inactivity_setPeriod(FILERX_SESSION_INACTIVITY_MS);
		}
	}
}

/**
 * Restore the inactivity period saved when the file receive session started, but no less than
 * FILERX_AFTER_SESSION_INACTIVITY_MS, so the app's next file does not meet a device going to sleep (#305).
 *
 * Called at every session end point: file close (success or error) and
 * open failure. Safe to call when no extension is in force.
 */
static void restoreInactivityPeriod(void) {
	if (inactivityExtended) {
		uint32_t period = savedInactivityPeriod;

		if (period < FILERX_AFTER_SESSION_INACTIVITY_MS) {
			period = FILERX_AFTER_SESSION_INACTIVITY_MS;
		}
		inactivity_setPeriod(period);
		inactivityExtended = false;
	}
	// Session over — re-enable the verbose per-packet console logging.
	g_fileRxActive = false;
}

/**
 * I2C slave callback - called when the Master has read our I2C data.
 *
 * This in in the ISR context. We pass an event to the comm_task loop which then
 * calls evt_i2ccomm_tx_cb() in the task's main thread.
 */
static void i2csTxDoneEvent(void *param) {
	//HX_DRV_DEV_IIC *iic_obj = param;
	//HX_DRV_DEV_IIC_INFO *iic_info_ptr = &(iic_obj->iic_info);
	APP_MSG_T send_msg;
	// This callback runs in ISR context (see the function comment above), so this
	// must be initialised: xTimerStopFromISR()/xQueueSendFromISR() below only ever
	// set it to pdTRUE when a yield is needed, never reset it to pdFALSE.
	BaseType_t xHigherPriorityTaskWoken = pdFALSE;

	// Stop the timer in case the master does not read our data.
	// Must be the FromISR variant - this callback runs in ISR context, and the
	// plain xTimerStop() is a task-context-only API (it was previously used here
	// in error; see if_task.c dead-code/ISR-audit notes).
	if (xTimerStopFromISR(timerHndlMissingMaster, &xHigherPriorityTaskWoken) != pdPASS) {
		configASSERT(0);	// TODO add debug messages?
	}

	// Re-arm the slave receiver HERE, the instant the master finishes reading our
	// ACK — not later in i2cTransmissionComplete() (which runs only after this
	// event is dequeued by the ifTask). During a sliding-window file transfer the
	// master (nRF) writes the next packet immediately after reading each ACK; the
	// task-scheduling gap left the slave deaf, so the first bytes (the frame
	// header + packet number) were lost. The malformed frame then failed CRC and
	// was silently dropped, no ACK was sent, and the transfer stalled until the
	// master's 10s "AI processor not responding" timeout. Arming in this callback
	// closes that window. (Re-arm is removed from i2cTransmissionComplete() so a
	// packet received in the meantime is not clobbered by a second enable_read.)
	hx_lib_i2ccomm_enable_read(iic_id, (unsigned char *) gRead_buf, WW130_MAX_RBUF_SIZE);

	// The BLE processor has read the message: release /IP_INT here, not in the ifTask, so it goes high as soon as
	// possible after the read (/IP_INT handshake, 3 Nov 2026)
	interprocessor_interrupt_release(xTaskGetTickCountFromISR());

	//send_msg.msg_data = iic_info_ptr->slv_addr;
	// The time the master read our message, for the download timing (taken here, before the ifTask's console output)
	send_msg.msg_data = (uint32_t) xTaskGetTickCountFromISR();
	send_msg.msg_event = APP_MSG_IFTASK_I2CCOMM_TX_DONE;

	xQueueSendFromISR( xIfTaskQueue, &send_msg, &xHigherPriorityTaskWoken );
	if( xHigherPriorityTaskWoken )  {
		taskYIELD();
	}
}

/**
 * I2C slave callback - when we receive data from the master (MKL62BA).
 *
 * This in in the ISR context.
 *
 * We pass an  APP_MSG_IFTASK_I2CCOMM_RX event to the iftask loop
 * which then calls evt_i2ccomm_rx_cb in the task's main thread.
 *
 * The messages itself remains in gRead_buf[]
 */
static void i2csRxReadyEvent(void *param) {
	APP_MSG_T send_msg;
	BaseType_t xHigherPriorityTaskWoken;

	send_msg.msg_data = 0;
	send_msg.msg_event = APP_MSG_IFTASK_I2CCOMM_RX_READY;

	//dbg_printf(DBG_LESS_INFO, "I2C RX ISR. Send to ifTask 0x%x\r\n", send_msg.msg_event);

	xQueueSendFromISR( xIfTaskQueue, &send_msg, &xHigherPriorityTaskWoken );
	if( xHigherPriorityTaskWoken )  {
		taskYIELD();
	}
}

/**
 * I2C error callback
 *
 * This in in the ISR context. We pass an event to the comm_task loop which then
 * calls evt_i2ccomm_0_err_cb() in the task's main thread.
 *
 * A possible error is 'DEV_IIC_ERR_TX_DATA_UNREADY' = 7
 * which happens if the I2C master tries to read before the slave has data to send
 * i.e. before we call i2ccomm_write_enable()
 */
static void i2csErrorEvent(void *param) {
    HX_DRV_DEV_IIC *iic_obj = param;
    HX_DRV_DEV_IIC_INFO *iic_info_ptr = &(iic_obj->iic_info);
    APP_MSG_T send_msg;
	BaseType_t xHigherPriorityTaskWoken;
	uint32_t data;

	data = iic_info_ptr->err_state;

    send_msg.msg_data = data;
    send_msg.msg_event = APP_MSG_IFTASK_I2CCOMM_ERR;

    if (data == DEV_IIC_ERR_TX_DATA_UNREADY) {
    	// I2C master reads before we have data to send
        dbg_printf(DBG_LESS_INFO, "I2C Error: data unready. Sending 0x%x to ifTask\r\n", send_msg.msg_event);
    }
    else {
    dbg_printf(DBG_LESS_INFO, "I2C Error %d. Sending 0x%x to ifTask\r\n", data, send_msg.msg_event);
    }

    xQueueSendFromISR( xIfTaskQueue, &send_msg, &xHigherPriorityTaskWoken );
    if( xHigherPriorityTaskWoken )  {
    	taskYIELD();
    }
}

/**
 * Slave I2C transmission to master is complete.
 *
 * Called from within the ifTask loop in response to the interrupt callback in i2cs_cb_tx()
 *
 * I think this will only happen if the BLE processor (which is the I2C master)
 * has performed the I2C read and so has accepted the previous packet from us.
 *
 * This readies us for a new command from the master
 */
static void i2cTransmissionComplete(const char * who) {

	dbg_evt_iics_cmd("I2C transmission complete.\n");

	if (!txHoldsLock) {
		// The IF task's own message: it did not take xI2CTxSemaphore, so must not give it. Another task may hold it
		// for a line that waits in the deferred queue (#318)
		return;
	}
	txHoldsLock = false;

	if (simSkipGive) {
		// 'simfault sem': lose the semaphore, as in the field hang of 2 Dec 2026
		simSkipGive = false;
		XP_LT_RED;
		xprintf("simfault: I2C TX semaphore not given back (%s)\n", who);
		XP_WHITE;
		return;
	}

	// Release the I2C semaphore - the CLI task may be waiting on this before processing
	// further commands (including transfer of multiple chunks of JPEG file data).
	ifTask_giveI2cTx(who);

    // NOTE: the slave receiver is now re-armed in the i2csTxDoneEvent() callback the
    // moment the master finishes reading our ACK, closing the task-scheduling window
    // that was dropping the header of the next back-to-back packet during fast
    // sliding-window transfers. Do NOT enable_read again here — a packet may already
    // have been received into gRead_buf, and a second enable_read would discard it.
}

/**
 * Called when the I2C master sends us a message
 *
 * Called from within the ifTask loop in response to the interrupt callback in i2cRxDataReady()
 *
 * Messages of type AI_PROCESSOR_MSG_TX_STRING are passed to the CLI task for parsing and executing
 */
static void i2cRxDataReady(void) {
	uint8_t feature;
	uint8_t cmd;
	uint16_t length;
	uint8_t * payload;
	bool crcOK;
	bool rearmI2C = true;
	APP_MSG_T send_msg;

	feature = gRead_buf[I2CFMT_FEATURE_OFFSET];
	cmd 	= gRead_buf[I2CFMT_COMMAND_OFFSET];
	length 	= (gRead_buf[I2CFMT_PAYLOADLEN_LSB_OFFSET]) + ((gRead_buf[I2CFMT_PAYLOADLEN_MSB_OFFSET] ) << 8);
	payload = &gRead_buf[I2CFMT_PAYLOAD_OFFSET];

	XP_YELLOW;
	dbg_evt_iics_cmd("\n");
	dbg_evt_iics_cmd("Received I2C message.\n");

	XP_LT_GREY;
	// Let's print the message: 4 bytes header, payload, 2 bytes CRC
	// (suppressed during a file transfer — this hex dump is ~16 lines per packet)
	if (!g_fileRxActive) {
		printf_x_printBuffer(gRead_buf, (I2CCOMM_HEADER_SIZE + length + I2CCOMM_CHECKSUM_SIZE ));
	}
	XP_WHITE;

	crcOK = crc16_ccitt_validate(gRead_buf, I2CCOMM_HEADER_SIZE + length + I2CCOMM_CHECKSUM_SIZE );

	if (simCrcFail) {
		// 'simfault crc'
		simCrcFail = false;
		crcOK = false;
		XP_LT_RED;
		xprintf("simfault: this message is treated as a CRC failure\n");
		XP_WHITE;
	}

	// Now overwrite the checksum with 0 so the payload becomes a string
	gRead_buf[I2CCOMM_HEADER_SIZE + length] = '\0';

	// The caller has moved us to APP_IF_STATE_I2C_RX, where we wait for the CLI task's reply. Every message that gets
	// no reply must return us to IDLE. I2C_RX has no timeout, so a message left there blocks the IF task for ever:
	// 'Inactivity' is deferred every period and the device never sleeps (field hang, 2 Dec 2026).
	if  ((feature != WW130_CMD_FEATURE) || (cmd >= AI_PROCESSOR_MSG_END)) {
		errorLog_add("I2C message from the BLE processor not recognised (feature %d, type %d, length %d): ignored",
				feature, cmd, length);
		if_task_state = APP_IF_STATE_IDLE;
		clear_read_buf_header();
		hx_lib_i2ccomm_enable_read(iic_id, (unsigned char *) gRead_buf, WW130_MAX_RBUF_SIZE);
		return;
	}

//	xprintf("Received feature=%d cmd=%d (%s) length=%d '%s' CRC %s\n",
//			feature, cmd, cmdString[cmd], length, (char * ) payload, crcOK ? "OK" : "failed");

	// Check the CRC. Ignore a corrupted message: the BLE processor gets no reply and times out.
	if(!crcOK) {
		errorLog_add("I2C message from the BLE processor failed its CRC (type %d, length %d): ignored", cmd, length);
		if_task_state = APP_IF_STATE_IDLE;
		clear_read_buf_header();
		hx_lib_i2ccomm_enable_read(iic_id, (unsigned char *) gRead_buf, WW130_MAX_RBUF_SIZE);
		return;
	}

	// Now let's see if we can make sense of the message
	switch (cmd) {

	case AI_PROCESSOR_MSG_TX_STRING:
		// I2C master has sent a string. We assume it is a command to execute
		xprintf("MKL62BA command received: '%s'\n", (char * ) payload);
		strncpy(lastBleCommand, (char *) payload, LAST_COMMAND_LEN - 1);
		lastBleCommand[LAST_COMMAND_LEN - 1] = '\0';
		lastBleCommandTick = xTaskGetTickCount();
		// Now see if we can send this to the CLI task for processing
		send_msg.msg_event = APP_MSG_CLITASK_RXI2C;
		send_msg.msg_data = (uint32_t) payload;

		if(xQueueSend( xCliTaskQueue , (void *) &send_msg , __QueueSendTicksToWait) != pdTRUE) {
			errorLog_add("CLI task queue full: command '%s' from the BLE processor ignored", lastBleCommand);
			if_task_state = APP_IF_STATE_IDLE;	// no reply will come
		}
		break;

	case AI_PROCESSOR_MSG_RX_STRING:
		// I2C master has requested a string.
		//i2cs_slave_if_send_string((char *) returnMessage);	// prepare to send buffer to the master
		if_task_state = APP_IF_STATE_IDLE;	// no reply will come
		break;

	case AI_PROCESSOR_MSG_FILE_START: {
		if (length < 5) {
			/* Need at least 4 size bytes + 1 filename character */
			char errStr[16];
			snprintf(errStr, sizeof(errStr), "ftx err %d", (int)FILERX_ERR_BAD_FILENAME);
			sendI2CMessage((uint8_t *)errStr, AI_PROCESSOR_MSG_RX_STRING, strlen(errStr));
			if_task_state = APP_IF_STATE_I2C_TX;
			rearmI2C = false;
			break;
		}

		// Force null-termination before treating payload as a C string
		// Could truncate file name unless the name includes \0 (it does)
		payload[length - 1] = '\0';

		uint32_t totalSize = (uint32_t)payload[0]
		                   | ((uint32_t)payload[1] << 8)
		                   | ((uint32_t)payload[2] << 16)
		                   | ((uint32_t)payload[3] << 24);

		const char *filename = (const char *)&payload[4];

		if (image_isGoingToSleep()) {
			// The save state before sleep unmounts the card, so the file would be refused anyway, but only once the
			// FatFS task reached it, about 4 s later (#305). Refuse now, with the error the app already handles (it
			// sends the file again after "Sleep"). This is the file transfer's version of the #207 check that
			// refuses other commands (CLI-commands.c).
			char errStr[16];

			XP_LT_RED;
			xprintf("FileTX: going to sleep - refusing '%s'\n", filename);
			XP_WHITE;
			snprintf(errStr, sizeof(errStr), "ftx err %d", (int)FILERX_ERR_FILE_OPEN);
			sendI2CMessage((uint8_t *)errStr, AI_PROCESSOR_MSG_RX_STRING, strlen(errStr));
			if_task_state = APP_IF_STATE_I2C_TX;
			rearmI2C = false;
			break;
		}

		fileRx_result_t result = fileRx_start(filename, totalSize);

		if (result != FILERX_OK) {
			char errStr[16];
			snprintf(errStr, sizeof(errStr), "ftx err %d", (int)result);
			sendI2CMessage((uint8_t *)errStr, AI_PROCESSOR_MSG_RX_STRING, strlen(errStr));
			if_task_state = APP_IF_STATE_I2C_TX;
			rearmI2C = false;
			break;
		}

		// Session accepted: hold off DPD between packets (restored when the
		// session closes, see restoreInactivityPeriod())
		adjustInactivityPeriod();

		// g_fileRxActive (suppresses the high-volume per-packet console logging,
		// restored in restoreInactivityPeriod()) is deliberately NOT set here.
		// It's set once OPEN_FILE actually succeeds (handleEventForStateDiskOp(),
		// DISK_PHASE_FILE_OPEN) so a failure right at the start - e.g. no SD card
		// mounted - is never silenced by "quiet" mode before we even know the
		// transfer can proceed (found 14 Sep 2026: an SD-card-absent failure was
		// hard to see on the console because logging was already suppressed).

		fileRxOp.fileName      = (char *)fileRx_getFileName();
		fileRxOp.buffer        = NULL;
		fileRxOp.length        = 0;
		fileRxOp.closeWhenDone = false;
		fileRxOp.deleteOnClose = false;
		fileRxOp.unmountWhenDone = false;
		fileRxOp.senderQueue   = xIfTaskQueue;

		send_msg.msg_event     = APP_MSG_FATFSTASK_OPEN_FILE;
		send_msg.msg_data      = (uint32_t)&fileRxOp;

        // Record fileTx time
        fileRxStartTime = xTaskGetTickCount();

		xQueueSend(xFatTaskQueue, &send_msg, __QueueSendTicksToWait);

		diskPhase        = DISK_PHASE_FILE_OPEN;
		fileRxPendingErr = FILERX_OK;

		if_task_state    = APP_IF_STATE_DISK_OP;
		rearmI2C = false;
		break;
	}

	case AI_PROCESSOR_MSG_FILE_DATA: {
		if (length < 2) {
			/* Malformed frame: need at least 1 packet-number byte + 1 data byte */
			fileRxPendingErr = FILERX_ERR_BAD_PAYLOAD;
			fileRx_abort();

			fileRxOp.closeWhenDone = true;
			fileRxOp.deleteOnClose = true;
			fileRxOp.buffer        = NULL;
			fileRxOp.length        = 0;
			fileRxOp.senderQueue   = xIfTaskQueue;

			send_msg.msg_event = APP_MSG_FATFSTASK_CLOSE_FILE;
			send_msg.msg_data  = (uint32_t)&fileRxOp;

			xQueueSend(xFatTaskQueue, &send_msg, __QueueSendTicksToWait);
			diskPhase     = DISK_PHASE_FILE_CLOSE;
			if_task_state = APP_IF_STATE_DISK_OP;
			rearmI2C = false;
			break;
		}

		uint8_t pktNum   = payload[0];
		uint8_t *chunk   = &payload[1];
		uint16_t chunkLen = length - 1;

		fileRx_result_t result = fileRx_data(chunk, chunkLen, pktNum);

		if (result != FILERX_OK) {
			fileRxPendingErr = result;
			fileRx_abort();
			fileRxOp.closeWhenDone = true;
			fileRxOp.deleteOnClose = true;
			fileRxOp.buffer        = NULL;
			fileRxOp.length        = 0;
			fileRxOp.senderQueue   = xIfTaskQueue;

			send_msg.msg_event     = APP_MSG_FATFSTASK_CLOSE_FILE;
			send_msg.msg_data      = (uint32_t)&fileRxOp;

			xQueueSend(xFatTaskQueue, &send_msg, __QueueSendTicksToWait);
			diskPhase     = DISK_PHASE_FILE_CLOSE;
			if_task_state = APP_IF_STATE_DISK_OP;
			rearmI2C = false;
			break;
		}

		fileRxOp.buffer        = chunk;
		fileRxOp.length        = chunkLen;
		fileRxOp.closeWhenDone = false;
		fileRxOp.deleteOnClose = false;
		fileRxOp.senderQueue   = xIfTaskQueue;

		fileRxPacketNum        = pktNum;

		send_msg.msg_event     = APP_MSG_FATFSTASK_APPEND_FILE;
		send_msg.msg_data      = (uint32_t)&fileRxOp;

        // Record fileTx time
        fileRxStartTime = xTaskGetTickCount();

		xQueueSend(xFatTaskQueue, &send_msg, __QueueSendTicksToWait);

		diskPhase     = DISK_PHASE_FILE_DATA;
		if_task_state = APP_IF_STATE_DISK_OP;
		rearmI2C = false;
		break;
	}

	case AI_PROCESSOR_MSG_FILE_END: {
		if (length < 2) {
			/* Need at least 2 bytes for the CRC */
			fileRxPendingErr = FILERX_ERR_BAD_PAYLOAD;
			fileRx_abort();
			fileRxOp.closeWhenDone = true;
			fileRxOp.deleteOnClose = true;
			fileRxOp.buffer        = NULL;
			fileRxOp.length        = 0;
			fileRxOp.senderQueue   = xIfTaskQueue;

			send_msg.msg_event = APP_MSG_FATFSTASK_CLOSE_FILE;
			send_msg.msg_data  = (uint32_t)&fileRxOp;

			xQueueSend(xFatTaskQueue, &send_msg, __QueueSendTicksToWait);
			diskPhase     = DISK_PHASE_FILE_CLOSE;
			if_task_state = APP_IF_STATE_DISK_OP;
			rearmI2C = false;
			break;
		}

		uint16_t receivedCrc = (uint16_t)payload[0] | ((uint16_t)payload[1] << 8);

		fileRx_result_t result = fileRx_end(receivedCrc);

		if (result != FILERX_OK) {
			fileRxPendingErr = result;
		}

		fileRxOp.closeWhenDone = true;
		fileRxOp.deleteOnClose = fileRx_shouldDelete();
		fileRxOp.buffer        = NULL;
		fileRxOp.length        = 0;
		fileRxOp.senderQueue   = xIfTaskQueue;

		send_msg.msg_event     = APP_MSG_FATFSTASK_CLOSE_FILE;
		send_msg.msg_data      = (uint32_t)&fileRxOp;

        // Record fileTx time
        fileRxStartTime = xTaskGetTickCount();

		xQueueSend(xFatTaskQueue, &send_msg, __QueueSendTicksToWait);

		diskPhase     = DISK_PHASE_FILE_CLOSE;
		if_task_state = APP_IF_STATE_DISK_OP;
		rearmI2C = false;
		break;
	}

	// Not yet implemented - do nothing
	case AI_PROCESSOR_MSG_TX_BINARY:
	case AI_PROCESSOR_MSG_RX_BINARY:
	default:
		// nothing defined yet
		if_task_state = APP_IF_STATE_IDLE;	// no reply will come
		break;
	}

    // Prepare I2C component for the next incoming message.
	// Suppressed for FILE_* messages — re-arm happens after ACK is sent via i2cTransmissionComplete().
	if (rearmI2C) {
		clear_read_buf_header();
		hx_lib_i2ccomm_enable_read(iic_id, (unsigned char *) gRead_buf, WW130_MAX_RBUF_SIZE);
	}
}

/**
 * Slave I2C transmission to master has an error.
 *
 * Called from within the ifTask loop in response to the interrupt callback in i2cs_cb_err()
 *
 * This readies us for a new command from the master
 */
static void i2cError(void) {
	XP_LT_RED;
	dbg_evt_iics_cmd("\n");
	dbg_evt_iics_cmd("I2C error\n");
	XP_WHITE;

    // Prepare for the next incoming message
    clear_read_buf_header();
    hx_lib_i2ccomm_enable_read(iic_id, (unsigned char *) gRead_buf, WW130_MAX_RBUF_SIZE);
}

/**
 * Called by the client when it has a message to send to the I2C master.
 *
 * If a string is being sent, the trailing '\0' will have been added.
 *
 * Calls hx_lib_i2ccomm_enable_write() and response arrives in i2cs_cb_rx()
 *
 * @param message = pointer to the buffer containing the message (null-terminated if a string)
 * @param messageType =
 * @param length = number of bytes to send
 */
static void i2ccomm_write_enable(uint8_t * message, aiProcessor_msg_type_t messageType, uint16_t length) {
    uint16_t checksum;
    I2CCOMM_ERROR_E ret;

    if (length > WW130_MAX_PAYLOAD_SIZE) {
    	length = WW130_MAX_PAYLOAD_SIZE;
    }

    // prepare write buffer for write process
    gWrite_buf[I2CFMT_FEATURE_OFFSET] = WW130_CMD_FEATURE;
    gWrite_buf[I2CFMT_COMMAND_OFFSET] = messageType; // master is receiving a string
    gWrite_buf[I2CFMT_PAYLOADLEN_LSB_OFFSET] = length & 0xff;
    gWrite_buf[I2CFMT_PAYLOADLEN_MSB_OFFSET] = (length >> 8) & 0xff;

    // Now copy the payload to the right place
	memcpy(&gWrite_buf[I2CFMT_PAYLOAD_OFFSET], message, length);

	crc16_ccitt_generate(gWrite_buf, I2CFMT_PAYLOAD_OFFSET + length, &checksum);
	// CRC is BE
    gWrite_buf[I2CCOMM_HEADER_SIZE + length] = (checksum >> 8) & 0xff;
    gWrite_buf[I2CCOMM_HEADER_SIZE + length + 1] = checksum & 0xff;

    dbg_evt_iics_cmd("Sending %d bytes: Header %d, payload %d, checksum %d",
    		(I2CCOMM_HEADER_SIZE + length + I2CCOMM_CHECKSUM_SIZE),
			I2CCOMM_HEADER_SIZE,
			length,
			I2CCOMM_CHECKSUM_SIZE
    );

    // if it's s atring then print it (it will be null-terminated)
    if ((messageType == AI_PROCESSOR_MSG_RX_STRING) || (messageType == AI_PROCESSOR_MSG_RX_EVENT)) {
    	dbg_evt_iics_cmd(" '%s' (type %d)\n", (char *) message, (int) messageType);
    }
    else {
    	dbg_evt_iics_cmd("\n");
    }

    // This is a wrapper around SCB_CleanDCache_by_Addr() - ensures that any data in the D-cache is committed to RAM
    hx_CleanDCache_by_Addr((void *) gWrite_buf, I2CCOMM_MAX_RBUF_SIZE);

    // for debugging, print the buffer (suppressed during a file transfer)
    XP_LT_GREY;
    if (!consoleQuiet()) {
        printf_x_printBuffer((uint8_t *) gWrite_buf, I2CCOMM_HEADER_SIZE + length + I2CCOMM_CHECKSUM_SIZE);
    }
    XP_WHITE;

    // non-blocking I2C transmit. Expect an interrupt in i2cs_cb_tx() soon.
    ret = hx_lib_i2ccomm_enable_write(iic_id, gWrite_buf);

    if(ret != I2CCOMM_NO_ERROR){
    	xprintf("I2C write error %d\n", ret);
    }

	// Start a timer in case the master does not read our data. The first message after a boot gets the short
	// BLE_PROBE_TIME, to find out quickly whether there is a BLE processor. xTimerChangePeriod() also starts
	// (or restarts) the timer.
	// Wait a short time for space in the timer command queue. With no wait, a queue that was full for a moment
	// made this fail at once, and the assert below then hung the processor (13 Oct 2026, during a firmware update).
	if (xTimerChangePeriod(timerHndlMissingMaster,
			pdMS_TO_TICKS(bleProbePending ? BLE_PROBE_TIME : MISSINGMASTERTIME), pdMS_TO_TICKS(100)) != pdPASS) {
		configASSERT(0);	// TODO add debug messages?
	}
}

/*************************************** Local Function Definitions *****************************/

/**
 * Implements state machine when in APP_IF_STATE_IDLE
 *
 */
static APP_MSG_DEST_T handleEventForIdle(APP_MSG_T rxMessage) {
	APP_MSG_EVENT_E event;
	uint32_t data;
	APP_MSG_DEST_T sendMsg;
	sendMsg.destination = NULL;
    uint32_t length;
    //char message[5 + UTCSTRINGLENGTH ];	// 'Wake 2025-02-13T22:33:44Z'
    // Long enough for the "Sleep" message: "Sleep " + OP_PARAMETER_NUM_ENTRIES values of up to "65535 ",
    // 240 characters for 39 ops. Static: too big for this task's stack, and only this task uses it
    static char message[WW130_MAX_PAYLOAD_SIZE + 1];

	event = rxMessage.msg_event;
	data = rxMessage.msg_data;

	length = rxMessage.msg_parameter & ~IFTASK_LINE_IS_EVENT;
	if (length > WW130_MAX_PAYLOAD_SIZE) {
		length = WW130_MAX_PAYLOAD_SIZE;
	}

	switch (event) {

	case APP_MSG_IFTASK_I2CCOMM_RX_READY:
		// Here when I2C message arrived
		if (bleUnresponsive) {
			// The BLE processor has sent us a command, so it is there after all
			bleUnresponsive = false;	// Self test bit 14 stays set until a 'selftest' reply carries it (#246)
			XP_LT_GREEN;
			xprintf("BLE processor has contacted us: messages to it resumed\n");
			XP_WHITE;
		}
		if_task_state = APP_IF_STATE_I2C_RX;
		// Read and parse the incoming data. Messages of type  AI_PROCESSOR_MSG_TX_STRING are passed to the CLI task for parsing and executing
		i2cRxDataReady();
		break;

	case APP_MSG_IFTASK_I2CCOMM_ERR:
		// Unexpected. Could be caused by WW130 doing an unexpected I2C read. Ignore.
		i2cError();
		break;


	case APP_MSG_IFTASK_I2CCOMM_PA0_INT_IN:
		// Not used at the moment
		break;

//	case APP_MSG_IFTASK_I2CCOMM_CLI_STRING_RESPONSE:
//	case APP_MSG_IFTASK_I2CCOMM_CLI_BINARY_RESPONSE:
//		// This could happen if the response we want to send to the I2C master is ready too late,
//		// and the master has attempted to read before data is ready, in which case we get an I2C error
//		// and the state machine returns us to IDLE.
//		// So just ignore this, and stay in IDLE.
//		break;


	case APP_MSG_IFTASK_I2CCOMM_CLI_STRING_RESPONSE:
	case APP_MSG_IFTASK_I2CCOMM_CLI_STRING_CONTINUES:
		// Here if there are several lines from the CLI response, or a reply deferred while our own message was unread.
		// The last line is the reply (type 4), earlier ones type 12 (#314)
		sendLockedI2CMessage((uint8_t *) data, cliStringType(rxMessage), (uint16_t) length);
		if_task_state = APP_IF_STATE_I2C_TX;
		break;


	case APP_MSG_IFTASK_I2CCOMM_CLI_BINARY_RESPONSE:
	case APP_MSG_IFTASK_I2CCOMM_CLI_BINARY_CONTINUES:
		// Return this binary data to the BLE processor
		// AI_PROCESSOR_MSG_RX_BINARY means the BLE processor will see a "receive binary" message
		sendLockedI2CMessage((uint8_t *) data, AI_PROCESSOR_MSG_RX_BINARY, (uint16_t) length);
		if_task_state = APP_IF_STATE_I2C_TX;
		break;


	case APP_MSG_IFTASK_MSG_TO_MASTER:
		// Here when this processor initiates communications with MKL62BA.
		// This shares APP_IF_STATE_I2C_TX with MKL62BA-initiated exchanges rather
		// than using a dedicated "slave-initiated" state - see if_task.h for why.
		// Unprompted, even when it follows a command (its reply has gone already): type 12 (#314)
		sendLockedI2CMessage((uint8_t *) data, AI_PROCESSOR_MSG_RX_EVENT, (uint16_t) length);
		if_task_state = APP_IF_STATE_I2C_TX;
		break;

	case APP_MSG_IFTASK_FREERTOS_INIT:
		// Here as this task starts (warm boot) or when the last FreeRTOS task has done its one-off initialisation
		// (cold boot): see wakeMessageQueued. Time to send the wake message, with the AI processor's time, to the
		// BLE processor. Early in a warm boot the RTC may still read the time at sleep: the BLE processor only logs
		// the difference, and sends setutc every wake.
		if (woken == APP_WAKE_REASON_MD) {
			// Special wake message if the wake was due to motion detection
			snprintf(message, sizeof(message), "Motion ");
			exif_utc_get_rtc_as_utc_string(&message[7], UTCSTRINGLENGTH );
		}
		else if (woken == APP_WAKE_REASON_TIMER) {
			// Special wake message if the wake was due to timer
			snprintf(message, sizeof(message), "Timer ");
			exif_utc_get_rtc_as_utc_string(&message[6], UTCSTRINGLENGTH );
		}
		else {
			snprintf(message, sizeof(message), "Wake ");
			exif_utc_get_rtc_as_utc_string(&message[5], UTCSTRINGLENGTH );
		}

		// The first message after a boot: it also finds out whether the BLE processor is there (see BLE_PROBE_TIME)
		bleProbePending = true;
		sendI2CMessage((uint8_t *) message, AI_PROCESSOR_MSG_RX_EVENT, strlen(message) );	// unprompted (#314)
		if_task_state = APP_IF_STATE_I2C_TX;
		break;

	case APP_MSG_IFTASK_INACTIVITY:
		// We are being asked to send a message to the BLE processor
		// Then set a semaphore to say it is done and we can sleep

		lastMessageSent = true;

		if (bleUnresponsive) {
			// Nobody to tell: skip the "Sleep" message and let DPD go ahead now (the image task is the other
			// participant in shutdownBarrier)
			reportReadyToSleep(" (BLE processor unresponsive, no Sleep message)");
			break;
		}

		// send all of the opParameters as integers
		snprintf(message, sizeof(message), "Sleep ");

		for (uint8_t i=0; i < OP_PARAMETER_NUM_ENTRIES; i++) {
			size_t next = strlen(message);	// points to the place where we should write the next parameter
			snprintf(&message[next], sizeof(message) - next, "%d ", fatfs_getOperationalParameter(i));
		}

		sendI2CMessage((uint8_t *) message, AI_PROCESSOR_MSG_RX_EVENT, strlen(message) );	// unprompted (#314)
		if_task_state = APP_IF_STATE_I2C_TX;

		break;

	case APP_MSG_IFTASK_SELFTEST_FINAL:
		// A 'selftest' reply went before the FatFS task had mounted the card, with bit 15 (provisional) set. Now the
		// checks are done: send the final bits unprompted, in the same form as the reply (#290). Sent by this task
		// rather than with sendMsgToMaster(), so that it is deferred, not dropped, while an exchange is under way.
		// Not after "Sleep": the BLE processor treats us as asleep then
		if (bleUnresponsive || lastMessageSent) {
			break;
		}
		snprintf(message, sizeof(message), "selfTest %04x", selfTest_getReplyBits());
		sendI2CMessage((uint8_t *) message, AI_PROCESSOR_MSG_RX_EVENT, strlen(message) );	// unprompted (#314)
		if_task_state = APP_IF_STATE_I2C_TX;
		break;


#ifdef TEST_INT_PULSE
	case APP_MSG_IFTASK_I2CCOMM_PA0_INT_OUT:
		// Interrupt the MKL62BA by driving this pin low. At present the WW130 only responds when the pin goes high again,
		// after a delay.
		interprocessor_interrupt_assert();

		// start a timer to undo this (take the pin high). This generates a APP_MSG_IFTASK_I2CCOMM_PA0_TIMER message
		//dbg_printf(DBG_LESS_INFO, "DEBUG: change period to %d\r\n", data);
		if (data > 0) {
			if( xTimerChangePeriod(timerInterruptPulse, (data / portTICK_PERIOD_MS), 100 ) != pdPASS ) {
				configASSERT(0);	// TODO add debug messages?
			}
			if (xTimerStart(timerInterruptPulse, 0)!= pdPASS) {
				configASSERT(0);	// TODO add debug messages?
			}
		}

		// TODO think about this state...
		// It is only used for testing via a CLI command and might be deleted.
		if_task_state = APP_IF_STATE_PA0;
		break;

#endif // TEST_INT_PULSE

	default:
		// Here for events that are not expected in this state.
		flagUnexpectedEvent(rxMessage);
		break;
	}

	// If non-null then our task sends another message to another task
	return sendMsg;
}

/**
 * Implements state machine when in APP_IF_STATE_I2C_RX
 *
 * This state is entered when an I2C message arrives from the MKL62BA
 * (initiated by MKL62BA)
 */
static APP_MSG_DEST_T  handleEventForStateI2CRx(APP_MSG_T rxMessage) {
	APP_MSG_EVENT_E event;
	uint32_t data;
	APP_MSG_DEST_T sendMsg;
	sendMsg.destination = NULL;
	uint32_t length;

	// Do this to stop compiler warnings for unused variables:
	//(void) event;

	event = rxMessage.msg_event;
	data = rxMessage.msg_data;
	length = rxMessage.msg_parameter & ~IFTASK_LINE_IS_EVENT;
	if (length > WW130_MAX_PAYLOAD_SIZE) {
		length = WW130_MAX_PAYLOAD_SIZE;
	}

	switch (event) {
	case APP_MSG_IFTASK_I2CCOMM_CLI_STRING_RESPONSE:
		// Return this string to the BLE processor: the reply (type 4), or type 12 if more lines follow (#314)
		sendLockedI2CMessage((uint8_t *) data, cliStringType(rxMessage), (uint16_t) length);
		if_task_state = APP_IF_STATE_I2C_TX;
		// The WW130 should read the message then we will get a APP_MSG_IFTASK_I2CCOMM_TX event
		// Then a call to evt_i2ccomm_tx_cb() which releases the semaphore
		break;

	case APP_MSG_IFTASK_I2CCOMM_CLI_BINARY_RESPONSE:
		// Return this binary data to the WW130
		// AI_PROCESSOR_MSG_RX_BINARY means the WW130 will see a "receive binary" message
		sendLockedI2CMessage((uint8_t *) data, AI_PROCESSOR_MSG_RX_BINARY, (uint16_t) length);
		if_task_state = APP_IF_STATE_I2C_TX;
		break;

	case APP_MSG_IFTASK_I2CCOMM_ERR:
		if_task_state = APP_IF_STATE_IDLE;
		i2cError();
		break;

	case APP_MSG_IFTASK_I2CCOMM_PA0_INT_OUT:
		// This can happen if the CLI command processor sees "int 200" or similar.
		// We shouln't execute this right away, as we still have to send the I2C response to the ww130
		// fall through deliberately - handled the same way as INACTIVITY below
	case APP_MSG_IFTASK_SELFTEST_FINAL:	// sent from IDLE (#290)
	case APP_MSG_IFTASK_INACTIVITY:
		// GitHub issue #205 - see handleEventForStateI2CTx() for why this must
		// be deferred, not dropped.
		deferEvent(rxMessage, "");
		break;

	case APP_MSG_IFTASK_I2CCOMM_PA0_INT_IN:
		// Not used at the moment
		break;

	default:
		// Here for events that are not expected in this state.
		flagUnexpectedEvent(rxMessage);
		break;
	}

	// If non-null then our task sends another message to another task
	return sendMsg;
}

/**
 * Implements state machine when in APP_IF_STATE_I2C_TX
 *
 * This is the state when the I2C interface is transmitting to the MKL62BA
 * (a response initiated by a MKL62BA request)
 */
static APP_MSG_DEST_T  handleEventForStateI2CTx(APP_MSG_T rxMessage) {
	APP_MSG_EVENT_E event;
	//uint32_t data;
	APP_MSG_DEST_T sendMsg;
	sendMsg.destination = NULL;

	event = rxMessage.msg_event;
	//data = rxMessage.msg_data;

	switch (event) {

	case APP_MSG_IFTASK_I2CCOMM_TX_DONE:
		bleProbePending = false;	// The BLE processor read our message, so it is there

		if (bleUnresponsive) {
			// It read the first message after BLE_PROBE_TIME, but within MISSINGMASTERTIME
			bleUnresponsive = false;	// Self test bit 14 stays set until a 'selftest' reply carries it (#246)
			xprintf("BLE processor read the first message late: no longer treated as unresponsive\n");
		}

		if (!consoleQuiet()) {
			XP_LT_GREEN;
			xprintf("Inter-processor interrupt released (message read).\n");
			XP_WHITE;
		}

		if (dlBinaryInFlight) {
			// Download timing. Before i2cTransmissionComplete(), which releases the CLI task to send the next packet.
			dlTxDoneTick = (TickType_t) rxMessage.msg_data;	// when the ISR saw the read
			ifTask_timeStatAdd(&dlBleTime, ((dlTxDoneTick - dlPulseTick) * 1000) / configTICK_RATE_HZ);
			dlTxDoneValid = true;
			dlBinaryInFlight = false;
		}

		i2cTransmissionComplete("IF task: message read");
		if_task_state = APP_IF_STATE_IDLE;

		if (!lastMessageSent) {
			// The BLE processor has just read our message, so it is active and may have more to send (after a late
			// read, its selftest and setutc). An 'Inactivity' deferred while it was reading is stale: the detector
			// fires again after a further idle period (ai20, 3 Nov 2026).
			dropDeferredInactivity();
		}

		if (lastMessageSent) {
			// special case just before entering DPD. Reported to shutdownBarrier below.
			// The BLE processor has read "Sleep" and treats us as asleep, so nothing deferred can be handled now
			discardDeferredEvents("the Sleep message was read");

			// This might be a good place to add some tests, as results will be at the bottom of teh screen while in DPD
//#define TESTFILENAMES
#ifdef TESTFILENAMES

			// Let's test dir_mgr_generateImageFilename() here
			uint8_t loops = 0;
			char imageFileName[13];
			rtc_time testTime;

			XP_LT_CYAN;
			while (loops < 45) {
				exif_utc_get_time(&testTime);
				dir_mgr_generateImageFilename(imageFileName, IMAGEFILENAMELEN, "BMP", exif_utc_time_to_seconds(&testTime));
				xprintf(" %d - %s\n", loops++, imageFileName);

				// delay 50ms - then we should generate 50 in a 1s interval
				vTaskDelay(pdMS_TO_TICKS(50));
			}

			XP_WHITE;

#endif // TESTFILENAMES

			reportReadyToSleep("");
		}
		break;

	case APP_MSG_IFTASK_I2CCOMM_MM_TIMER:
		// Master failed to respond to our attempt to send I2C data
		if (bleProbePending) {
			// It was the first message after this boot: treat the BLE processor as absent until it contacts us.
			// But leave /IP_INT low and the message armed until MISSINGMASTERTIME, in case it is only late.
			bleProbePending = false;
			bleUnresponsive = true;
			selfTest_setErrorBits(1 << SELF_TEST_AI_NO_BLE);
			XP_LT_RED;
			xprintf("BLE processor did not read the first message within %dms: treating it as unresponsive\n",
					BLE_PROBE_TIME);
			XP_WHITE;

			if (xTimerChangePeriod(timerHndlMissingMaster,
					pdMS_TO_TICKS(MISSINGMASTERTIME - BLE_PROBE_TIME), pdMS_TO_TICKS(100)) != pdPASS) {
				configASSERT(0);
			}
			break;	// stay in this state
		}

		XP_LT_RED;
		xprintf("I2C master did not read our I2C message\n");
		XP_WHITE;

		// Release /IP_INT and drop the message (it stays armed in the I2C slave until the next one replaces it)
		interprocessor_interrupt_release(xTaskGetTickCount());

		// Not a time worth averaging: the next packet's AI time starts again from its own read
		dlBinaryInFlight = false;
		dlTxDoneValid = false;

		i2cTransmissionComplete("IF task: message not read");
		if_task_state = APP_IF_STATE_IDLE;

		if (lastMessageSent) {
			// The "Sleep" message was not read. Enter DPD anyway: without this the device never sleeps when the
			// BLE processor stops answering (TX_DONE, above, is the only other place this is done).
			discardDeferredEvents("going to sleep");
			reportReadyToSleep(" (the Sleep message was not read)");
		}
		break;

	case APP_MSG_IFTASK_I2CCOMM_ERR:
		// Stay in this state: /IP_INT is still low and our message still armed, so wait for TX_DONE or the no-read
		// timeout, which release the pin. Going to IDLE here left the pin low with no one to release it.
		i2cError();
		break;

	case APP_MSG_IFTASK_I2CCOMM_PA0_INT_IN:
		// Not used at the moment
		break;

	case APP_MSG_IFTASK_SELFTEST_FINAL:	// sent from IDLE (#290)
	case APP_MSG_IFTASK_INACTIVITY:
		// GitHub issue #205: this can genuinely arrive mid-I2C-exchange - the
		// inactivity detector (inactivity.c, USEIDLETASK) fires whenever the
		// CPU idle task has run continuously for OP_PARAMETER_INTERVAL_BEFORE_DPD
		// (default 1000ms), which can happen here if the exchange is just
		// waiting on the master to read the data (bounded by the much longer
		// Missing Master timer), not because "activity" in the everyday sense
		// stopped. Previously fell to the default case below and was silently
		// dropped with no retry - IDLE's handler (the only one that acts on
		// this event, sending the final "Sleep" message) would then never see
		// it, so the device never entered DPD until power-cycled. Defer it
		// the same way as the other events below, so it is replayed once we
		// are back in IDLE.
		// fall through deliberately

	case APP_MSG_IFTASK_I2CCOMM_RX_READY:
		// Message has arrive while we are trying to send one ourselves!
		// TODO check this is safe to defer this event

	case APP_MSG_IFTASK_MSG_TO_MASTER:
		// Here when a second request to send a message happens while still sending the first
		// fall through deliberately

	case APP_MSG_IFTASK_I2CCOMM_CLI_STRING_RESPONSE ... APP_MSG_IFTASK_I2CCOMM_CLI_BINARY_CONTINUES:
		// This could happen if the ifTask is still sending a previous message
		// and APP_MSG_IFTASK_I2CCOMM_TX has not yet arrived. So save the response and process it when we return to IDLE
		deferEvent(rxMessage, "");
		break;

	default:
		// Here for events that are not expected in this state.
		flagUnexpectedEvent(rxMessage);
		break;
	}

	// If non-null then our task sends another message to another task
	return sendMsg;
}

/**
 * Implements state machine when in APP_IF_STATE_PA0
 *
 * This state is used to test the inter-processor interrupt
 *
 */
static APP_MSG_DEST_T  handleEventForStatePA0(APP_MSG_T rxMessage) {
	APP_MSG_EVENT_E event;
	//uint32_t data;
	APP_MSG_DEST_T sendMsg;
	sendMsg.destination = NULL;

	// Do this to stop compiler warnings for unused variables:
	//(void) event;

	event = rxMessage.msg_event;
	//data = rxMessage.msg_data;

	switch (event) {
	case APP_MSG_IFTASK_I2CCOMM_PA0_TIMER:
		interprocessor_interrupt_negate();
		if_task_state = APP_IF_STATE_IDLE;
		break;

	case APP_MSG_IFTASK_I2CCOMM_PA0_INT_IN:
		// Not used at the moment
		break;

	case APP_MSG_IFTASK_I2CCOMM_ERR:
		// Unexpected. Could be caused by WW130 doing an unexpected I2C read. Ignore.
		i2cError();
		break;

	case APP_MSG_IFTASK_SELFTEST_FINAL:	// sent from IDLE (#290)
	case APP_MSG_IFTASK_INACTIVITY:
		// GitHub issue #205 - see handleEventForStateI2CTx() for why this must
		// be deferred, not dropped.
		deferEvent(rxMessage, "");
		break;

	default:
		// Here for events that are not expected in this state.
		flagUnexpectedEvent(rxMessage);
		break;
	}

	// If non-null then our task sends another message to another task
	return sendMsg;

}

/**
 * Implements state machine when in APP_IF_STATE_DISK_OP
 *
 * Entered after dispatching OPEN_FILE, APPEND_FILE, or CLOSE_FILE to fatfs_task
 * during a file receive session. Handles the completion event and sends the
 * appropriate "ftx ack" or "ftx err" response to the nRF52832.
 */
static APP_MSG_DEST_T  handleEventForStateDiskOp(APP_MSG_T rxMessage) {
	APP_MSG_EVENT_E event;
	APP_MSG_DEST_T  sendMsg;
	APP_MSG_T       send_msg;
	char            ackStr[16];
	TickType_t 		elapsedTime;

	sendMsg.destination = NULL;
	event = rxMessage.msg_event;

	switch (event) {

	case APP_MSG_IFTASK_DISK_WRITE_COMPLETE:

		// How long did it take?
		elapsedTime = app_getElapsedMs(fileRxStartTime);
	    if (!g_fileRxActive) {
	        XP_LT_BLUE;	// colour for File TX operations
	        xprintf("   FileTX: disk operation took %dms\n", elapsedTime);
	        XP_WHITE;
	    }
	    else if (elapsedTime > SLOW_DISK_OP_WARNING_MS) {
	        // Quiet mode normally suppresses this per-packet timing (see above),
	        // but an unusually slow individual disk operation is worth flagging
	        // even mid-transfer - this print is rare by construction, so it
	        // shouldn't itself perturb the timing it's reporting on.
	    	// Not an error - due to slow SD card operations sometimes
	        XP_LT_RED;
	        xprintf("   FileTX: disk operation took %dms (slow!)\n", elapsedTime);
	        XP_WHITE;
	    }

		switch (diskPhase) {

		case DISK_PHASE_FILE_OPEN:
			if (fileRxOp.res != FR_OK) {
				fileRxPendingErr = FILERX_ERR_FILE_OPEN;
				restoreInactivityPeriod();	// session ends here — no CLOSE follows
				snprintf(ackStr, sizeof(ackStr), "ftx err %d", (int)fileRxPendingErr);
				sendI2CMessage((uint8_t *)ackStr, AI_PROCESSOR_MSG_RX_STRING, strlen(ackStr));
			}
			else {
				sendI2CMessage((uint8_t *)"ftx ack 0", AI_PROCESSOR_MSG_RX_STRING, 9);

				// Transfer is actually proceeding now - safe to suppress the
				// high-volume per-packet logging from here on (restored in
				// restoreInactivityPeriod()). See the comment in
				// AI_PROCESSOR_MSG_FILE_START for why this isn't set any earlier.
				g_fileRxActive = true;
			}
			if_task_state = APP_IF_STATE_I2C_TX;
			break;

		case DISK_PHASE_FILE_DATA:
			if (fileRxOp.res != FR_OK) {
				fileRxPendingErr = FILERX_ERR_FILE_WRITE;
				fileRx_abort();

				fileRxOp.closeWhenDone = true;
				fileRxOp.deleteOnClose = true;
				fileRxOp.buffer        = NULL;
				fileRxOp.length        = 0;
				fileRxOp.senderQueue   = xIfTaskQueue;

				send_msg.msg_event     = APP_MSG_FATFSTASK_CLOSE_FILE;
				send_msg.msg_data      = (uint32_t)&fileRxOp;

				xQueueSend(xFatTaskQueue, &send_msg, __QueueSendTicksToWait);

				diskPhase = DISK_PHASE_FILE_CLOSE;

				/* stay in DISK_OP — wait for close before reporting error */
			}
			else {
				snprintf(ackStr, sizeof(ackStr), "ftx ack %u", (unsigned)fileRxPacketNum);
				sendI2CMessage((uint8_t *)ackStr, AI_PROCESSOR_MSG_RX_STRING, strlen(ackStr));
				if_task_state = APP_IF_STATE_I2C_TX;
			}
			break;

		case DISK_PHASE_FILE_CLOSE:
			// File closed: the session is over however we got here
			restoreInactivityPeriod();

			if (fileRxPendingErr != FILERX_OK) {
				snprintf(ackStr, sizeof(ackStr), "ftx err %d", (int)fileRxPendingErr);
			}
			else {
				snprintf(ackStr, sizeof(ackStr), "ftx ack end");
			}
			sendI2CMessage((uint8_t *)ackStr, AI_PROCESSOR_MSG_RX_STRING, strlen(ackStr));

			if_task_state = APP_IF_STATE_I2C_TX;
			break;

		default:
			break;
		}
		break;

	case APP_MSG_IFTASK_I2CCOMM_PA0_INT_IN:
		/* Not used at the moment */
		break;

	default:
		/* Defer non-file events while waiting for disk op — nRF52832 is blocked on ACK */
		deferEvent(rxMessage, " during disk op");
		break;
	}

	return sendMsg;
}

/**
 * For state machine: Print a red message to see if there are unhandled events we should manage
 */
static APP_MSG_DEST_T flagUnexpectedEvent(APP_MSG_T rxMessage) {
	APP_MSG_EVENT_E event;
	APP_MSG_DEST_T sendMsg;
	sendMsg.destination = NULL;

	event = rxMessage.msg_event;

	XP_LT_RED;
	if ((event >= APP_MSG_IFTASK_FIRST) && (event < APP_MSG_IFTASK_LAST)) {
		xprintf("IF Task unhandled event '%s' in '%s'\r\n", ifTaskEventString[event - APP_MSG_IFTASK_FIRST], ifTaskStateString[if_task_state]);
	}
	else {
		xprintf("IF Task unhandled event 0x%04x in '%s'\r\n", event, ifTaskStateString[if_task_state]);
	}
	XP_WHITE;

	// A message to the BLE processor (a CLI reply, or from another task) was sent by a task that took xI2CTxSemaphore.
	// Dropping it without giving the semaphore back blocks the CLI task for ever on its next reply: the console and
	// I2C commands die, the IF task waits in I2C_RX and the device never sleeps (field hang, 2 Dec 2026).
	if ((event == APP_MSG_IFTASK_MSG_TO_MASTER) ||
			((event >= APP_MSG_IFTASK_I2CCOMM_CLI_STRING_RESPONSE) && (event <= APP_MSG_IFTASK_I2CCOMM_CLI_BINARY_CONTINUES))) {
		ifTask_giveI2cTx("IF task: unexpected event dropped");
		errorLog_add("IF task dropped event 0x%04x in '%s': I2C TX semaphore released", event,
				ifTaskStateString[if_task_state]);
	}

	// If non-null then our task sends another message to another task
	return sendMsg;
}

/**
 * Tells shutdownBarrier that this task is ready for DPD, once per boot.
 *
 * Called when the "Sleep" message has been read, when it was not read in time, or instead of sending it when the
 * BLE processor is unresponsive. The image task is the other participant; DPD follows when both have reported.
 *
 * @param why Text for the console.
 */
static void reportReadyToSleep(const char *why) {
	if (readyToSleepReported) {
		return;
	}
	readyToSleepReported = true;
	xprintf("IF task ready to sleep%s.\n", why);
	barrier_ready(&shutdownBarrier);
}

/**
 * Saves an event that can't be handled in the current state, to be re-issued when we return to IDLE.
 *
 * Up to DEFERRED_EVENTS_MAX are kept, oldest first. 'Inactivity' is kept at most once, as the detector repeats it.
 * Until 3 Nov 2026 there was one slot, and a later event overwrote an earlier one: in ai20 an 'Inactivity'
 * overwrote the BLE processor's selftest command. Holding /IP_INT low until the read makes such overlaps longer.
 *
 * @param rxMessage - the event to defer
 * @param when - text added to the log line, e.g. " during disk op"
 */
static void deferEvent(APP_MSG_T rxMessage, const char *when) {
	XP_BROWN;
	xprintf("Deferring event 0x%04x%s\n", rxMessage.msg_event, when);
	XP_WHITE;

	if (rxMessage.msg_event == APP_MSG_IFTASK_INACTIVITY) {
		for (uint8_t i = 0; i < deferredCount; i++) {
			if (deferredEvents[i].msg_event == APP_MSG_IFTASK_INACTIVITY) {
				return;	// already waiting
			}
		}
	}

	if (deferredCount >= DEFERRED_EVENTS_MAX) {
		discardEvent(rxMessage, "too many deferred events");
		return;
	}

	deferredEvents[deferredCount++] = rxMessage;
}

/**
 * Drops an event without handling it, and logs it.
 *
 * A message to the BLE processor (from another task, or a CLI response) is sent by a task that took xI2CTxSemaphore
 * and waits for i2cTransmissionComplete() to give it back. Give it back here instead, or that task blocks forever.
 *
 * @param msg - the event dropped
 * @param why - the reason, for the log
 */
static void discardEvent(APP_MSG_T msg, const char *why) {
	APP_MSG_EVENT_E event = msg.msg_event;

	XP_BROWN;
	xprintf("Dropping event 0x%04x: %s\n", event, why);
	XP_WHITE;

	if (eventHoldsI2cTx(event)) {
		ifTask_giveI2cTx("IF task: event discarded");
	}
}

/**
 * Whether an event is a message to the BLE processor whose sender took xI2CTxSemaphore: a sendMsgToMaster() line or
 * a CLI response. The sender's buffer stays in use, and the semaphore taken, until the message has been read.
 *
 * @param event - the event
 * @return true if the sender holds xI2CTxSemaphore
 */
static bool eventHoldsI2cTx(APP_MSG_EVENT_E event) {
	return (event == APP_MSG_IFTASK_MSG_TO_MASTER) ||
			((event >= APP_MSG_IFTASK_I2CCOMM_CLI_STRING_RESPONSE) && (event <= APP_MSG_IFTASK_I2CCOMM_CLI_BINARY_CONTINUES));
}

/**
 * Removes a deferred 'Inactivity', if there is one. Called when the BLE processor has read one of our messages.
 *
 * The inactivity detector fires again once all tasks have been idle for a further period, so this delays sleep
 * but never prevents it.
 */
static void dropDeferredInactivity(void) {
	uint8_t kept = 0;

	for (uint8_t i = 0; i < deferredCount; i++) {
		if (deferredEvents[i].msg_event == APP_MSG_IFTASK_INACTIVITY) {
			xprintf("Deferred 'Inactivity' dropped: the BLE processor has just read our message\n");
		}
		else {
			deferredEvents[kept++] = deferredEvents[i];
		}
	}
	deferredCount = kept;
}

/**
 * Drops every deferred event, logging each. Called when we are about to sleep.
 *
 * @param why - the reason, for the log
 */
static void discardDeferredEvents(const char *why) {
	for (uint8_t i = 0; i < deferredCount; i++) {
		discardEvent(deferredEvents[i], why);
	}
	deferredCount = 0;
}

/**
 * @brief Reports the IF task as stuck, if it has been out of IDLE too long while the device is idle.
 *
 * Called when 'Inactivity' arrives in a state other than IDLE. 'Inactivity' means every task has been idle for
 * the whole period, so a long stay out of IDLE then means the device wants to sleep and something stops it.
 * The first time in a stay: the console summary and an ERRORS.CSV entry. After that the console summary only,
 * every STUCK_REPEAT_MS. Added for the field hang of 2 Dec 2026 (2026-12-02_errorRecovery).
 */
static void checkStuck(void) {
	TickType_t now = xTaskGetTickCount();
	uint32_t inStateMs = (uint32_t) (((now - stateEnteredTick) * 1000) / configTICK_RATE_HZ);
	char semaphore[120];

	if (inStateMs < STUCK_MS) {
		return;
	}

	if (!stuckReported) {
		stuckReported = true;
		stuckReportTick = now;
		printStuckSummary(inStateMs);
		ifTask_describeI2cTx(semaphore, sizeof(semaphore));
		errorLog_add("Stuck: IF task in '%s' for %us. Last BLE command '%s' %us ago. I2C TX semaphore %s. CLI task: %s",
				ifTaskStateString[if_task_state], (unsigned) (inStateMs / 1000),
				lastBleCommand, (unsigned) secondsSince(lastBleCommandTick),
				semaphore, cli_getStateString());
	}
	else if ((now - stuckReportTick) >= pdMS_TO_TICKS(STUCK_REPEAT_MS)) {
		stuckReportTick = now;
		printStuckSummary(inStateMs);
	}
}

/**
 * @brief Prints what the IF task is waiting for, the I2C TX semaphore, and the state of each task.
 *
 * @param inStateMs how long the IF task has been in its current state
 */
static void printStuckSummary(uint32_t inStateMs) {
	char semaphore[120];
	TaskHandle_t task;

	ifTask_describeI2cTx(semaphore, sizeof(semaphore));

	XP_LT_RED;
	xprintf("\n**** IF task stuck ****\n");
	XP_WHITE;
	xprintf("IF task in '%s' for %us\n", ifTaskStateString[if_task_state], (unsigned) (inStateMs / 1000));
	xprintf("Last BLE processor command '%s', %us ago\n", lastBleCommand, (unsigned) secondsSince(lastBleCommandTick));
	xprintf("I2C TX semaphore %s\n", semaphore);
	xprintf("Deferred events (%d):", deferredCount);
	for (uint8_t i = 0; i < deferredCount; i++) {
		xprintf(" 0x%04x", deferredEvents[i].msg_event);
	}
	xprintf("\n");

	xprintf("Task       FreeRTOS   Stack free  Task state\n");
	for (uint8_t i = 0; i < numTasksRegistered; i++) {
		task = internalStates[i].task_id;
		xprintf("%-10s %-10s %10u  %s\n", pcTaskGetName(task), taskStateName(eTaskGetState(task)),
				(unsigned) uxTaskGetStackHighWaterMark(task), internalStates[i].stateString());
	}
	XP_LT_RED;
	xprintf("****\n");
	XP_WHITE;
}

/**
 * @brief Seconds from a tick count to now.
 *
 * @param tick the earlier tick count
 * @return whole seconds since then
 */
static uint32_t secondsSince(TickType_t tick) {
	return (uint32_t) ((xTaskGetTickCount() - tick) / configTICK_RATE_HZ);
}

/**
 * @brief A FreeRTOS task state as a word.
 *
 * @param state from eTaskGetState()
 * @return the name, e.g. "Blocked"
 */
static const char * taskStateName(eTaskState state) {
	switch (state) {
	case eRunning:		return "Running";
	case eReady:		return "Ready";
	case eBlocked:		return "Blocked";
	case eSuspended:	return "Suspended";
	case eDeleted:		return "Deleted";
	default:			return "Invalid";
	}
}

/**
 * The message type for a line of a command's output (#314, ww-hardware #99)
 *
 * The last line is the reply, AI_PROCESSOR_MSG_RX_STRING (4). A line with more to follow, or one sent after the
 * reply, is AI_PROCESSOR_MSG_RX_EVENT (12), so the BLE processor ends the command only on the reply. The CLI task
 * marks those lines with IFTASK_LINE_IS_EVENT in msg_parameter.
 *
 * @param msg - an APP_MSG_IFTASK_I2CCOMM_CLI_STRING_RESPONSE or _CONTINUES message
 * @return the message type to send it with
 */
static aiProcessor_msg_type_t cliStringType(APP_MSG_T msg) {
	if ((msg.msg_parameter & IFTASK_LINE_IS_EVENT) != 0) {
		return AI_PROCESSOR_MSG_RX_EVENT;
	}
	return AI_PROCESSOR_MSG_RX_STRING;
}

/**
 * Sends an I2C message to the BLE processor.
 *
 * /IP_INT handshake (3 Nov 2026, ww-hardware IP_INT_handshake_spec.md): waits until /IP_INT has been high for
 * IP_INT_HIGH_MIN_MS, builds the message and arms the I2C slave, then drives /IP_INT low. Low means a complete
 * message is waiting. The BLE processor reads it while the pin is low, and i2csTxDoneEvent() releases the pin
 * when the read completes (or the no-read timeout does).
 *
 * When the read is completed the I2C module generates a i2csTxDoneEvent() callback
 * which is used to change the state machine and release the semaphore.
 *
 * @param data - the message payload
 * @param messageType - the message type, sent in the header
 * @param payloadLength - the number of bytes in data
 */
static void sendI2CMessage(uint8_t * data, aiProcessor_msg_type_t messageType, uint16_t payloadLength) {
	TickType_t sinceRelease;

	txHoldsLock = false;	// sendLockedI2CMessage() sets it again (#318)

	// Quiet for a download packet, verbose again for the string that ends the download (or any other message)
	binaryTxActive = (messageType == AI_PROCESSOR_MSG_RX_BINARY);

	// Keep /IP_INT high for at least IP_INT_HIGH_MIN_MS after the last release. One tick more, as the release
	// could have been just before a tick.
	if (ipIntReleaseValid) {
		sinceRelease = xTaskGetTickCount() - ipIntReleaseTick;
		if (sinceRelease <= pdMS_TO_TICKS(IP_INT_HIGH_MIN_MS)) {
			vTaskDelay(pdMS_TO_TICKS(IP_INT_HIGH_MIN_MS) + 1 - sinceRelease);
		}
	}

	i2ccomm_write_enable(data, messageType, payloadLength);	// Build the message and arm the I2C slave

	if (messageType == AI_PROCESSOR_MSG_RX_BINARY) {
		// Download timing: the BLE processor can start reading from the low, just below
		dlPulseTick = xTaskGetTickCount();
		if (dlTxDoneValid) {
			ifTask_timeStatAdd(&dlAiTime, ((dlPulseTick - dlTxDoneTick) * 1000) / configTICK_RATE_HZ);
		}
		dlBinaryInFlight = true;
	}

	interprocessor_interrupt_assert();	// Low: a message is waiting. Held until the BLE processor reads it.
}

/**
 * Sends an I2C message to the BLE processor for a task that took xI2CTxSemaphore: a CLI reply or a sendMsgToMaster()
 * line. i2cTransmissionComplete() gives the semaphore back when the message has been read (or not read).
 *
 * The IF task's own messages use sendI2CMessage(), so that their end does not give back a semaphore held by a line
 * that is still waiting to be sent (#318).
 *
 * @param data - the message payload
 * @param messageType - the message type, sent in the header
 * @param payloadLength - the number of bytes in data
 */
static void sendLockedI2CMessage(uint8_t * data, aiProcessor_msg_type_t messageType, uint16_t payloadLength) {
	sendI2CMessage(data, messageType, payloadLength);
	txHoldsLock = true;
}

/********************************** FreeRTOS Task  *************************************/

/**
 * FreeRTOS task responsible for handling interface with WW130
 */
static void vIfTask(void *pvParameters) {
	APP_MSG_T       rxMessage;
	APP_MSG_DEST_T  txMessage;
	QueueHandle_t   targetQueue;
	APP_MSG_T 		sendMsg;

	APP_IF_STATE_E old_state;
	const char * eventString;
	APP_MSG_EVENT_E event;
	uint32_t rxData;
	BaseType_t qResult;

	// One-off initialisation here...

    XP_CYAN;
    // Observing these messages confirms the initialisation sequence
    xprintf("Starting IFTask\n");
    XP_WHITE;

	// /IP_INT (PB11) was set up in app_main(), by ifTask_ipIntInit()

	app_i2ccomm_init();
	dbg_printf(DBG_LESS_INFO, "I2C slave instance %d configured at address 0x%02x\n", iic_id, EVT_I2CS_0_SLV_ADDR);
	dbg_printf(DBG_LESS_INFO, "I2C buffers have %d bytes, payload is %d\n",
			WW130_MAX_WBUF_SIZE, WW130_MAX_PAYLOAD_SIZE);
#ifdef INTERRUPT_PULSE_WIDTH
	dbg_printf(DBG_LESS_INFO, "Inter-processor interrupt pulse >= %dms\n", INTERRUPT_PULSE_WIDTH);
#else
	dbg_printf(DBG_LESS_INFO, "Inter-processor interrupt pulse short\n");
#endif // INTERRUPT_PULSE_WIDTH

	// TODO can we do something to detect whether there is a WW130 present, and
	// maybe stay in the UNINIT or ERROR state if not?
	if_task_state = APP_IF_STATE_IDLE;

	// Clear the saved event. This means there is to be no saved message.
	// The mechanism allows messages to be deferred till we return to IDLE. One of the handling routines might set it later.
	deferredCount = 0;

	// Warm boot: the wake message goes first, ahead of anything the other tasks queue (see wakeMessageQueued)
	if (woken != APP_WAKE_REASON_COLD) {
		sendMsg.msg_event = APP_MSG_IFTASK_FREERTOS_INIT;
		sendMsg.msg_data = 0;
		sendMsg.msg_parameter = 0;
		wakeMessageQueued = true;
		if (xQueueSendToFront(xIfTaskQueue, (void *)&sendMsg, __QueueSendTicksToWait) != pdTRUE) {
			wakeMessageQueued = false;	// ifTask_allTasksReady() sends it instead
			xprintf("send_msg=0x%x fail\r\n", sendMsg.msg_event);
		}
	}

	barrier_ready(&startupBarrier);

	// The task loops forever here, waiting for messages to arrive in its input queue
	for(;;)  {
		if (xQueueReceive ( xIfTaskQueue , &(rxMessage) , __QueueRecvTicksToWait ) == pdTRUE ) {

			event = rxMessage.msg_event;
			rxData =rxMessage.msg_data;

			// convert event to a string
			if ((event >= APP_MSG_IFTASK_FIRST) && (event < APP_MSG_IFTASK_LAST)) {
				eventString = ifTaskEventString[event - APP_MSG_IFTASK_FIRST];
			}
			else {
				eventString = "Unexpected";
			}

			if ((event == APP_MSG_IFTASK_I2CCOMM_CLI_BINARY_RESPONSE) || (event == APP_MSG_IFTASK_I2CCOMM_CLI_BINARY_CONTINUES)) {
				// A download packet: quiet from here, so the first packet's own event is not printed either
				binaryTxActive = true;
			}

			if (!consoleQuiet()) {
				XP_LT_CYAN
				xprintf("\nIF Task ");
				XP_WHITE;
				xprintf("received event '%s' (0x%04x). Rx data = 0x%08x\r\n", eventString, event, rxData);
			}

			old_state = if_task_state;

			// A task (e.g. the image task's AE report) may ask us to message the MKL62BA
			// while we are mid-exchange. The sender has already taken xI2CTxSemaphore,
			// expecting i2cTransmissionComplete() to give it back - so this event must
			// never be silently dropped, or the CLI task and the sender block forever on
			// the semaphore: the console dies and the device never sleeps.
			// IDLE handles it (sends now) and I2C_TX defers it (deferEvent()); in every
			// other state drop the message (it is best-effort telemetry) and give the
			// semaphore back ourselves so the pipeline recovers.
			// While the BLE processor is unresponsive nothing is sent to it: drop the message and give the semaphore
			// back, for the same reason as below
			if ((event == APP_MSG_IFTASK_MSG_TO_MASTER) && bleUnresponsive) {
				XP_BROWN;
				xprintf("BLE processor unresponsive - not sending message to master\n");
				XP_WHITE;
				ifTask_giveI2cTx("IF task: BLE processor unresponsive");
				continue;
			}

			if ((event == APP_MSG_IFTASK_MSG_TO_MASTER)
					&& (if_task_state != APP_IF_STATE_IDLE)
					&& (if_task_state != APP_IF_STATE_I2C_TX)) {
				XP_BROWN;
				xprintf("Busy (state '%s') - dropping message to master\n", ifTaskStateString[if_task_state]);
				XP_WHITE;
				ifTask_giveI2cTx("IF task: busy, message dropped");
				continue;
			}

			// 'Awake' (from the FatFS task, once the op parameters are loaded) needs nothing: the wake message goes
			// when APP_MSG_IFTASK_FREERTOS_INIT arrives. It usually arrives while that message waits to be read, so
			// ignore it in every state, not only IDLE (it was logged as unhandled in 'I2C TX State' every wake).
			if (event == APP_MSG_IFTASK_AWAKE) {
				continue;
			}

			// Stuck diagnostics (2 Dec 2026). The event is still handled (deferred) below
			if ((event == APP_MSG_IFTASK_INACTIVITY) && (if_task_state != APP_IF_STATE_IDLE)) {
				checkStuck();
			}

			// switch on state - and call individual event handling functions
			switch (if_task_state) {

			case APP_IF_STATE_UNINIT:
				txMessage = flagUnexpectedEvent(rxMessage);
				break;

			case APP_IF_STATE_IDLE:
				txMessage = handleEventForIdle(rxMessage);
				break;

			case APP_IF_STATE_I2C_RX:
				// When a message arrives from the MKL62BA (exchanges initiated by MKL62BA)
				txMessage = handleEventForStateI2CRx(rxMessage);
				break;

			case APP_IF_STATE_I2C_TX:
				// When I2C interface is transmitting (exchanges initiated by MKL62BA)
				txMessage = handleEventForStateI2CTx(rxMessage);
				break;

			case APP_IF_STATE_PA0:
				txMessage = handleEventForStatePA0(rxMessage);
				break;

			case APP_IF_STATE_DISK_OP:
				txMessage = handleEventForStateDiskOp(rxMessage);
				break;

			default:
				// should not happen
				txMessage = flagUnexpectedEvent(rxMessage);
				break;
			}

			if (old_state != if_task_state) {
				stateEnteredTick = xTaskGetTickCount();
				stuckReported = false;
			}

			if ((old_state != if_task_state) && !consoleQuiet()) {
				// state has changed
				XP_LT_CYAN;
				xprintf("IF Task state changed ");
				XP_WHITE;
				xprintf("from '%s' (%d) to '%s' (%d)\r\n",
						ifTaskStateString[old_state], old_state,
						ifTaskStateString[if_task_state], if_task_state);
			}

			// The processing functions might want us to execute a deferred message when we return to IDLE. One at a
			// time, as it may start a new exchange. The oldest message whose sender holds xI2CTxSemaphore first, as a
			// command from the BLE processor replayed ahead of it would wait for that semaphore to reply (#318); then
			// the oldest event.
			if ((if_task_state == APP_IF_STATE_IDLE) && (deferredCount > 0)) {
				uint8_t next = 0;

				for (uint8_t i = 0; i < deferredCount; i++) {
					if (eventHoldsI2cTx(deferredEvents[i].msg_event)) {
						next = i;
						break;
					}
				}
				sendMsg = deferredEvents[next];
				deferredCount--;
				memmove(&deferredEvents[next], &deferredEvents[next + 1], (deferredCount - next) * sizeof(APP_MSG_T));
				event = sendMsg.msg_event;
				XP_BROWN;
				xprintf("Issuing deferred event 0x%04x", event);
				XP_WHITE;
				// convert event to a string
				if ((event >= APP_MSG_IFTASK_FIRST) && (event < APP_MSG_IFTASK_LAST)) {
					xprintf(" '%s'\n", ifTaskEventString[event - APP_MSG_IFTASK_FIRST]);
				}
				else {
					xprintf("\n");
				}
				// A message whose sender holds xI2CTxSemaphore goes to the front, so that a command from the BLE processor
				// already in the queue cannot get ahead of it: in I2C_RX the message would be dropped, as the command's
				// reply needs the semaphore (#318). Anything else to the back, as before: 'Inactivity' must not get
				// ahead of a command, or "Sleep" goes first and the command is lost.
				if (eventHoldsI2cTx(event)) {
					qResult = xQueueSendToFront(xIfTaskQueue, (void *) &sendMsg, __QueueSendTicksToWait);
				}
				else {
					qResult = xQueueSend(xIfTaskQueue, (void *) &sendMsg, __QueueSendTicksToWait);
				}
				if (qResult != pdTRUE) {
					xprintf("IFTask sending event 0x%x failed\r\n", sendMsg.msg_event);
				}
				else {
					xprintf("IFTask sending event 0x%04x. Tx data = 0x%08x\r\n", sendMsg.msg_event, sendMsg.msg_data);
				}
			}

			// The processing functions might want us to send a message to another task
			if (txMessage.destination != NULL) {
				sendMsg = txMessage.message;
				targetQueue = txMessage.destination;

				if(xQueueSend( targetQueue , (void *) &sendMsg , __QueueSendTicksToWait) != pdTRUE) {
					xprintf("IFTask sending event 0x%x failed\r\n", sendMsg.msg_event);
				}
				else {
					xprintf("IFTask sending event 0x%04x. Tx data = 0x%08x\r\n", sendMsg.msg_event, sendMsg.msg_data);
				}
			}
		}
	}	// for(;;)
}

/*********************************** Interprocessor Interrupt Functions ************************************************/

#ifdef WW500

#ifdef BIDIRECTIONAL_INTERRUPT
/**
 * Interrupt callback for interprocessor interrupt pin (interrupt from MKL63BA).
 *
 * It sends an event to the ifTask queue
 *
 * On the WW500, the interrupt pin is PB11.
 * PB11 is connected to the SW2 (FTDI) switch on the WWIF100 breakout board. (P18 on the MKL62BA).
 * (on the WW500.A01 this is a wire link).
 * You can press the SW2 button for a short time. If you press it for a long time, the MKL62BA will enter DFU mode.
 *
 * Not used at present: only registered under BIDIRECTIONAL_INTERRUPT (undefined by
 * default) - see interprocessor_interrupt_init(). Confirmed 16 Sep 2026 that the BLE
 * processor (nRF52832) never drives /IP_INT as an output on this board, so it never
 * asserts this line to interrupt us.
 */
static void interprocessor_interrupt_cb(uint8_t group, uint8_t aIndex) {
    uint8_t value;
    APP_MSG_T send_msg;
	BaseType_t xHigherPriorityTaskWoken;

    hx_drv_gpio_get_in_value(AON_GPIO0, &value);

    XP_YELLOW
    dbg_printf(DBG_LESS_INFO, "\nMKL62BA interrupt Rx.\n");
    XP_WHITE;

    send_msg.msg_data = value;
    send_msg.msg_event = APP_MSG_IFTASK_I2CCOMM_PA0_INT_IN;
    //dbg_printf(DBG_LESS_INFO, "Send to ifTask 0x%x\r\n", send_msg.msg_event);

	xQueueSendFromISR( xIfTaskQueue, &send_msg, &xHigherPriorityTaskWoken );
	if( xHigherPriorityTaskWoken )  {
    	taskYIELD();
    }

	hx_drv_gpio_clr_int_status(AON_GPIO0);
}
#endif // BIDIRECTIONAL_INTERRUPT

/**
 * Configure PB11 as GPIO2 to be used as the inter-processor interrupt signal
 * This is the signal called /IP_INT.
 *
 * PB11 can either be an output to the MKL62BA - driven as 0 - or an input.
 *
 * When PB11 is an input then it can be enabled as an interrupt. This allows the MKL62BA to interrupt this chip
 * by driving PB11 low. That is - the same PB11 signal can be used by either side to interrupt the other.
 *
 * Not used at present: confirmed 16 Sep 2026 that the BLE processor (nRF52832) never
 * drives /IP_INT as an output on this board (WW500.C02) - it configures the pin
 * PIN_INPUT-only (main.c:523 in the ww-hardware repo). So the interrupt-input side of
 * this pin (below) is currently dead - guarded by BIDIRECTIONAL_INTERRUPT, undefined by
 * default. Define it to reinstate this if a future board revision needs it again.
 *
 * This registers a callback to interprocessor_interrupt_cb() which in turn sends an event to the comm_task loop,
 * which in turn sends a message to main_task
 *
 * TODO move to pinmux_init()?
 */
static void interprocessor_interrupt_init(void) {
    SCU_PAD_PULL_LIST_T pad_pull_cfg;
	//uint8_t gpio_value;

	// PB11 resets as an input with a weak pull-down (HX6538 datasheet), which with the BLE processor's pull-up can
	// leave /IP_INT at an undefined level. Pull it up first, then make it the GPIO2 input.
	// This device can then set PB11 to an output at logic 0 to change the state of the pin.
    hx_drv_scu_get_all_pull_cfg(&pad_pull_cfg);
	pad_pull_cfg.pb11.pull_en = SCU_PAD_PULL_EN;
	pad_pull_cfg.pb11.pull_sel = SCU_PAD_PULL_UP;
    hx_drv_scu_set_all_pull_cfg(&pad_pull_cfg);

    hx_drv_gpio_set_input(GPIO2);
    hx_drv_scu_set_PB11_pinmux(SCU_PB11_PINMUX_GPIO2, 1);

#ifdef BIDIRECTIONAL_INTERRUPT
	// Not used at present - see function comment above and BIDIRECTIONAL_INTERRUPT.
	hx_drv_gpio_clr_int_status(GPIO2);
	hx_drv_gpio_cb_register(GPIO2, interprocessor_interrupt_cb);	// define ISR
	hx_drv_gpio_set_int_type(GPIO2, GPIO_IRQ_TRIG_TYPE_EDGE_FALLING);	// only when PB11 goes low
	//hx_drv_gpio_set_int_type(GPIO2, GPIO_IRQ_TRIG_TYPE_EDGE_BOTH);	// When PB11 goes low, then when it goes high
	hx_drv_gpio_set_int_enable(GPIO2, 1);	// 1 means enable interrupt
#endif // BIDIRECTIONAL_INTERRUPT

	//hx_drv_gpio_get_in_value(GPIO2, &gpio_value);
	//xprintf("Initialised PB11 (GPIO2) as input. Read %d\n", gpio_value);
}

/**
 * Releases /IP_INT at the end of a message: drives it high, then back to an input (the idle state, pulled up).
 *
 * ISR-safe (no console output), as i2csTxDoneEvent() calls it.
 *
 * @param now - the tick count now, from xTaskGetTickCountFromISR() or xTaskGetTickCount()
 */
static void interprocessor_interrupt_release(TickType_t now) {
	hx_drv_gpio_set_out_value(GPIO2, GPIO_OUT_HIGH);
	hx_drv_gpio_set_input(GPIO2);

	ipIntReleaseTick = now;
	ipIntReleaseValid = true;
}

/**
 * Switches /IP_INT from an interrupt input to an active low output.
 *
 * /IP_INT is PB11 on the HX6538, allocated to GPIO2
 *
 * This will interrupt the MKL62BA. The pin needs to be taken high again
 * by interprocessor_interrupt_negate() after a suitable delay.
 */
static void interprocessor_interrupt_assert(void) {

#ifdef BIDIRECTIONAL_INTERRUPT
	// disable the interrupt, so we don't interrupt ourself
	hx_drv_gpio_set_int_enable(GPIO2, 0);	// 0 means disable interrupt
#endif // BIDIRECTIONAL_INTERRUPT

	// Sets PA0 as an output and drive low, then delay, then high, then set as an input
    hx_drv_gpio_set_output(GPIO2, GPIO_OUT_LOW);

#if 0
    // for testing:
	uint8_t pinValue;
	hx_drv_gpio_get_in_value(GPIO2, &pinValue);
	XP_LT_GREEN;
	xprintf("Set PB11 as an output, driven to 0 (GPIO2). Read back as %d\n", pinValue);
	XP_WHITE;
#else
	if (!consoleQuiet()) {
		XP_LT_GREEN;
		xprintf("Assert inter-processor interrupt.\n");
		XP_WHITE;
	}
#endif
}

/**
 * Switches /IP_INT from an output to an interrupt input.
 *
 * This is the second part of a process to interrupt the MKL62BA.
 * In the first part, interprocessor_interrupt_assert() took the pin low.
 */
static void interprocessor_interrupt_negate(void) {

#ifdef INTERRUPT_PULSE_WIDTH
	// Add a deliberate delay to ensure the GPIO has a minimum low and high time
	// This was an attempt to fix apparent missing interrupts at the BLE processor.
	// Actual fix was to change BLE interrupt detection code.
	vTaskDelay(pdMS_TO_TICKS(INTERRUPT_PULSE_WIDTH));
	hx_drv_gpio_set_out_value(GPIO2, GPIO_OUT_HIGH);
	vTaskDelay(pdMS_TO_TICKS(INTERRUPT_PULSE_WIDTH));
#else
	// Minimal pulse width
	hx_drv_gpio_set_out_value(GPIO2, GPIO_OUT_HIGH);
#endif //INTERRUPT_PULSE_WIDTH

	#if 0
	// This for testing:
	uint8_t pinValue;
	hx_drv_gpio_get_in_value(GPIO2, &pinValue);

	XP_LT_GREEN;
	xprintf("Set PB11 as an output, drive to 1 (GPIO2). Read back as %d\n", pinValue);
	XP_WHITE;
#else
	if (!consoleQuiet()) {
		XP_LT_GREEN;
		xprintf("Negate inter-processor interrupt.\n");
		XP_WHITE;
	}
#endif

	// Set PB11 back to an input - the idle state between messages.
	hx_drv_gpio_set_input(GPIO2);

#ifdef BIDIRECTIONAL_INTERRUPT
	// Not used at present - see interprocessor_interrupt_init() and BIDIRECTIONAL_INTERRUPT.
	// The next commands prepare PB11 to be an interrupt input
	hx_drv_gpio_clr_int_status(GPIO2);
	hx_drv_gpio_set_int_enable(GPIO2, 1);	// 1 means enable interrupt
#endif // BIDIRECTIONAL_INTERRUPT
}

#else
/**
 * Interrupt callback for interprocessor interrupt pin (interrupt from MKL63BA).
 *
 * It sends an event to the ifTask queue
 *
 * On the WW130/Seeed Vision AI V2 combination, the interrupt pin is PA0.
 * PA0 is connected to the SW2 (FTDI) switch on the WWIF100 breakout board.
 * You can press the SW2 button for a short time. If you press it for a long time, the MKL62BA will enter DFU mode.
 *
 * On the WW500, the interrupt pin is PB11.
 * PB11 is connected to the SW2 (FTDI) switch on the WWIF100 breakout board. (P18 on the MKL62BA).
 * (on the WW500.A00 this is a wire link).
 * You can press the SW2 button for a short time. If you press it for a long time, the MKL62BA will enter DFU mode.
 */
static void interprocessor_interrupt_cb(uint8_t group, uint8_t aIndex) {
    uint8_t value;
    APP_MSG_T send_msg;
	BaseType_t xHigherPriorityTaskWoken;

    hx_drv_gpio_get_in_value(AON_GPIO0, &value);

    XP_YELLOW
    dbg_printf(DBG_LESS_INFO, "\nMKL62BA interrupt Rx. ");
    XP_WHITE;

    send_msg.msg_data = value;
    send_msg.msg_event = APP_MSG_IFTASK_I2CCOMM_PA0_INT_IN;
    dbg_printf(DBG_LESS_INFO, "Send to ifTask 0x%x\r\n", send_msg.msg_event);


	xQueueSendFromISR( xIfTaskQueue, &send_msg, &xHigherPriorityTaskWoken );
	if( xHigherPriorityTaskWoken )  {
    	taskYIELD();
    }

	hx_drv_gpio_clr_int_status(AON_GPIO0);
}

/**
 * Initialises PA0 pin to cause an interrupt.
 *
 * This registers a callback to interprocessor_interrupt_cb() which in turn sends an event to the comm_task loop,
 * which in turn sends a message to main_task
 *
 * This version is based on earlier WW130 work.
 *
 * TODO move to pinmux_init()?
 *
 */
static void interprocessor_interrupt_init(void) {
	uint8_t gpio_value;

	// PA0 can either be an output to the WW130 - driven as 0 - or an input.
	// When PA0 is an input then it can be enabled as an interrupt. This allows the WW130 to interrupt this board
	// by driving PA0 low. That is - the same PA0 signal can be used by either side to interrupt the other.

	// Initialise PA0 as an input. Expect a pull-up to take it high.
	// This device can then set PA0 to an output at logic 0 to change the state of the pin.
    hx_drv_gpio_set_input(AON_GPIO0);
    // Looks like we must use SCU_PA0_PINMUX_AON_GPIO0_2 (I/O) rather than SCU_PA0_PINMUX_AON_GPIO0_0 Input only).
    hx_drv_scu_set_PA0_pinmux(SCU_PA0_PINMUX_AON_GPIO0_2, 1);

	// Set PA0 PULL_UP
    SCU_PAD_PULL_LIST_T pad_pull_cfg;
    hx_drv_scu_get_all_pull_cfg(&pad_pull_cfg);
	pad_pull_cfg.pa0.pull_en = SCU_PAD_PULL_EN;
	pad_pull_cfg.pa0.pull_sel = SCU_PAD_PULL_UP;
    hx_drv_scu_set_all_pull_cfg(&pad_pull_cfg);

	hx_drv_gpio_get_in_value(AON_GPIO0, &gpio_value);

	// The next commands prepare PA0 to be an interrupt input
	hx_drv_gpio_clr_int_status(AON_GPIO0);
	hx_drv_gpio_cb_register(AON_GPIO0, interprocessor_interrupt_cb);	// define ISR
	hx_drv_gpio_set_int_type(AON_GPIO0, GPIO_IRQ_TRIG_TYPE_EDGE_FALLING);	// only when PA0 goes low
	//hx_drv_gpio_set_int_type(AON_GPIO0, GPIO_IRQ_TRIG_TYPE_EDGE_BOTH);	// When PA0 goes low, then when it goes high
	hx_drv_gpio_set_int_enable(AON_GPIO0, 1);	// 1 means enable interrupt

	xprintf("Initialised PA0 (AON_GPIO0) as input. Read %d\n", gpio_value);
}

/**
 * Switches PA0 from an interrupt input to an active low output.
 *
 * This will interrupt the MKL62BA. The pin needs to be taken high again
 * by interprocessor_interrupt_negate() after a suitable delay.
 */
static void interprocessor_interrupt_assert(void) {
	uint8_t pinValue;

	// disable the interrupt, so we don't interrupt ourself
	hx_drv_gpio_set_int_enable(AON_GPIO0, 0);	// 0 means disable interrupt

	// Sets PA0 as an output and drive low, then delay, then high, then set as an input
    hx_drv_gpio_set_output(AON_GPIO0, GPIO_OUT_LOW);

    // for testing:
	hx_drv_gpio_get_in_value(AON_GPIO0, &pinValue);
	XP_LT_GREEN;
	xprintf("Set PA0 as an output, driven to 0 (AON_GPIO0). Read back as %d\n", pinValue);
	XP_WHITE;
}

/**
 * Switches PA0 from an output to an interrupt input.
 *
 * This is the second part of a process to interrupt the MKL62BA.
 * In the first part, interprocessor_interrupt_assert() took the pin low.
 */
static void interprocessor_interrupt_negate(void) {
	uint8_t pinValue;

	hx_drv_gpio_set_out_value(AON_GPIO0, GPIO_OUT_HIGH);

	// This for testing:
	hx_drv_gpio_get_in_value(AON_GPIO0, &pinValue);

	XP_LT_GREEN;
	xprintf("Set PA0 as an output, drive to 1 (AON_GPIO0). Read back as %d\n", pinValue);
	XP_WHITE;

	// Now set PA0 as an input and prepare it to respond to interrupts from the WW130.
	hx_drv_gpio_set_input(AON_GPIO0);

	// The next commands prepare PA0 to be an interrupt input
	hx_drv_gpio_clr_int_status(AON_GPIO0);
	hx_drv_gpio_set_int_enable(AON_GPIO0, 1);	// 1 means enable interrupt
}

/**
 * Releases PA0 at the end of a message: drives it high, then back to an interrupt input.
 *
 * ISR-safe (no console output), as i2csTxDoneEvent() calls it.
 *
 * @param now - the tick count now, from xTaskGetTickCountFromISR() or xTaskGetTickCount()
 */
static void interprocessor_interrupt_release(TickType_t now) {
	hx_drv_gpio_set_out_value(AON_GPIO0, GPIO_OUT_HIGH);
	hx_drv_gpio_set_input(AON_GPIO0);
	hx_drv_gpio_clr_int_status(AON_GPIO0);
	hx_drv_gpio_set_int_enable(AON_GPIO0, 1);	// 1 means enable interrupt

	ipIntReleaseTick = now;
	ipIntReleaseValid = true;
}
#endif	// ww500

/**
 * Sets up /IP_INT, pulled up and high. Call early in app_main(), before anything slow: until then the pin is in
 * its reset state, which the BLE processor may read as a message waiting.
 */
void ifTask_ipIntInit(void) {
	interprocessor_interrupt_init();
}


#ifdef TEST_INT_PULSE

/**
 * FreeRTOS timer to release interprocessor interrupt pin
 *
 * We could just set the pin high at this point, but by sending an event to the queue
 * we can keep a more consistent track of events.
 */
static void onInterruptTimerExpired(xTimerHandle pxTimer) {
    APP_MSG_T send_msg;

    send_msg.msg_data = 0;
    send_msg.msg_event = APP_MSG_IFTASK_I2CCOMM_PA0_TIMER;

	if(xQueueSend( xIfTaskQueue , (void *) &send_msg , __QueueSendTicksToWait) == pdTRUE) {
	    dbg_printf(DBG_LESS_INFO, "Sent to iftask 0x%x\r\n", send_msg.msg_event);
	}
	else {
		dbg_printf(DBG_LESS_INFO, "Sent to iftask 0x%x fail\r\n", send_msg.msg_event);
	}
}

#endif //  TEST_INT_PULSE


/*********************************** Other Local Function Definitions ************************************************/

/**
 * Initialises our I2C slave module
 *
 * Sets up our slave address and callback functions.
 *
 */
static uint16_t app_i2ccomm_init(void) {
    iic_id = USE_DW_IIC_SLV_0;
    int16_t ret;

    clear_read_buf_header();

    ret = hx_lib_i2ccomm_init(iic_id, gI2CCOMM_cfg);
    if (ret) {
    	xprintf("ERROR: hx_lib_i2ccomm_init() returns %d\n", ret);
    	return ret;
    }

    ret = hx_lib_i2ccomm_start(iic_id, (unsigned char *)gRead_buf, WW130_MAX_RBUF_SIZE);

    if (ret) {
    	xprintf("ERROR: hx_lib_i2ccomm_start() returns %d\n", ret);
    	return ret;
    }

    // I think we need to enable reads here:
    ret = hx_lib_i2ccomm_enable_read(iic_id, (unsigned char *) gRead_buf, WW130_MAX_RBUF_SIZE);
    if (ret) {
    	xprintf("ERROR: hx_lib_i2ccomm_enable_read() returns %d\n", ret);
    }
	return ret;
}

/**
 * Clears I2C header bytes.
 * (sets 4 header bytes to 0xff) - why? and why not 0?
 *
 * ALSO: Unsure if hx_CleanDCache_by_Addr() is usedful.
 *
 * Called in preparation for receiving a command from the I2C master
 */
static void clear_read_buf_header(void) {

	// TODO - why? it trashes anything in the gRead_buf
	return;
    memset((void *)gRead_buf, 0xff, 4);

    // This is a wrapper around SCB_CleanDCache_by_Addr() - ensures that any data in the D-cache is committed to RAM
    hx_CleanDCache_by_Addr((void *) gRead_buf, I2CCOMM_MAX_RBUF_SIZE);
}

/**
 * Missing Master timer has expired.
 *
 *
 */
static void missingMasterExpired(xTimerHandle pxTimer) {
    APP_MSG_T send_msg;

    send_msg.msg_data = 0;
    send_msg.msg_event = APP_MSG_IFTASK_I2CCOMM_MM_TIMER;

	if(xQueueSend( xIfTaskQueue , (void *) &send_msg , __QueueSendTicksToWait) == pdTRUE) {
	    dbg_printf(DBG_LESS_INFO, "Sent to iftask 0x%x\r\n", send_msg.msg_event);
	}
	else {
		dbg_printf(DBG_LESS_INFO, "Sent to iftask 0x%x fail\r\n", send_msg.msg_event);
	}
}

/*************************************** Exported Function Definitions *****************************/

/**
 * Called by app_main() to create this task and anything that it needs.
 *
 * The app_main() code will call vTaskStartScheduler() to begin FreeRTOS scheduler
 *
 * // I have changed APP_WAKE_REASON_E to uint8_t to resolve "error: unknown type name 'APP_WAKE_REASON_E'"
 *
 */
TaskHandle_t ifTask_createTask(int8_t priority, uint8_t wakeReason) {

    woken = (APP_WAKE_REASON_E) wakeReason;

	if (priority < 0){
		priority = 0;
	}

	xIfTaskQueue = xQueueCreate( IFTASK_QUEUE_LEN, sizeof(APP_MSG_T) );

	if(xIfTaskQueue == 0) {
        xprintf("xIfTaskQueue creation failed!.\r\n");
		configASSERT(0);	// TODO add debug messages?
	}

#ifdef TEST_INT_PULSE
	// Timer for pulsing interprocessor interrupt pin to MKL62BA - test only
    // Create a timer that turns off the PA0 interrupt pulse
    timerInterruptPulse = xTimerCreate(
    		"timerInterprocessorInt", 					/* name */
			pdMS_TO_TICKS(INTERRUPTPULSEWIDTH), 	/* period/time */
			pdFALSE, 						/* NO auto reload */
			(void*)0, 						/* timer ID */
			onInterruptTimerExpired); 			/* callback */

    if (timerInterruptPulse == NULL) {
    	dbg_printf(DBG_LESS_INFO, "Failed to create timerInterruptPulse");
		configASSERT(0);	// TODO add debug messages?
    }
#endif	// TEST_INT_PULSE

    // Create a timer that deals with the master failing to read I2C data
    timerHndlMissingMaster = xTimerCreate(
    		"timerMM", 					/* name */
			pdMS_TO_TICKS(MISSINGMASTERTIME), 	/* period/time */
			pdFALSE, 						/* NO auto reload */
			(void*)1, 						/* timer ID */
			missingMasterExpired); 			/* callback */

    if (timerHndlMissingMaster == NULL) {
    	dbg_printf(DBG_LESS_INFO, "Failed to create timerHndlMissingMaster");
		configASSERT(0);	// TODO add debug messages?
    }

	// Semaphore to ensure only one CLI response goes to the WW130 at once
	xI2CTxSemaphore = xSemaphoreCreateBinary();
	if(xI2CTxSemaphore == NULL) {
		xprintf("Failed to create xI2CTxSemaphore\n");
		configASSERT(0);	// TODO add debug messages?
	}

	// Now must release the I2C semaphore
	xSemaphoreGive(xI2CTxSemaphore);

	// Is this the place for the xip_manager_preinit() code?

	if (xTaskCreate(vIfTask, (const char *)"IFTask",
			configMINIMAL_STACK_SIZE * 3,
			NULL, priority,
			&ifTask_task_id) != pdPASS)  {
        xprintf("vIfTask creation failed!.\r\n");
		configASSERT(0);	// TODO add debug messages?
	}

	return ifTask_task_id;
}


/**
 * Returns the internal state as a number
 */
uint16_t ifTask_getState(void) {
	return if_task_state;
}

/**
 * Returns the internal state as a string
 */
const char * ifTask_getStateString(void) {
	return * &ifTaskStateString[if_task_state];
}

/**
 * Returns true if the BLE processor did not read the first message after this boot and has not contacted us since.
 * While true, nothing is sent to it.
 */
bool ifTask_isBleUnresponsive(void) {
	return bleUnresponsive;
}

/**
 * Clears the "BLE processor unresponsive" flag, so that messages are sent to it again (the 'ble clear' CLI command).
 * If it still does not answer, each message waits MISSINGMASTERTIME, and the flag is not set again until the next boot.
 * Self test bit 14 is left set: only a 'selftest' reply clears it (#246).
 */
void ifTask_clearBleUnresponsive(void) {
	bleUnresponsive = false;
}

/**
 * Adds one time to a download timing stat
 *
 * @param stat - the stat
 * @param ms - the time
 */
void ifTask_timeStatAdd(ifTask_timeStat_t * stat, uint32_t ms) {
	stat->count++;
	stat->totalMs += ms;
	if (ms > stat->maxMs) {
		stat->maxMs = ms;
	}
}

/**
 * Clears the download timing. Called by the txfile command when it opens the file, before any binary packet.
 */
void ifTask_resetDownloadTiming(void) {
	memset(&dlAiTime, 0, sizeof(dlAiTime));
	memset(&dlBleTime, 0, sizeof(dlBleTime));
	dlBinaryInFlight = false;
	dlTxDoneValid = false;
}

/**
 * Copies the download timing, for the txfile command to print at the end of a download.
 *
 * Each binary packet is a cycle of two parts:
 * 	aiTime: from the BLE processor reading one packet (the TX done interrupt) to us pulsing /IP_INT for the next.
 * 		This processor's share: the CLI task's f_read(), the queue to this task, and its console output.
 * 	bleTime: from pulsing /IP_INT to the BLE processor reading the packet. Includes the I2C read itself (about 6 ms
 * 		for 256 bytes at 400 kHz) and the BLE processor's wait for its previous BLE send.
 *
 * @param aiTime - receives the AI share
 * @param bleTime - receives the BLE processor share
 */
void ifTask_getDownloadTiming(ifTask_timeStat_t * aiTime, ifTask_timeStat_t * bleTime) {
	*aiTime = dlAiTime;
	*bleTime = dlBleTime;
}


/**
 * Callback for when all tasks have started and done their initialisation
 *
 * - when the barrier mechanism determines all tasks have reached their for(;;) loop
 */
void ifTask_allTasksReady(void) {
	APP_MSG_T send_msg;

	if (wakeMessageQueued) {
		return;	// already sent as this task started (warm boot)
	}
	wakeMessageQueued = true;

	// Send back to MKL62BA - msg_data is the string
	send_msg.msg_data = 0;
	send_msg.msg_parameter = 0;
	send_msg.msg_event = APP_MSG_IFTASK_FREERTOS_INIT;

	if (xQueueSend(xIfTaskQueue, (void *)&send_msg, __QueueSendTicksToWait) != pdTRUE) {
		xprintf("send_msg=0x%x fail\r\n", send_msg.msg_event);
	}
}

/**
 * @brief Takes xI2CTxSemaphore, the permission to send a message to the BLE processor, and notes who took it.
 *
 * The note is for the stuck summary (checkStuck()). Added 2 Dec 2026.
 *
 * @param who    the taker, for the summary. Must be a string constant
 * @param waitMs the longest wait
 * @return true if taken, false on timeout
 */
bool ifTask_takeI2cTx(const char * who, uint32_t waitMs) {
	if (xSemaphoreTake(xI2CTxSemaphore, pdMS_TO_TICKS(waitMs)) != pdTRUE) {
		return false;
	}
	i2cTxTaker = who;
	i2cTxTakeTick = xTaskGetTickCount();
	return true;
}

/**
 * @brief Gives xI2CTxSemaphore back, and notes who gave it.
 *
 * Task context only.
 *
 * @param who the giver, for the summary. Must be a string constant
 */
void ifTask_giveI2cTx(const char * who) {
	i2cTxGiver = who;
	i2cTxGiveTick = xTaskGetTickCount();
	xSemaphoreGive(xI2CTxSemaphore);
}

/**
 * @brief Describes xI2CTxSemaphore: free or taken, and who last took and gave it, and when.
 *
 * @param buf    output, e.g. "taken. Last taken by CLI reply 40s ago, last given by IF task: message read 41s ago"
 * @param bufLen size of buf
 */
void ifTask_describeI2cTx(char * buf, size_t bufLen) {
	snprintf(buf, bufLen, "%s. Last taken by %s %us ago, last given by %s %us ago",
			(uxSemaphoreGetCount(xI2CTxSemaphore) > 0) ? "free" : "taken",
			i2cTxTaker, (unsigned) secondsSince(i2cTxTakeTick),
			i2cTxGiver, (unsigned) secondsSince(i2cTxGiveTick));
}

/**
 * @brief Fault simulation: the next end of a message to the BLE processor does not give xI2CTxSemaphore back.
 *
 * For 'simfault sem'. The next reply then waits I2C_TX_WAIT_MS (CLI-commands.c) and is sent anyway.
 */
void ifTask_simSkipGive(void) {
	simSkipGive = true;
}

/**
 * @brief Fault simulation: the next message from the BLE processor is treated as a CRC failure.
 *
 * For 'simfault crc'. The message is ignored and logged, and the BLE processor gets no reply.
 */
void ifTask_simCrcFail(void) {
	simCrcFail = true;
}
