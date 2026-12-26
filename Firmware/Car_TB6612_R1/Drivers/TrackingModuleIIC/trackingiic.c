#include "trackingiic.h"
#include "global.h"
uint16_t gTrackRawState12;
volatile bool gTrackSensorOnline;
#if TRACK_SENSOR_I2C_8CH
#define TRACK_SENSOR_ADDRESS_7BIT            (0x12U)
#define TRACK_SENSOR_DATA_REGISTER           (0x30U)
#define TRACK_SENSOR_READ_LENGTH             (1U)
#else
#define TRACK_SENSOR_ADDRESS_7BIT            (0x20U)
#define TRACK_SENSOR_DATA_REGISTER           (0x00U)
#define TRACK_SENSOR_READ_LENGTH             (2U)
#endif
#define TRACK_SENSOR_RAW_MASK                (0x0FFFU)
#define TRACK_SENSOR_I2C_TIMEOUT_LOOPS       (20000U)

// 与OLED共用I2C接口
#if (TRACK_SENSOR_MODEL == 1) && !defined(TRACK_SENSOR_I2C_INST) && defined(I2C_OLED_INST)
#define TRACK_SENSOR_I2C_INST                I2C_OLED_INST
#endif

#if (TRACK_SENSOR_MODEL == 1) && defined(TRACK_SENSOR_I2C_INST)
#define TRACK_SENSOR_I2C_READY               (1)
#else
#define TRACK_SENSOR_I2C_READY               (0)
#endif

#if TRACK_SENSOR_MODEL == 1
static bool trackSensorControllerHasError(void)
{
#if TRACK_SENSOR_I2C_READY
    const uint32_t interruptMask = DL_I2C_INTERRUPT_CONTROLLER_NACK |
                                   DL_I2C_INTERRUPT_CONTROLLER_ARBITRATION_LOST;

    return (((DL_I2C_getControllerStatus(TRACK_SENSOR_I2C_INST) &
              DL_I2C_CONTROLLER_STATUS_ERROR) != 0U) ||
            (DL_I2C_getRawInterruptStatus(TRACK_SENSOR_I2C_INST, interruptMask) != 0U));
#else
    return true;
#endif
}

static void trackSensorPrepareController(void)
{
#if TRACK_SENSOR_I2C_READY
    const uint32_t interruptMask = DL_I2C_INTERRUPT_CONTROLLER_NACK |
                                   DL_I2C_INTERRUPT_CONTROLLER_ARBITRATION_LOST;

    DL_I2C_resetControllerTransfer(TRACK_SENSOR_I2C_INST);
    DL_I2C_clearInterruptStatus(TRACK_SENSOR_I2C_INST, interruptMask);
    DL_I2C_flushControllerTXFIFO(TRACK_SENSOR_I2C_INST);

    while (!DL_I2C_isControllerRXFIFOEmpty(TRACK_SENSOR_I2C_INST)) {
        (void) DL_I2C_receiveControllerData(TRACK_SENSOR_I2C_INST);
    }
#endif
}

static void trackSensorRecoverController(void)
{
#if TRACK_SENSOR_I2C_READY
    /*
     * This bus is shared with the OLED and VL53L1X. A missing sensor leaves
     * MSPM0's controller ERROR status set, so toggle Controller mode once
     * before another device uses the bus.
     */
    DL_I2C_disableController(TRACK_SENSOR_I2C_INST);
    trackSensorPrepareController();
    DL_I2C_enableController(TRACK_SENSOR_I2C_INST);
#endif
}

static bool trackSensorWaitForIdle(void)
{
#if TRACK_SENSOR_I2C_READY
    uint32_t timeout = TRACK_SENSOR_I2C_TIMEOUT_LOOPS;

    while (timeout-- > 0U) {
        if ((DL_I2C_getControllerStatus(TRACK_SENSOR_I2C_INST) &
             DL_I2C_CONTROLLER_STATUS_IDLE) != 0U) {
            return true;
        }
        if (trackSensorControllerHasError()) {
            return false;
        }
    }
#endif

    return false;
}

static bool trackSensorWaitForRxData(void)
{
#if TRACK_SENSOR_I2C_READY
    uint32_t timeout = TRACK_SENSOR_I2C_TIMEOUT_LOOPS;

    while (timeout-- > 0U) {
        if (trackSensorControllerHasError()) {
            return false;
        }

        if (!DL_I2C_isControllerRXFIFOEmpty(TRACK_SENSOR_I2C_INST)) {
            return true;
        }
    }
#endif

    return false;
}

