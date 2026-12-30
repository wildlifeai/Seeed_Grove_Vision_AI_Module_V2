/*
 * fatfs_task.h
 *
 *  Created on: 19 Aug 2024
 *      Author: CGP
 *
 *      https://github.com/FreeRTOS/FreeRTOS/blob/520fc225eb2dd5e21c951ca325e1c51eed3a5c13/FreeRTOS-Plus/Demo/Common/FreeRTOS_Plus_CLI_Demos/File-Related-CLI-commands.c
 *      https://github.com/FreeRTOS/FreeRTOS/blob/520fc225eb2dd5e21c951ca325e1c51eed3a5c13/FreeRTOS-Plus/Demo/Common/FreeRTOS_Plus_FAT_SL_Demos/CreateExampleFiles/File-system-demo.c
 *      https://github.com/FreeRTOS/Lab-Project-FreeRTOS-FAT
 *      https://www.freertos.org/Documentation/03-Libraries/05-FreeRTOS-labs/04-FreeRTOS-plus-FAT/file_related_cli_commands
 *
 */

#ifndef APP_WW_PROJECTS_WW500_MD_FATFS_TASK_H_
#define APP_WW_PROJECTS_WW500_MD_FATFS_TASK_H_

/********************************** Includes ******************************************/

#include <stdbool.h>
#include "ff.h"
#include "ww500_md.h"

/* FreeRTOS includes. */
#include "FreeRTOS.h"
#include "queue.h"
#include "directory_manager.h"
#include "cvapp.h"

