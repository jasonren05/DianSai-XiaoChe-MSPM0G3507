/*
 * Minimal MSPM0 port based on STMicroelectronics' VL53L1X Ultra Lite Driver
 * (BSD 3-Clause licensed). The default register configuration below is from
 * STSW-IMG009 / X-CUBE-53L1A1.
 */

#include "vl53l1x.h"

#include "clock.h"
#include "ti_msp_dl_config.h"

#define VL53L1X_I2C_TIMEOUT_LOOPS                (100000U)
#define VL53L1X_I2C_RETRY_COUNT                  (3U)
#define VL53L1X_I2C_RECOVERY_DELAY_MS            (1U)
#define VL53L1X_BOOT_TIMEOUT_MS                  (100U)
#define VL53L1X_FIRST_SAMPLE_TIMEOUT_MS          (500U)
#define VL53L1X_POLL_PERIOD_MS                   (5U)
#define VL53L1X_REINIT_PERIOD_MS                 (1000U)

#define VL53L1X_REG_VHV_TIMEOUT                  (0x0008U)
#define VL53L1X_REG_GPIO_STATUS                  (0x0031U)
#define VL53L1X_REG_PHASECAL_TIMEOUT             (0x004BU)
#define VL53L1X_REG_TIMEOUT_A                    (0x005EU)
#define VL53L1X_REG_VCSEL_A                      (0x0060U)
#define VL53L1X_REG_TIMEOUT_B                    (0x0061U)
#define VL53L1X_REG_VCSEL_B                      (0x0063U)
#define VL53L1X_REG_VALID_PHASE_HIGH             (0x0069U)
#define VL53L1X_REG_WOI_SD0                      (0x0078U)
#define VL53L1X_REG_INITIAL_PHASE_SD0            (0x007AU)
#define VL53L1X_REG_ROI_CENTER                   (0x007FU)
#define VL53L1X_REG_ROI_SIZE                     (0x0080U)
#define VL53L1X_REG_INTERRUPT_CLEAR              (0x0086U)
#define VL53L1X_REG_MODE_START                   (0x0087U)
#define VL53L1X_REG_RANGE_STATUS                 (0x0089U)
#define VL53L1X_REG_DISTANCE_MM                  (0x0096U)
#define VL53L1X_REG_FIRMWARE_STATUS              (0x00E5U)
#define VL53L1X_REG_MODEL_ID                     (0x010FU)
#define VL53L1X_REG_OPTICAL_CENTER               (0x013EU)

#define VL53L1X_EXPECTED_MODEL_ID                (0xEACCU)

volatile uint16_t gVL53L1XDistanceMm = 0U;
volatile uint8_t gVL53L1XRangeStatus = 255U;
volatile bool gVL53L1XOnline = false;
volatile VL53L1X_CommStatus gVL53L1XCommStatus = VL53L1X_COMM_OK;
volatile uint16_t gVL53L1XLastRegister = 0U;
volatile uint32_t gVL53L1XSampleCount = 0U;

static unsigned long gVL53L1XLastPollMs = 0UL;
static unsigned long gVL53L1XLastInitAttemptMs = 0UL;

/* Register values 0x002D through 0x0087 from ST's Ultra Lite Driver. */
static const uint8_t gVL53L1XDefaultConfiguration[] = {
    0x00, 0x00, 0x00, 0x01, 0x02, 0x00, 0x02, 0x08,
    0x00, 0x08, 0x10, 0x01, 0x01, 0x00, 0x00, 0x00,
    0x00, 0xFF, 0x00, 0x0F, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x20, 0x0B, 0x00, 0x00, 0x02, 0x0A, 0x21,
    0x00, 0x00, 0x05, 0x00, 0x00, 0x00, 0x00, 0xC8,
    0x00, 0x00, 0x38, 0xFF, 0x01, 0x00, 0x08, 0x00,
    0x00, 0x01, 0xCC, 0x0F, 0x01, 0xF1, 0x0D, 0x01,
    0x68, 0x00, 0x80, 0x08, 0xB8, 0x00, 0x00, 0x00,
    0x00, 0x0F, 0x89, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x01, 0x0F, 0x0D, 0x0E, 0x0E, 0x00,
    0x00, 0x02, 0xC7, 0xFF, 0x9B, 0x00, 0x00, 0x00,
    0x01, 0x00, 0x00
};

