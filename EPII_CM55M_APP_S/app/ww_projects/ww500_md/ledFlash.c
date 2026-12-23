/*
 * ledFlash.c
 *
 *  Created on: 14 Aug 2025
 *      Author: charl
 */



/********************************** Includes ******************************************/

#include <stdbool.h>

// FreeRTOS includes
#include "FreeRTOS.h"
#include "timers.h"

#include "app_msg.h"
#include "xprintf.h"
#include "printf_x.h"	// Print colours

#include "fatfs_task.h"
#include "ledFlash.h"
#include "lightSensor.h"
#include "pca9574.h"
#include "exif_utc.h"	// exif_utc_get_time() for FLASH_MODE_TIME_OF_DAY

#include "hx_drv_rtc.h"

/*************************************** Defines **************************************/

#define LF_NUMCHANNELS 	8

// There are 1440 minutes in a day
#define MINUTES_PER_DAY (24 * 60)

// Defines for bits on the  PCA9574
#define LF_BRSEL0		(1 << 0)
#define LF_BRSEL1		(1 << 1)
#define LF_BRSEL2		(1 << 2)
#define LF_BRSEL3		(1 << 3)
#define LF_VISENABLE 	(1 << 4)
#define LF_IRENABLE		(1 << 5)
#define LF_RFU			(1 << 6)
#define LF_FLENABLE		(1 << 7)


/*************************************** Local Function Declarations ******************/

#ifdef TIMER_TURNS_OFF_FLASH
static void FlashOffTimerCallback(TimerHandle_t xTimer);
#endif // TIMER_TURNS_OFF_FLASH

static void evaluateTimeOfDay(void);
static FlashLeds_t captureLeds(uint16_t ledInUse);

/*************************************** External variables *******************************************/

// These are the handles for the input queues of the two tasks. So we can send them messages
extern QueueHandle_t xImageTaskQueue;

/*************************************** Local variables ******************************/

// What determines how to figure out if the LED shoud flash
static FlashLedMode_t flashMode = FLASH_MODE_OFF;

static bool ledFlashInitialised = false;

// The flash should be operating as determined by OpParam settings, AE values and time of day
static bool flashActive = false;

// Need to maintain a copy of bits sent to the control/status chip, so we can change individual bits
static uint8_t controlBits = 0;

#ifdef TIMER_TURNS_OFF_FLASH
static TimerHandle_t flashOffTimer;
#endif // TIMER_TURNS_OFF_FLASH

/*************************************** Local Function Definitions *******************/

#ifdef TIMER_TURNS_OFF_FLASH


/**
 * Timer has asked us to turn off the flash LED.
 * Since this has come from the timer we must use the 'fromISR' function
 *
 * The message is delivered to the image_task queue and the result
 * is that the LED is turned off.
 *
 * TODO - probaby we can mamage the iamge_task state machine so it
 * turns off the flash LED based on state transitions. But for now....
 *
 */
static void FlashOffTimerCallback(TimerHandle_t xTimer) {
	//ledFlashDisable();

    APP_MSG_T timerOffMsg;
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;

    timerOffMsg.msg_event = APP_MSG_IMAGETASK_FLASH_OFF;
    timerOffMsg.msg_data = 0;
    timerOffMsg.msg_parameter = 0;

    xQueueSendFromISR(xImageTaskQueue, &timerOffMsg, &xHigherPriorityTaskWoken);

    if (xHigherPriorityTaskWoken)  {
        taskYIELD();
    }
}
#endif // TIMER_TURNS_OFF_FLASH

/**
 * The LEDs the capture flash may use in this build.
 *
 * The RP3 camera has an IR-cut filter (all our RP3 modules are the standard
 * version, not NoIR), so an IR flash adds nothing to an RP3 photo and only
 * uses the battery. In the RP3 build the IR LED is therefore removed from the
 * capture flash; a visible LED, if selected, still fires (#326). The HM0360
 * STROBE that lights motion-detection frames is separate and unchanged: it uses
 * OP_PARAMETER_MD_FLASH_LED, and the HM0360 does see IR.
 *
 * @param ledInUse the LEDs selected for the capture flash (OP_PARAMETER_FLASH_LED)
 * @return the LEDs the capture flash may actually use
 */