#ifdef __cplusplus
extern "C" {
#endif


/**************************************** Global Defines  *************************************/

// default drive?
#define DRV ""

// fatfs_getSdUsedPercent() (the 'sdused' command) when the use of the card is not known: no card, mount failed,
// or f_getfree() failed. Matches 0xFF = unknown in the LoRaWAN health message
#define FATFS_SD_USED_UNKNOWN	255

// TODO Experimental: set a limit on the name of files
#define	FNAMELEN 16
// required length for a 128-bit UUID (including trailing '\0')
#define	UUIDLENGTH	37

#define DEPLOYMENT_ID_ZERO_UUID "00000000-0000-0000-0000-000000000000"

// Uncomment this to include the unzipping code
// See error report 12/01/26 in MANIFEST_info.md
//#define UNZIPMANIFEST

/**************************************** Type declarations  *************************************/

// Ranges of the operational parameters that have one (see fatfs_isValidOperationalParameter())
#define MD_SENSITIVITY_DEFAULT		1	// op 17: 1 = low
#define MD_SENSITIVITY_MIN			1	// op 17 range: 1 = low to 3 = high. There is no 'off': op 11 = 0 is the off switch
#define MD_SENSITIVITY_MAX			3
#define MD_BLOCK_THRESHOLD_DEFAULT	4	// op 33: the HM0360 register table's MD_BLOCK_NUM_TH
#define MD_BLOCK_THRESHOLD_MIN		1	// op 33 range, from the HM0360 MD application note 3.1
#define MD_BLOCK_THRESHOLD_MAX		255

// Operational parameters to get/set.
// Typically the values are saved to SD card before entering DPD
// OP_PARAMETER_NUM_ENTRIES is only used to establish the number of entries
// IMPORTANT: If this list is changed then it must be changed in the MKL62BA code also in aiProcessor.h
// IMPORTANT: ensure default values are set in vFatFsTask()

/*
 * This enum enumerates the index numbers of the Operational Parameters array, op_parameter[]
 *
 */
typedef enum {
	OP_PARAMETER_SEQUENCE_NUMBER,	// 0 Image file number. Used as part of the image file name. Increments when the file is written.
	OP_PARAMETER_NUM_NN_ANALYSES,	// 1 The number of times the neural network model has run.
	OP_PARAMETER_NUM_POSITIVE_NN_ANALYSES,	// 2 The number of times the neural network model detects the target.
	OP_PARAMETER_NUM_COLD_BOOTS,	// 3 The number of AI processor cold boots.
	OP_PARAMETER_NUM_WARM_BOOTS,	// 4 The number of AI processor warm boots.
	OP_PARAMETER_NUM_PICTURES,		// 5 The number of images to capture each time the processor receives a motion detect event or a time lapse event.
	OP_PARAMETER_PICTURE_INTERVAL,	// 6 The interval (in ms) between each of the above images. Limited to about 2000 for HM0360
	OP_PARAMETER_TIMELAPSE_INTERVAL,// 7 The interval (in s) between entering DPD and waking again to take the next timelapse image (0 inhibits)
	OP_PARAMETER_INTERVAL_BEFORE_DPD, // 8 The interval (in ms) between when all FreeRTOS task activity ceases and the AI processor entering DPD.
	OP_PARAMETER_LED_BRIGHTNESS_PERCENT,	// 9 Flash LED duty cycle (brightness) in percent (approximately, 0 means 'dim', not 'off')
	OP_PARAMETER_CAMERA_ENABLED,	// 10 0 = Camera and NN system disabled, 1 = Camera and NN system enabled
	OP_PARAMETER_MD_INTERVAL,		// 11 Interval (ms) between frames in motion detect mode (0 inhibits motion detection). HM0360 maximum about 1997
	OP_PARAMETER_FLASH_DURATION,	// 12 Duration (ms) that LED flash is on (RP camera only)
	OP_PARAMETER_FLASH_LED,			// 13 Flash LED bit mask: visible LED used = 1, infra-red LED used =2, none = 0
	OP_PARAMETER_MODEL_PROJECT,		// 14 Model project ID used for the NN model (0 disables NN)
	OP_PARAMETER_MODEL_VERSION,		// 15 Model version number used for the NN model
	OP_PARAMETER_MODEL_THRESHOLD,	// 16 Detection threshold: minimum % probability of class 1, the target (0-100)
	OP_PARAMETER_MD_SENSITIVITY,	// 17 Motion Detection Sensitivity: 1=low, 2=medium, 3=high (op 11 = 0 is the off switch)
	OP_PARAMETER_TEST_MODE_BITS,	// 18 To manage test configurations: bit or bits indicate a test function
	OP_PARAMETER_IMAGES_COUNT,		// 19 Count of images in the current image folder. Use this to decide to create a new image folder.
	OP_PARAMETER_IMAGES_FILE_INDEX,	// 20 Count of image folders
	OP_PARAMETER_MD_FLASH_LED,			// 21 LED used to illuminate motion-detection frames while asleep: 0 = none, 1 = visible, 2 = IR
	OP_PARAMETER_MD_FLASH_BRIGHTNESS_PERCENT,	// 22 Brightness of the motion-detection illumination (percent, 16 hardware levels)
	OP_PARAMETER_AE_DARK_THRESHOLD,		// 23 NO EFFECT at present: dark/bright is decided on the light level (AE_DECISION_GAIN_BASED, lightSensor.c). Kept for #204. Was: AE Mean (0-255) below this means dark
	OP_PARAMETER_FLASH_EVALUATE_INTERVAL,	// 24 Interval (minutes) between periodic flash-mode re-evaluations (AE light level or time-of-day window). 0 disables
	OP_PARAMETER_AE_FLASH_STATE,		// 25 Last AE flash decision (0/1). Runtime state, persisted so it survives DPD - not user-set
	OP_PARAMETER_SLOT_SWITCH,		// 26 Automatic light-based camera image switching: 0 = off (manual 'switchslot' only), 1 = automatic (see camera_switch.c)
	OP_PARAMETER_WB_RED_GAIN,		// 27 Software white-balance red gain, Q8.8 (256 = 1.0x, 0 = correction off). RP camera only - see img_correct.c
	OP_PARAMETER_WB_BLUE_GAIN,		// 28 Software white-balance blue gain, Q8.8 (256 = 1.0x, 0 = correction off). RP camera only - see img_correct.c
	OP_PARAMETER_CAM_AE_ENABLE,		// 29 RP camera auto-exposure: 0 = off (init-table exposure), 1 = on. See ae.c
	OP_PARAMETER_CAM_AE_TARGET,		// 30 RP camera auto-exposure target luma (0-250, default 110; 0 = ae.c's built-in AE_TARGET_DEFAULT 95). See ae.c
	OP_PARAMETER_CAM_WB_MODE,		// 31 RP camera white balance: 0 = off, 1 = auto (grey-world per frame), 2 = manual op27/op28. See img_correct.c
	OP_PARAMETER_LORAWAN_PING_MINUTES,	// 32 LoRaWAN ping period (0 disables LoRaWAN network join attempts).
	OP_PARAMETER_MD_BLOCK_THRESHOLD,	// 33 Motion detection wake threshold: more than this many MD cells (1-255) must show motion
	OP_PARAMETER_FLASH_MODE,			// 34 Capture flash mode: 0=off, 1=AE, 2=always-on, 3=time-of-day
	OP_PARAMETER_FLASH_TOD_START,		// 35 FLASH_MODE_TIME_OF_DAY: minutes after midnight UTC when the flash turns on
	OP_PARAMETER_FLASH_TOD_DURATION,	// 36 FLASH_MODE_TIME_OF_DAY: duration (minutes) the flash stays on, wraps past midnight
	OP_PARAMETER_CAM_AE_EXPOSURE,		// 37 RP camera AE state: last exposure (lines, 8-5000; 0 = none saved). Restored at sensor init. See ae.c
	OP_PARAMETER_CAM_AE_GAIN,			// 38 RP camera AE state: last analog gain code (0-960 = 1x-16x). Restored with op 37. See ae.c

	OP_PARAMETER_NUM_ENTRIES		// Not an Operational Parameters - serves to define the size of the op_parameter[] array
} OP_PARAMETERS_E;

/**
 * Defines bits which might be used in tests
 *
 * Set one or more bits to invoke the test.
 *
 * This allows tests to be turned on and off via the app, without needing re-compilation
 * on order to run the test. To get a sensible test, other operational parameters might need to be changed as well.
 */
typedef enum {
	TEST_BIT_TONE_MAPPING = (1 << 0),	// Select a new tone after each image. Set OP_PARAMETER_NUM_PICTURES to 4
	TEST_BIT_SAVE_BMP = (1 << 1),			// Alternate between JPG and BMP files. Set OP_PARAMETER_NUM_PICTURES to an even number
	TEST_BIT_FLASH_BRIGHTNESS = (1 << 2),	// increment LED flash with every picture. Set OP_PARAMETER_NUM_PICTURES to 7 and select OP_PARAMETER_FLASH_LED to 1 or 2
	TEST_BIT_SKIP_FILE_CREATION = (1 << 3),	// Don't save images to disk. Still streams MD and AE data to app.
											// Consider making OP_PARAMETER_NUM_PICTURES = a large number and OP_PARAMETER_PICTURE_INTERVAL = 1
} TEST_MODE_BITS_E;

/**
 *
Preliminary discussions between developers suggest that further operational parameters should be added,
to further control the operation of the WW500. These might include:

	OP_PARAMETER_NN_THRESHOLD		// NN output value (percentage) that determines of an image is saved to SD card
	OP_PARAMETER_IMAGE_RESOLUTION	// Value determines the size of image saved to SD card  (options t.b.d. e.g. 640x480, 1280x960)
	OP_PARAMETER_NN_INDEX			// Index of NN model to deploy (0 means no NN processing).
	OP_PARAMETER_NN_NUM_CHANNELS	// Number of channels used in the NN model (e.g. 3 for RGB)
	OP_PARAMETER_NN_X_RESOLUTION	// Camera image is scaled to this X resolution to provide to the NN
	OP_PARAMETER_NN_Y_RESOLUTION	// Camera image is scaled to this Y resolution to provide to the NN

 */

// The states for the fatfs_task
// APP_FATFS_STATE_NUMSTATES is only used to establish the number of states
typedef enum {
	APP_FATFS_STATE_UNINIT						=0x0000,
	APP_FATFS_STATE_IDLE						=0x0001,
	APP_FATFS_STATE_BUSY						=0x0002,
	APP_FATFS_STATE_NUMSTATES					=0x0003
} APP_FATFS_STATE_E;

// Supplementary structure when there are multiple buffers to write to a file
typedef struct {
	uint8_t *	buffer;		// Pointer to the buffer containing file contents
	uint32_t 	length;		// Number of bytes to write or read
} fileBufferInfo_t;

// Structure to use for file operations:
// Initially for reading and writing a file
typedef struct {
	char *		fileName;
	uint8_t *	buffer;		// Pointer to the buffer containing file contents
	uint32_t 	length;		// Number of bytes to write or read
	FRESULT 	res;		// Result code returned from fatFs
	bool		closeWhenDone;	// If true the file is closed when the operation completes
	bool		unmountWhenDone;	// If true the SD card is unmounted when the operation completed
	bool		deleteOnClose;	// If true the file is deleted after closing (used by CLOSE_FILE on error)
	QueueHandle_t senderQueue;	// FreeRTOS queue that will get the response
} fileOperation_t;

/**************************************** Global routine declarations  *************************************/

TaskHandle_t fatfs_createTask(int8_t priority, APP_WAKE_REASON_E wakeReason);

uint16_t fatfs_getState(void);

bool fatfs_mounted(void);

// Start-up: block until the settings are known (fast-start record or card), or until the card is ready
void fatfs_waitForSettings(void);
void fatfs_waitForSdReady(void);
bool fatfs_isSdReady(void);

// % of the SD card used (0-100), or FATFS_SD_USED_UNKNOWN. Blocks. Not from the FatFS task
uint8_t fatfs_getSdUsedPercent(void);

const char * fatfs_getStateString(void);

// Get one of the Operational Parameters
uint16_t fatfs_getOperationalParameter(OP_PARAMETERS_E parameter);

// Set one of the operational parameters
void fatfs_setOperationalParameter(OP_PARAMETERS_E parameter, int16_t value);

// True if value is allowed for this parameter (only some parameters have a restricted range)
bool fatfs_isValidOperationalParameter(OP_PARAMETERS_E parameter, uint16_t value);

uint16_t fatfs_getImageSequenceNumber(void);

// Increment one of the Operational Parameters
void fatfs_incrementOperationalParameter(OP_PARAMETERS_E parameter);

// Get deployment ID UUID string (from the 'I ' line in CONFIG.TXT / fatfs_setDeploymentId().
// Note: the OP20-OP27 chunk scheme described in older documents was never implemented;
// those indexes are ordinary Operational Parameters)
void fatfs_getDeploymentId(char *deployment_id_buffer, size_t buffer_size);

// Set deployment ID UUID string (persisted to CONFIG.TXT on next save_configuration())
void fatfs_setDeploymentId(const char *uuid_string);

// Load labels from SD card text file
int8_t fatfs_load_labels(const char *path, char labels[][MAX_LABEL_LEN], uint8_t *label_count, uint8_t max_labels, uint8_t max_label_len);

void fatfs_printCwd(void);

// Recursive directory create
FRESULT fatfs_mkdir_recursive(const char *path);

#ifdef UNZIPMANIFEST
// Unzip Manifest.zip (method 0 STORE only - no compression)
int fatfs_unzip_manifest(void);
#endif // UNZIPMANIFEST

#ifdef __cplusplus
}
#endif

#endif /* APP_WW_PROJECTS_WW500_MD_FATFS_TASK_H_ */