static bool vl53ControllerHasError(void)
{
    const uint32_t errorMask = DL_I2C_INTERRUPT_CONTROLLER_NACK |
                               DL_I2C_INTERRUPT_CONTROLLER_ARBITRATION_LOST;

    return (((DL_I2C_getControllerStatus(VL53L1X_I2C_INST) &
              DL_I2C_CONTROLLER_STATUS_ERROR) != 0U) ||
            (DL_I2C_getRawInterruptStatus(VL53L1X_I2C_INST,
              errorMask) != 0U));
}

static void vl53RecordControllerError(void)
{
    const uint32_t rawStatus =
        DL_I2C_getRawInterruptStatus(VL53L1X_I2C_INST,
            DL_I2C_INTERRUPT_CONTROLLER_NACK |
            DL_I2C_INTERRUPT_CONTROLLER_ARBITRATION_LOST);
    const uint32_t controllerStatus =
        DL_I2C_getControllerStatus(VL53L1X_I2C_INST);

    if (((rawStatus & DL_I2C_INTERRUPT_CONTROLLER_NACK) != 0U) ||
        ((controllerStatus & (DL_I2C_CONTROLLER_STATUS_ADDR_ACK |
                              DL_I2C_CONTROLLER_STATUS_DATA_ACK)) != 0U)) {
        gVL53L1XCommStatus = VL53L1X_COMM_NACK;
    } else if ((rawStatus &
                DL_I2C_INTERRUPT_CONTROLLER_ARBITRATION_LOST) != 0U ||
               (controllerStatus &
                DL_I2C_CONTROLLER_STATUS_ARBITRATION_LOST) != 0U) {
        gVL53L1XCommStatus = VL53L1X_COMM_ARBITRATION_LOST;
    } else if ((controllerStatus &
                DL_I2C_CONTROLLER_STATUS_ERROR) != 0U) {
        gVL53L1XCommStatus = VL53L1X_COMM_CONTROLLER_ERROR;
    } else {
        gVL53L1XCommStatus = VL53L1X_COMM_TIMEOUT;
    }
}

static void vl53ControllerPrepare(void)
{
    const uint32_t clearMask = DL_I2C_INTERRUPT_CONTROLLER_NACK |
                               DL_I2C_INTERRUPT_CONTROLLER_ARBITRATION_LOST |
                               DL_I2C_INTERRUPT_CONTROLLER_TX_DONE;

    DL_I2C_clearInterruptStatus(VL53L1X_I2C_INST, clearMask);
    DL_I2C_flushControllerTXFIFO(VL53L1X_I2C_INST);

    while (!DL_I2C_isControllerRXFIFOEmpty(VL53L1X_I2C_INST)) {
        (void) DL_I2C_receiveControllerData(VL53L1X_I2C_INST);
    }
}

static void vl53ControllerRecover(void)
{
    /*
     * A NACK from another device on the shared OLED bus can leave MSPM0's
     * controller status in ERROR. Reset only the transfer state; the SysConfig
     * clock and PA16/PA17 pin configuration remain unchanged.
     */
    DL_I2C_disableController(VL53L1X_I2C_INST);
    DL_I2C_resetControllerTransfer(VL53L1X_I2C_INST);
    vl53ControllerPrepare();
    DL_I2C_enableController(VL53L1X_I2C_INST);
    (void) mspm0_delay_ms(VL53L1X_I2C_RECOVERY_DELAY_MS);
}

static bool vl53WaitForIdle(void)
{
    uint32_t timeout = VL53L1X_I2C_TIMEOUT_LOOPS;

    while (timeout-- > 0U) {
        if ((DL_I2C_getControllerStatus(VL53L1X_I2C_INST) &
             DL_I2C_CONTROLLER_STATUS_IDLE) != 0U) {
            return true;
        }
        if (vl53ControllerHasError()) {
            vl53RecordControllerError();
            return false;
        }
    }
    gVL53L1XCommStatus = VL53L1X_COMM_TIMEOUT;
    return false;
}