static FlashLeds_t captureLeds(uint16_t ledInUse) {
#if defined(USE_RP3)
	return (FlashLeds_t) (ledInUse & ~IR_LED);
#else
	return (FlashLeds_t) ledInUse;
#endif // USE_RP3
}

/********************************** Public Function Definitions ***********************/


/**
 * Enables the LED Flash system.
 *
 * Leaves with both LEDs deselected, brightness at minimum
 *
 * @return -true on success
 */
bool ledFlashInit(void) {
	HX_CIS_ERROR_E ret;

	flashMode = FLASH_MODE_OFF;
	flashActive = false;

	ret = pca9574_init(PCA9574_I2C_ADDRESS_0);

	if (ret != HX_CIS_NO_ERROR) {
		// Failure. Maybe no PCA9574
		ledFlashInitialised = false;
	    XP_LT_RED;
	    xprintf("Failed to initialise Flash LED\n");
	    XP_WHITE;
		return false;
	}

	ledFlashInitialised = true;

	// pca9574_init() has set all output bits to output, 0
	controlBits = 0;

	// Note that at this stage both the IR and visible LEDs are enabled.
	// The application should call ledFlashSelectLED() to change this.
	ledFlashSelectLED(0);	// de-select both LEDs

#ifdef TIMER_TURNS_OFF_FLASH
    flashOffTimer = xTimerCreate("FlashOffTimer",
            pdMS_TO_TICKS(10),    // initial dummy period
            pdFALSE,                // one-shot timer
            NULL,                   // timer ID (optional)
			FlashOffTimerCallback);
#endif // TIMER_TURNS_OFF_FLASH

	return true;
}

/**
 * Selects the LED brightness
 *
 * Takes the brightness percentage and approximates a value to write to the MOSFETs.
 * This is rough! Might need to revise this e.g. with a switch(brightness) statement
 *
 * Use operational_parameter[OP_PARAMETER_FLASH_LED] to inhibit flash
 *
 * @param brightness - a  value that determines brightness - percentage.
 */
void ledFlashBrightness(uint8_t brightness) {
	uint8_t brBits;

	if (!ledFlashInitialised) {
		return;
	}

	// Convert to a value between 0-15 - approximate!
	brBits = (brightness * 15 / 100);

	if (brBits > 15) {
		brBits = 15;
	}

	// brightness is a value between 0-15 and these should map onto the 4 LS bits of the PCA9574
	// which control the feedback resistors for the PSUs

	controlBits &= ~0x0f;	// clear the 4 LS bits
	controlBits |= brBits;	// sets the 4 LS bits

	// The control bits are only written to hardware by ledFlashEnable() and ledFlashDisable()

	XP_LT_RED;
    xprintf("DEBUG: ledFlashBrightness(%d%%) [brbits = 0x%01x]\n", brightness, brBits);
    XP_WHITE;
}

/**
 * Selects the LED(s) to use
 *
 * In some hardware implementations there is only one LED - this is VISLED
 *
 * This is the place at which we can enable or disable the LED based on the
 * flashMode and other conditions.
 *
 * @param led - a bit mask, one for each LED
 */
void ledFlashSelectLED(FlashLeds_t led) {

	if (!ledFlashInitialised) {
		return;
	}

	if (led & VIS_LED) {
		// Active low, so clear this bit to select the LED
		controlBits &= ~LF_VISENABLE;
	}
	else {
		controlBits |= LF_VISENABLE;
	}

	if (led & IR_LED) {
		// Active low, so clear this bit to select the LED
		controlBits &= ~LF_IRENABLE;
	}
	else {
		controlBits |= LF_IRENABLE;
	}

	// Don't write controlBits except in ledFlashEnable() and ledFlashDisable()
	XP_LT_RED;
	xprintf("DEBUG: ledFlashSelectLED(%d)\n", led);
	XP_WHITE;
}

