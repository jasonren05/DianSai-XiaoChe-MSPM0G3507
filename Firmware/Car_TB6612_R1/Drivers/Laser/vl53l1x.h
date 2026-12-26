#ifndef VL53L1X_H_
#define VL53L1X_H_

#include <stdbool.h>
#include <stdint.h>
#include "ti_msp_dl_config.h"

/*
 * Select the I2C controller here.
 * Current wiring shares the OLED bus: SDA = PA16, SCL = PA17.
 */
#define VL53L1X_I2C_INST               I2C_OLED_INST

/*
 * The address below is the 7-bit form of the example's 0x52 address.
 */
#define VL53L1X_I2C_ADDRESS_7BIT       (0x29U)

/*
 * Ranging profile:
 *   LONG + 16x16 + 200 ms gives the highest practical range.
 * For a narrow pipe, try 8x8 if the full 27-degree FoV sees the pipe wall.
 */
#define VL53L1X_DISTANCE_MODE_SHORT    (1U)
#define VL53L1X_DISTANCE_MODE_LONG     (2U)
#define VL53L1X_DISTANCE_MODE          VL53L1X_DISTANCE_MODE_LONG
#define VL53L1X_ROI_WIDTH              (16U)
#define VL53L1X_ROI_HEIGHT             (16U)
#define VL53L1X_TIMING_BUDGET_MS       (200U)

typedef enum {
    VL53L1X_COMM_OK = 0,
    VL53L1X_COMM_NACK,
    VL53L1X_COMM_ARBITRATION_LOST,
    VL53L1X_COMM_CONTROLLER_ERROR,
    VL53L1X_COMM_TIMEOUT,
    VL53L1X_COMM_INVALID_PARAMETER,
    VL53L1X_COMM_BOOT_TIMEOUT,
    VL53L1X_COMM_BAD_MODEL_ID
} VL53L1X_CommStatus;

/* Latest sample. Range status 0 means valid; 255 means no valid status yet. */
extern volatile uint16_t gVL53L1XDistanceMm;
extern volatile uint8_t gVL53L1XRangeStatus;
extern volatile bool gVL53L1XOnline;
extern volatile VL53L1X_CommStatus gVL53L1XCommStatus;
extern volatile uint16_t gVL53L1XLastRegister;
extern volatile uint32_t gVL53L1XSampleCount;

/*
 * Initializes the sensor with the ranging profile above, then starts
 * continuous ranging.
 */
bool VL53L1X_Init(void);

/*
 * Non-blocking polling task. Call it repeatedly from the main loop.
 * Returns true only when a new sample has been stored in the globals above.
 */
bool VL53L1X_Task(void);

#endif