static bool vl53WaitForTxDone(void)
{
    uint32_t timeout = VL53L1X_I2C_TIMEOUT_LOOPS;

    while (timeout-- > 0U) {
        if (vl53ControllerHasError()) {
            vl53RecordControllerError();
            return false;
        }
        if (DL_I2C_getRawInterruptStatus(VL53L1X_I2C_INST,
                DL_I2C_INTERRUPT_CONTROLLER_TX_DONE) != 0U) {
            return true;
        }
    }
    gVL53L1XCommStatus = VL53L1X_COMM_TIMEOUT;
    return false;
}

static bool vl53WaitForRxData(void)
{
    uint32_t timeout = VL53L1X_I2C_TIMEOUT_LOOPS;

    while (timeout-- > 0U) {
        if (vl53ControllerHasError()) {
            vl53RecordControllerError();
            return false;
        }
        if (!DL_I2C_isControllerRXFIFOEmpty(VL53L1X_I2C_INST)) {
            return true;
        }
    }
    gVL53L1XCommStatus = VL53L1X_COMM_TIMEOUT;
    return false;
}

static bool vl53WriteBytesOnce(uint16_t registerAddress,
    const uint8_t *data, uint32_t length)
{
    uint8_t txData[6];
    uint32_t index;

    if (!vl53WaitForIdle()) {
        return false;
    }

    vl53ControllerPrepare();
    txData[0] = (uint8_t) (registerAddress >> 8);
    txData[1] = (uint8_t) registerAddress;
    for (index = 0U; index < length; ++index) {
        txData[index + 2U] = data[index];
    }

    DL_I2C_fillControllerTXFIFO(VL53L1X_I2C_INST, txData, length + 2U);
    DL_I2C_startControllerTransfer(VL53L1X_I2C_INST,
        VL53L1X_I2C_ADDRESS_7BIT, DL_I2C_CONTROLLER_DIRECTION_TX,
        length + 2U);

    if (!vl53WaitForTxDone() || !vl53WaitForIdle()) {
        return false;
    }
    gVL53L1XCommStatus = VL53L1X_COMM_OK;
    return true;
}

static bool vl53WriteBytes(uint16_t registerAddress,
    const uint8_t *data, uint32_t length)
{
    uint32_t attempt;

    gVL53L1XLastRegister = registerAddress;
    if ((data == 0) || (length == 0U) || (length > 4U)) {
        gVL53L1XCommStatus = VL53L1X_COMM_INVALID_PARAMETER;
        return false;
    }

    for (attempt = 0U; attempt < VL53L1X_I2C_RETRY_COUNT; ++attempt) {
        if (vl53WriteBytesOnce(registerAddress, data, length)) {
            return true;
        }
        vl53ControllerRecover();
    }
    return false;
}

static bool vl53ReadBytesOnce(uint16_t registerAddress,
    uint8_t *data, uint32_t length)
{
    uint8_t registerBytes[2];
    uint32_t index;

    if (!vl53WaitForIdle()) {
        return false;
    }

    vl53ControllerPrepare();
    registerBytes[0] = (uint8_t) (registerAddress >> 8);
    registerBytes[1] = (uint8_t) registerAddress;
    DL_I2C_fillControllerTXFIFO(VL53L1X_I2C_INST, registerBytes, 2U);
    DL_I2C_startControllerTransfer(VL53L1X_I2C_INST,
        VL53L1X_I2C_ADDRESS_7BIT, DL_I2C_CONTROLLER_DIRECTION_TX, 2U);

    if (!vl53WaitForTxDone() || !vl53WaitForIdle()) {
        return false;
    }

    vl53ControllerPrepare();
    DL_I2C_startControllerTransfer(VL53L1X_I2C_INST,
        VL53L1X_I2C_ADDRESS_7BIT, DL_I2C_CONTROLLER_DIRECTION_RX, length);

    for (index = 0U; index < length; ++index) {
        if (!vl53WaitForRxData()) {
            return false;
        }
        data[index] = DL_I2C_receiveControllerData(VL53L1X_I2C_INST);
    }

    if (!vl53WaitForIdle()) {
        return false;
    }
    gVL53L1XCommStatus = VL53L1X_COMM_OK;
    return true;
}