static bool trackSensorReadRegisterBytes(uint8_t registerAddress,
    uint8_t *buffer, uint32_t length)
{
#if TRACK_SENSOR_I2C_READY
    uint32_t index;

    if ((buffer == 0) || (length == 0U)) {
        return false;
    }

    if (!trackSensorWaitForIdle()) {
        trackSensorRecoverController();
        return false;
    }

    trackSensorPrepareController();
    DL_I2C_transmitControllerData(TRACK_SENSOR_I2C_INST, registerAddress);
    DL_I2C_startControllerTransfer(TRACK_SENSOR_I2C_INST, TRACK_SENSOR_ADDRESS_7BIT,
        DL_I2C_CONTROLLER_DIRECTION_TX, 1U);

    if (!trackSensorWaitForIdle()) {
        trackSensorRecoverController();
        return false;
    }

    trackSensorPrepareController();
    DL_I2C_startControllerTransfer(TRACK_SENSOR_I2C_INST, TRACK_SENSOR_ADDRESS_7BIT,
        DL_I2C_CONTROLLER_DIRECTION_RX, length);

    for (index = 0U; index < length; ++index) {
        if (!trackSensorWaitForRxData()) {
            trackSensorRecoverController();
            return false;
        }

        buffer[index] = DL_I2C_receiveControllerData(TRACK_SENSOR_I2C_INST);
    }

    if (!trackSensorWaitForIdle()) {
        trackSensorRecoverController();
        return false;
    }

    return true;
#else
    (void) registerAddress;
    (void) buffer;
    (void) length;
    return false;
#endif
}

#endif /* TRACK_SENSOR_MODEL == 1 */

#if (TRACK_SENSOR_MODEL == 0) && TRACK_GPIO_CONFIGURED
typedef struct {
    GPIO_Regs *port;
    uint32_t pin;
    uint32_t iomux;
} TrackGpioPin;

static const TrackGpioPin trackGpioPins[] = { TRACK_GPIO_PIN_MAP };
_Static_assert(sizeof(trackGpioPins) / sizeof(trackGpioPins[0]) == 8U,
               "TRACK_GPIO_PIN_MAP must contain exactly 8 pins.");
#endif

bool trackSensorIsConfigured(void)
{
#if TRACK_SENSOR_MODEL == 0
    return TRACK_GPIO_CONFIGURED != 0;
#else
    return TRACK_SENSOR_I2C_READY != 0;
#endif
}

bool trackSensorInit(void)
{
    gTrackRawState12 = 0U;

    gTrackSensorOnline = false;
#if (TRACK_SENSOR_MODEL == 0) && TRACK_GPIO_CONFIGURED
    for (uint32_t index = 0U; index < 8U; ++index) {
        DL_GPIO_disableOutput(trackGpioPins[index].port, trackGpioPins[index].pin);
        DL_GPIO_initDigitalInputFeatures(trackGpioPins[index].iomux,
            DL_GPIO_INVERSION_DISABLE, TRACK_GPIO_INPUT_RESISTOR,
            DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
    }
#endif
    return trackSensorIsConfigured();
}

bool trackSensorUpdate(void)
{
    uint16_t rawState = 0U;
    bool success = false;

#if TRACK_SENSOR_MODEL == 0
#if TRACK_GPIO_CONFIGURED
    /* 每端口只读取一次，随后从端口快照提取八个输入。 */
    uint32_t portA = DL_GPIO_readPins(GPIOA, 0xFFFFFFFFU);
    uint32_t portB = DL_GPIO_readPins(GPIOB, 0xFFFFFFFFU);
    for (uint32_t index = 0U; index < 8U; ++index) {
        uint32_t pins = trackGpioPins[index].port == GPIOA ? portA : portB;
        bool high = (pins & trackGpioPins[index].pin) != 0U;
        if (high == (TRACK_GPIO_BLACK_LEVEL != 0)) {
            rawState |= (uint16_t)(1U << (9U - index));
        }
    }
    success = true;
#endif
#else
    uint8_t registerData[2] = {0U, 0U};
    success = trackSensorReadRegisterBytes(TRACK_SENSOR_DATA_REGISTER,
        &registerData[0], TRACK_SENSOR_READ_LENGTH);
#if TRACK_SENSOR_I2C_8CH
    rawState = (uint16_t)registerData[0] << 2;
#else
    rawState = ((uint16_t)registerData[1] << 8) | registerData[0];
#endif
#endif

    gTrackSensorOnline = success;
    gTrackRawState12 = success ? (rawState & TRACK_SENSOR_RAW_MASK) : 0U;
    return success;
}
