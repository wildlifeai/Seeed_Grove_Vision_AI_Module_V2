/*
 * camera_switch.h
 *
 * Dual-image camera switching support.
 *
 * The WW500 uses two firmware images built from the same source:
 *   - HM0360 image (USE_HM0360): mono, sees IR - used in the dark with the IR flash
 *   - RP3 image (USE_RP3, IMX708): colour, better quality - used in daylight
 *
 * Both images live in the two XIP flash slots (see xip_manager.c). Each image
 * labels its own slot at boot, so the 'slots' CLI command (and the app) can see
 * which variant is in each slot, and 'switchslot' boots the other one.
 *
 * Switching modes:
 *   - MANUAL (always available): the app user selects a camera and the app
 *     issues 'switchslot'.
 *   - AUTOMATIC (OP_PARAMETER_SLOT_SWITCH == 1): after each AE light check
 *     (HM0360 AE registers, sampled around captures and every
 *     OP_PARAMETER_FLASH_EVALUATE_INTERVAL minutes) the hysteresis-filtered
 *     dark/bright decision (OP_PARAMETER_AE_FLASH_STATE) is compared with the
 *     running variant; when they disagree - and the other slot is labelled
 *     with the wanted variant - cameraSwitch_autoSwitchCheck() switches the
 *     boot slot and schedules a reset at the next sleep. A switch needs two
 *     light checks in a row to agree (lightSensor_decisionConfirmed()), so a
 *     single odd reading, such as a torch during set-up, cannot cost two
 *     reboots.
 *
 * See _Documentation/camera-field-tuning-roadmap.md and
 * _Documentation/AE_Light_Sensor_Roadmap.md
 */

#ifndef CAMERA_SWITCH_H_
#define CAMERA_SWITCH_H_

/*********************************************** Includes ****************************************************/

#include <stdint.h>
#include <stdbool.h>

/*********************************************** Global Defines **********************************************/


/*********************************************** Global Types ************************************************/


/*********************************************** Global Variables ********************************************/


/*********************************************** Global Function Declarations *********************************/

/**
 * @brief The camera variant this firmware was built as.
 *
 * @return XIP_SLOT_VARIANT_x for this build.
 */
uint8_t cameraSwitch_thisVariant(void);

/**
 * @brief Human-readable name for a variant value. Never returns NULL.
 *
 * @param variant XIP_SLOT_VARIANT_x value.
 * @return Human-readable name for the variant.
 */
const char * cameraSwitch_variantName(uint8_t variant);

/**
 * @brief Record this image's variant against the currently active slot.
 *
 * Cheap when already recorded (no flash write). Call once per wake cycle.
 */
void cameraSwitch_labelBootSlot(void);

/**
 * @brief Can automatic switching actually happen on this device?
 *
 * True only when op26 == 1, this build is a switching variant, and the other
 * slot is labelled with the opposite variant. A single-image device, or one
 * whose other slot has never booted, returns false, so it neither samples the
 * light nor arms the periodic light-check wake for switching's sake
 * (issues #165 and #184).
 *
 * The slot label is read from flash once per wake and cached; op26 is read
 * live, so a 'setop 26' takes effect at once.
 *
 * @return true if a light decision can lead to a camera switch.
 */
bool cameraSwitch_isPossible(void);

/**
 * @brief Start the light decision (op25) from the camera that is running.
 *
 * When switching can happen and op25 disagrees with the running image (DARK
 * on the colour image, BRIGHT on the night image), set op25 to the running
 * image's own value. Without this, a stale op25 (the reset's 0 while on the
 * night image, or the value left before a manual 'switchslot') counts as the
 * first of the two agreeing readings, and one reading switches the camera
 * (bench, WILD-RKDD, 18 Dec 2026). Call at cold boot and after 'setop' writes
 * op25 or op26.
 *
 * @return true if op25 was changed.
 */
bool cameraSwitch_alignDecisionToImage(void);

/**
 * @brief Automatic switching check - call after each AE light-level decision.
 *
 * When OP_PARAMETER_SLOT_SWITCH == 1 and the light wants the other camera
 * variant, switches the boot slot and schedules a reset at the next sleep.
 *
 * @return true if a switch was scheduled.
 */
bool cameraSwitch_autoSwitchCheck(void);

#endif /* CAMERA_SWITCH_H_ */