static bool vl53ReadBytes(uint16_t registerAddress,
    uint8_t *data, uint32_t length)
{
    uint32_t attempt;

    gVL53L1XLastRegister = registerAddress;
    if ((data == 0) || (length == 0U)) {
        gVL53L1XCommStatus = VL53L1X_COMM_INVALID_PARAMETER;
        return false;
    }

    for (attempt = 0U; attempt < VL53L1X_I2C_RETRY_COUNT; ++attempt) {
        if (vl53ReadBytesOnce(registerAddress, data, length)) {
            return true;
        }
        vl53ControllerRecover();
    }
    return false;
}

static bool vl53WriteByte(uint16_t registerAddress, uint8_t value)
{
    return vl53WriteBytes(registerAddress, &value, 1U);
}

static bool vl53WriteWord(uint16_t registerAddress, uint16_t value)
{
    uint8_t bytes[2];

    bytes[0] = (uint8_t) (value >> 8);
    bytes[1] = (uint8_t) value;
    return vl53WriteBytes(registerAddress, bytes, 2U);
}

static bool vl53ReadByte(uint16_t registerAddress, uint8_t *value)
{
    return vl53ReadBytes(registerAddress, value, 1U);
}

static bool vl53ReadWord(uint16_t registerAddress, uint16_t *value)
{
    uint8_t bytes[2];

    if ((value == 0) || !vl53ReadBytes(registerAddress, bytes, 2U)) {
        return false;
    }
    *value = ((uint16_t) bytes[0] << 8) | bytes[1];
    return true;
}

static bool vl53DataReady(bool *ready)
{
    uint8_t gpioStatus;

    if ((ready == 0) || !vl53ReadByte(VL53L1X_REG_GPIO_STATUS,
            &gpioStatus)) {
        return false;
    }

    /* Default configuration selects an active-high "new sample" signal. */
    *ready = ((gpioStatus & 0x01U) != 0U);
    return true;
}

static bool vl53WaitForDataReady(uint32_t timeoutMs)
{
    unsigned long startMs;
    unsigned long nowMs;
    bool ready = false;

    (void) mspm0_get_clock_ms(&startMs);
    do {
        if (!vl53DataReady(&ready)) {
            return false;
        }
        if (ready) {
            return true;
        }
        (void) mspm0_delay_ms(2UL);
        (void) mspm0_get_clock_ms(&nowMs);
    } while ((nowMs - startMs) < timeoutMs);

    gVL53L1XCommStatus = VL53L1X_COMM_TIMEOUT;
    return false;
}

static bool vl53LoadDefaultConfiguration(void)
{
    uint32_t index;

    for (index = 0U;
         index < (uint32_t) sizeof(gVL53L1XDefaultConfiguration);
         ++index) {
        if (!vl53WriteByte((uint16_t) (0x002DU + index),
                gVL53L1XDefaultConfiguration[index])) {
            return false;
        }
    }
    return true;
}

static bool vl53SensorInit(void)
{
    if (!vl53LoadDefaultConfiguration() ||
        !vl53WriteByte(VL53L1X_REG_MODE_START, 0x40U) ||
        !vl53WaitForDataReady(VL53L1X_FIRST_SAMPLE_TIMEOUT_MS) ||
        !vl53WriteByte(VL53L1X_REG_INTERRUPT_CLEAR, 0x01U) ||
        !vl53WriteByte(VL53L1X_REG_MODE_START, 0x00U) ||
        !vl53WriteByte(VL53L1X_REG_VHV_TIMEOUT, 0x09U) ||
        !vl53WriteByte(0x000BU, 0x00U)) {
        return false;
    }
    return true;
}