/**
 * Turns on the Flash LED
 *
 * ledFlashEnable() and ledFlashDisable() are the only functions
 * that writecontrolBits to the hardware.
 *
 * This is not (normally) used if the HM0360 is the main camera.
 *
 * The LED will be turned off when the Frame Ready message arrives.
 * At present the LED will also be turned off later by a timer,
 * but this is redundant. Left in at present as a precaution.
 * Also turned off explicitly before entering DPD, again as a precaution.
 *
 * NOTE: this turns on the FLASHEN bit but does NOT affect the HM0360 whose STROBE pin might also flash the LED.
 */
void ledFlashEnable(void) {

	if (!ledFlashInitialised) {
		return;
	}

	XP_LT_RED;
	xprintf("DEBUG: ledFlashEnable()\n");

	controlBits |= LF_FLENABLE;
	// Now send these bits to the PCA9574
	pca9574_write(PCA9574_I2C_ADDRESS_0, PCA9574_REG_OUT, controlBits);

    XP_WHITE;

#ifdef TIMER_TURNS_OFF_FLASH
    uint16_t duration = fatfs_getOperationalParameter(OP_PARAMETER_FLASH_DURATION);
	// Start a timer that delays for the defined interval.
    if (flashOffTimer != NULL) {
        // Change the period and start the timer
    	// The callback is FlashOffTimerCallback() which calls ledFlashDisable
        xTimerChangePeriod(flashOffTimer, pdMS_TO_TICKS(duration), 0);
    }
#endif // TIMER_TURNS_OFF_FLASH
}

/**
 * Turns off the Flash LED
 *
 * ledFlashEnable() and ledFlashDisable() are the only functions
 * that writecontrolBits to the hardware.
 *
 * NOTE: this turns off the FLASHEN bit but does NOT stop the HM0360 from flashing the LED
 */
void ledFlashDisable(void) {

	if (!ledFlashInitialised) {
		return;
	}

	XP_LT_RED;
	xprintf("DEBUG: ledFlashDisable()\n");

	controlBits &= ~LF_FLENABLE;
	// Now send these bits to the PCA9574
	pca9574_write(PCA9574_I2C_ADDRESS_0, PCA9574_REG_OUT, controlBits);

    XP_WHITE;
}

/**
 * Turns on the Flash LED if conditions are right
 *
 * This calls ledFlashEnable() or ledFlashDisable() which are the only functions
 * that write controlBits to the hardware.
 */
void ledFlashActivate(void) {

	if (!ledFlashInitialised) {
		return;
	}

	// No LED left for the capture (the IR LED alone, in the RP3 build): stay off
	if (flashActive && (captureLeds(fatfs_getOperationalParameter(OP_PARAMETER_FLASH_LED)) != 0)) {
		ledFlashEnable();
	}
	else {
		ledFlashDisable();
	}
}

/**
 * Returns whether the LED flash should be in use
 *
 * @return 0 if flash is inactive. Otherwise return  1 (visible) or 2 (IR)
 */
uint8_t ledFlashIsActive(void) {
	if (flashActive) {
		return fatfs_getOperationalParameter(OP_PARAMETER_FLASH_LED);
	}
	else {
		return 0;
	}
}

/**
 * The LEDs that actually light the next capture.
 *
 * As ledFlashIsActive(), but without the IR LED in the RP3 build (see
 * captureLeds()). Use it to describe a capture: the EXIF flash field and the
 * white-balance correction. ledFlashIsActive() still decides whether the
 * motion-detection STROBE is armed, which this does not change.
 *
 * @return 0 if the capture flash is off. Otherwise 1 (visible), 2 (IR) or 3 (both)
 */
uint8_t ledFlashCaptureLed(void) {
	if (flashActive) {
		return (uint8_t) captureLeds(fatfs_getOperationalParameter(OP_PARAMETER_FLASH_LED));
	}
	else {
		return 0;
	}
}

/**
 * Sets flashMode and flashActive from operational parameter values.
 *
 * Call when the Operational Parameters have been loaded from SD card (also
 * called at every wake - see setupLEDFlash(), image_task.c).
 *
 * See _Documentation/AE_Light_Sensor_Roadmap.md and
 * _Documentation/development reports/2026-08-24_light_sensor_review/flash_led_modes_proposal.md
 *
 * @param ledInUse which LED colour(s) to use when the flash is active - 0 = none, 1 = visible, 2 = IR (OP_PARAMETER_FLASH_LED)
 * @param flashModeParam capture flash mode - maps directly onto FlashLedMode_t (OP_PARAMETER_FLASH_MODE)
 */
void ledFlashSetFlashModeFromOpParam(uint16_t ledInUse, uint16_t flashModeParam) {

	ledFlashSelectLED(captureLeds(ledInUse));	// not the IR LED in the RP3 build
	flashMode = (FlashLedMode_t) flashModeParam;

	switch (flashMode) {
	case FLASH_MODE_OFF:
		flashActive = false;
		break;

	case FLASH_MODE_ALWAYS_ON:
		flashActive = true;
		break;

	case FLASH_MODE_TIME_OF_DAY:
		evaluateTimeOfDay();
		break;

	case FLASH_MODE_AE:
	default:
		// Restore the last AE light decision. It is persisted as an Operational
		// Parameter because RAM is lost in DPD, and the first capture after a
		// motion-detect wake happens before any fresh AE reading exists.
		flashActive = lightSensor_isDark();
		break;
	}

	// debug
	XP_CYAN xprintf("[LS] In ledFlashSetFlashModeFromOpParam with %d Mode %d\n",
			ledInUse, flashMode); XP_WHITE
}

/**
 * Sets flashActive from the current UTC time and OP_PARAMETER_FLASH_TOD_START/
 * OP_PARAMETER_FLASH_TOD_DURATION - a single wrap-around window, deliberately
 * no sunrise/sunset or seasonal adjustment (the flash does not need to switch
 * at precise times). A GPS-based sunrise/sunset refinement was discussed
 * separately and deferred:
 * https://chatgpt.com/share/6a97cda3-32f0-83ec-ad6f-bee5b1845321
 */
static void evaluateTimeOfDay(void) {
	rtc_time now;
	uint16_t minutesAfterMidnight;
	uint16_t start;
	uint16_t duration;

	if (exif_utc_get_time(&now) != RTC_NO_ERROR) {
		return;	// no fresh time available - leave flashActive as it was
	}

	minutesAfterMidnight = (uint16_t)((now.tm_hour * 60) + now.tm_min);
	start    = (uint16_t) fatfs_getOperationalParameter(OP_PARAMETER_FLASH_TOD_START);
	duration = (uint16_t) fatfs_getOperationalParameter(OP_PARAMETER_FLASH_TOD_DURATION);

	flashActive = ((minutesAfterMidnight - start + MINUTES_PER_DAY) % MINUTES_PER_DAY) < duration;
}

void ledFlash_reevaluateTimeOfDay(void) {
	if (flashMode == FLASH_MODE_TIME_OF_DAY) {
		evaluateTimeOfDay();
	}
}



// Setter for flashMode
void ledFlashSetFlashMode(FlashLedMode_t mode) {
	flashMode = mode;
}

// Getter for flashMode
FlashLedMode_t  ledFlashGetFlashMode(void) {
	return flashMode;
}

/**
 * Setter for flashActive - records the light sensor's dark/bright decision.
 *
 * Deliberately does NOT drive the flash hardware: called from image_task.c
 * right after a light check, at which point nothing needs the LED physically
 * lit (the capture that triggered the check has already finished). The next
 * real capture, and image_sleepNow()'s MD-illumination STROBE arming, both
 * read flashActive (via ledFlashIsActive()/ledFlashActivate()) themselves at
 * the point they actually need it.
 *
 * @param active - true if the light sensor decided the scene is dark
 */
void ledFlash_setActive(bool active) {
	flashActive = active;
}