static bool vl53SetConfiguredDistanceMode(void)
{
#if VL53L1X_DISTANCE_MODE == VL53L1X_DISTANCE_MODE_SHORT
    return vl53WriteByte(VL53L1X_REG_PHASECAL_TIMEOUT, 0x14U) &&
           vl53WriteByte(VL53L1X_REG_VCSEL_A, 0x07U) &&
           vl53WriteByte(VL53L1X_REG_VCSEL_B, 0x05U) &&
           vl53WriteByte(VL53L1X_REG_VALID_PHASE_HIGH, 0x38U) &&
           vl53WriteWord(VL53L1X_REG_WOI_SD0, 0x0705U) &&
           vl53WriteWord(VL53L1X_REG_INITIAL_PHASE_SD0, 0x0606U);
#elif VL53L1X_DISTANCE_MODE == VL53L1X_DISTANCE_MODE_LONG
    return vl53WriteByte(VL53L1X_REG_PHASECAL_TIMEOUT, 0x0AU) &&
           vl53WriteByte(VL53L1X_REG_VCSEL_A, 0x0FU) &&
           vl53WriteByte(VL53L1X_REG_VCSEL_B, 0x0DU) &&
           vl53WriteByte(VL53L1X_REG_VALID_PHASE_HIGH, 0xB8U) &&
           vl53WriteWord(VL53L1X_REG_WOI_SD0, 0x0F0DU) &&
           vl53WriteWord(VL53L1X_REG_INITIAL_PHASE_SD0, 0x0E0EU);
#else
#error "VL53L1X_DISTANCE_MODE must be SHORT or LONG"
#endif
}

static bool vl53SetConfiguredTimingBudget(void)
{
    uint16_t timeoutA;
    uint16_t timeoutB;

#if VL53L1X_DISTANCE_MODE == VL53L1X_DISTANCE_MODE_SHORT
    switch (VL53L1X_TIMING_BUDGET_MS) {
    case 15U:  timeoutA = 0x001DU; timeoutB = 0x0027U; break;
    case 20U:  timeoutA = 0x0051U; timeoutB = 0x006EU; break;
    case 33U:  timeoutA = 0x00D6U; timeoutB = 0x006EU; break;
    case 50U:  timeoutA = 0x01AEU; timeoutB = 0x01E8U; break;
    case 100U: timeoutA = 0x02E1U; timeoutB = 0x0388U; break;
    case 200U: timeoutA = 0x03E1U; timeoutB = 0x0496U; break;
    case 500U: timeoutA = 0x0591U; timeoutB = 0x05C1U; break;
    default: return false;
    }
#else
    switch (VL53L1X_TIMING_BUDGET_MS) {
    case 20U:  timeoutA = 0x001EU; timeoutB = 0x0022U; break;
    case 33U:  timeoutA = 0x0060U; timeoutB = 0x006EU; break;
    case 50U:  timeoutA = 0x00ADU; timeoutB = 0x00C6U; break;
    case 100U: timeoutA = 0x01CCU; timeoutB = 0x01EAU; break;
    case 200U: timeoutA = 0x02D9U; timeoutB = 0x02F8U; break;
    case 500U: timeoutA = 0x048FU; timeoutB = 0x04A4U; break;
    default: return false;
    }
#endif

    return vl53WriteWord(VL53L1X_REG_TIMEOUT_A, timeoutA) &&
           vl53WriteWord(VL53L1X_REG_TIMEOUT_B, timeoutB);
}

static bool vl53SetCenteredMinimumROI(void)
{
    uint8_t opticalCenter;
    const uint8_t roiSize =
        (uint8_t) (((VL53L1X_ROI_HEIGHT - 1U) << 4) |
                   (VL53L1X_ROI_WIDTH - 1U));

    /*
     * Preserve the factory optical center from register 0x013E, then request
     * the minimum legal 4x4 SPAD ROI through registers 0x007F and 0x0080.
     */
    return vl53ReadByte(VL53L1X_REG_OPTICAL_CENTER, &opticalCenter) &&
           vl53WriteByte(VL53L1X_REG_ROI_CENTER, opticalCenter) &&
           vl53WriteByte(VL53L1X_REG_ROI_SIZE, roiSize);
}

static uint8_t vl53DecodeRangeStatus(uint8_t rawStatus)
{
    switch (rawStatus & 0x1FU) {
    case 9U:  return 0U;
    case 6U:  return 1U;
    case 4U:  return 2U;
    case 8U:  return 3U;
    case 5U:  return 4U;
    case 3U:  return 5U;
    case 19U: return 6U;
    case 7U:  return 7U;
    case 12U: return 9U;
    case 18U: return 10U;
    case 22U: return 11U;
    case 23U: return 12U;
    case 13U: return 13U;
    default:  return 255U;
    }
}

static const char *vl53CommStatusText(void)
{
    switch (gVL53L1XCommStatus) {
    case VL53L1X_COMM_OK:                 return "OK";
    case VL53L1X_COMM_NACK:               return "NACK";
    case VL53L1X_COMM_ARBITRATION_LOST:   return "ARB";
    case VL53L1X_COMM_CONTROLLER_ERROR:   return "CTRL";
    case VL53L1X_COMM_TIMEOUT:            return "TIME";
    case VL53L1X_COMM_INVALID_PARAMETER:  return "PAR";
    case VL53L1X_COMM_BOOT_TIMEOUT:       return "BOOT";
    case VL53L1X_COMM_BAD_MODEL_ID:       return "ID";
    default:                              return "UNKN";
    }
}

bool VL53L1X_Init(void)
{
    unsigned long startMs;
    unsigned long nowMs;
    uint8_t bootState = 0U;
    uint16_t modelId = 0U;

    (void) mspm0_get_clock_ms(&gVL53L1XLastInitAttemptMs);
    gVL53L1XOnline = false;
    gVL53L1XDistanceMm = 0U;
    gVL53L1XRangeStatus = 255U;
    gVL53L1XCommStatus = VL53L1X_COMM_OK;
    gVL53L1XLastRegister = VL53L1X_REG_FIRMWARE_STATUS;
    gVL53L1XSampleCount = 0U;

    (void) mspm0_get_clock_ms(&startMs);
    do {
        if (!vl53ReadByte(VL53L1X_REG_FIRMWARE_STATUS, &bootState)) {
            return false;
        }
        if ((bootState & 0x01U) != 0U) {
            break;
        }
        (void) mspm0_delay_ms(2UL);
        (void) mspm0_get_clock_ms(&nowMs);
    } while ((nowMs - startMs) < VL53L1X_BOOT_TIMEOUT_MS);

    if ((bootState & 0x01U) == 0U) {
        gVL53L1XCommStatus = VL53L1X_COMM_BOOT_TIMEOUT;
        return false;
    }
    if (!vl53ReadWord(VL53L1X_REG_MODEL_ID, &modelId)) {
        return false;
    }
    if (modelId != VL53L1X_EXPECTED_MODEL_ID) {
        gVL53L1XCommStatus = VL53L1X_COMM_BAD_MODEL_ID;
        return false;
    }
    if (!vl53SensorInit() ||
        !vl53SetConfiguredDistanceMode() ||
        !vl53SetConfiguredTimingBudget() ||
        !vl53SetCenteredMinimumROI() ||
        !vl53WriteByte(VL53L1X_REG_MODE_START, 0x40U)) {
        return false;
    }

    (void) mspm0_get_clock_ms(&gVL53L1XLastPollMs);
    gVL53L1XOnline = true;
    return true;
}

bool VL53L1X_Task(void)
{
    unsigned long nowMs;
    bool ready;
    uint8_t rawRangeStatus;
    uint16_t distanceMm;

    (void) mspm0_get_clock_ms(&nowMs);
    if (!gVL53L1XOnline) {
        if ((nowMs - gVL53L1XLastInitAttemptMs) >=
            VL53L1X_REINIT_PERIOD_MS) {
            (void) VL53L1X_Init();
        }
        return false;
    }

    if ((nowMs - gVL53L1XLastPollMs) < VL53L1X_POLL_PERIOD_MS) {
        return false;
    }
    gVL53L1XLastPollMs = nowMs;

    if (!vl53DataReady(&ready)) {
        gVL53L1XOnline = false;
        return false;
    }
    if (!ready) {
        return false;
    }

    if (!vl53ReadByte(VL53L1X_REG_RANGE_STATUS, &rawRangeStatus) ||
        !vl53ReadWord(VL53L1X_REG_DISTANCE_MM, &distanceMm) ||
        !vl53WriteByte(VL53L1X_REG_INTERRUPT_CLEAR, 0x01U)) {
        gVL53L1XOnline = false;
        return false;
    }

    gVL53L1XRangeStatus = vl53DecodeRangeStatus(rawRangeStatus);
    gVL53L1XDistanceMm = distanceMm;
    ++gVL53L1XSampleCount;
    return true;
}
