#include "uart2.h"
#include <stddef.h>



#define ZDT_REG_X_ENABLE            (0x00E0U)
#define ZDT_REG_X_SPEED             (0x00E6U)
#define ZDT_REG_X_DIRECT_POSITION   (0x00F0U)
#define ZDT_REG_X_TRAPEZOID_POS     (0x00F6U)
#define ZDT_REG_X_QUICK_POS_PARAM   (0x00F1U)
#define ZDT_REG_X_QUICK_POS_MOVE    (0x00FCU)

#define ZDT_REG_EMM_ENABLE          (0x00F3U)
#define ZDT_REG_EMM_SPEED           (0x00F6U)
#define ZDT_REG_EMM_POSITION        (0x00FDU)
#define ZDT_REG_EMM_QUICK_POS_PARAM (0x00F1U)
#define ZDT_REG_EMM_QUICK_POS_MOVE  (0x00FCU)

#define ZDT_REG_STOP                (0x00FEU)
#define ZDT_REG_SYNC_START          (0x00FFU)

volatile uint8_t gUart2RxBuffer[UART2_ZDT_RX_BUFFER_SIZE];
volatile uint16_t gUart2RxCount = 0U;
volatile bool gUart2RxOverflow = false;
volatile bool gUart2TxDone = false;

static uint16_t uart2_PackBytes(uint8_t high, uint8_t low)
{
    return (uint16_t)(((uint16_t)high << 8) | (uint16_t)low);
}

static uint16_t uart2_HighWord(uint32_t value)
{
    return (uint16_t)(value >> 16);
}

static uint16_t uart2_LowWord(uint32_t value)
{
    return (uint16_t)(value & 0xFFFFU);
}

static uint16_t uart2_AppendCRC(uint8_t *frame, uint16_t lengthWithoutCrc)
{
    uint16_t crc = uart2_ModbusCRC16(frame, lengthWithoutCrc);

    frame[lengthWithoutCrc] = (uint8_t)(crc & 0x00FFU);
    frame[lengthWithoutCrc + 1U] = (uint8_t)(crc >> 8);

    return (uint16_t)(lengthWithoutCrc + 2U);
}

void uart2_Init(void)
{
    uart2_ClearRxBuffer();
    NVIC_ClearPendingIRQ(UART2_ZDT_INST_INT_IRQN);
    NVIC_EnableIRQ(UART2_ZDT_INST_INT_IRQN);
}

void uart2_ClearRxBuffer(void)
{
    uint32_t interruptState = __get_PRIMASK();

    __disable_irq();
    gUart2RxCount = 0U;
    gUart2RxOverflow = false;

    while (!DL_UART_Main_isRXFIFOEmpty(UART2_ZDT_INST)) {
        (void)DL_UART_Main_receiveData(UART2_ZDT_INST);
    }

    if (interruptState == 0U) {
        __enable_irq();
    }
}

uint16_t uart2_ReadRxBuffer(uint8_t *buffer, uint16_t maxLength)
{
    uint16_t count;
    uint32_t interruptState;

    if ((buffer == NULL) || (maxLength == 0U)) {
        return 0U;
    }

    interruptState = __get_PRIMASK();
    __disable_irq();

    count = gUart2RxCount;
    if (count > maxLength) {
        count = maxLength;
    }

    for (uint16_t i = 0U; i < count; i++) {
        buffer[i] = gUart2RxBuffer[i];
    }

    gUart2RxCount = 0U;
    gUart2RxOverflow = false;

    if (interruptState == 0U) {
        __enable_irq();
    }

    return count;
}

uint16_t uart2_ModbusCRC16(const uint8_t *data, uint16_t length)
{
    uint16_t crc = 0xFFFFU;

    if (data == NULL) {
        return 0U;
    }

    for (uint16_t i = 0U; i < length; i++) {
        crc ^= data[i];

        for (uint8_t bit = 0U; bit < 8U; bit++) {
            if ((crc & 0x0001U) != 0U) {
                crc = (uint16_t)((crc >> 1) ^ 0xA001U);
            } else {
                crc >>= 1;
            }
        }
    }

    return crc;
}

bool uart2_SendRaw(const uint8_t *data, uint16_t length)
{
    if ((data == NULL) || (length == 0U)) {
        return false;
    }

    /* H9.1 is PB25, which has no UART TX mux. Use the existing 1 ms
     * core-clock SysTick as a free-running timestamp. Keep IRQs enabled
     * between bytes and never change the time base. Foreground use only. */
    const uint32_t ticks = (CPUCLK_FREQ + 57600U) / 115200U;
    const uint32_t period = SysTick->LOAD + 1U;
    const uint32_t required = SysTick_CTRL_ENABLE_Msk | SysTick_CTRL_CLKSOURCE_Msk;
    gUart2TxDone = false;
    if ((SysTick->CTRL & required) != required || period <= 11U * ticks ||
        __get_IPSR() != 0U || __get_PRIMASK() != 0U) {
        return false;
    }
    for (uint16_t i = 0; i < length; ++i) {
        uint32_t frame = ((uint32_t)data[i] << 1) | 0x200U;
        __disable_irq();
        uint32_t start = SysTick->VAL;
        for (uint32_t deadline = ticks; deadline <= ticks * 10U; deadline += ticks) {
            if (frame & 1U) {
                DL_GPIO_setPins(H9_PORT, H9_TX_PIN);
            } else {
                DL_GPIO_clearPins(H9_PORT, H9_TX_PIN);
            }
            frame >>= 1;
            uint32_t elapsed;
            do {
                uint32_t now = SysTick->VAL;
                elapsed = start >= now ? start - now : start + period - now;
            } while (elapsed < deadline);
        }
        __enable_irq();
        __ISB();
    }
    gUart2TxDone = true;
    return true;
}

bool uart2_ModbusWriteSingleRegister(uint8_t addr, uint16_t reg,
    uint16_t value)
{
    uint8_t frame[8];

    frame[0] = addr;
    frame[1] = 0x06U;
    frame[2] = (uint8_t)(reg >> 8);
    frame[3] = (uint8_t)(reg & 0x00FFU);
    frame[4] = (uint8_t)(value >> 8);
    frame[5] = (uint8_t)(value & 0x00FFU);

    (void)uart2_AppendCRC(frame, 6U);

    return uart2_SendRaw(frame, sizeof(frame));
}

bool uart2_ModbusWriteMultipleRegisters(uint8_t addr, uint16_t startReg,
    const uint16_t *values, uint16_t count)
{
    uint8_t frame[UART2_ZDT_MAX_FRAME_LEN];
    uint16_t byteCount;
    uint16_t index;
    uint16_t length;

    if ((values == NULL) || (count == 0U) ||
        (count > UART2_ZDT_MAX_REGISTERS)) {
        return false;
    }

    byteCount = (uint16_t)(count * 2U);
    length = (uint16_t)(7U + byteCount + 2U);
    if (length > UART2_ZDT_MAX_FRAME_LEN) {
        return false;
    }

    frame[0] = addr;
    frame[1] = 0x10U;
    frame[2] = (uint8_t)(startReg >> 8);
    frame[3] = (uint8_t)(startReg & 0x00FFU);
    frame[4] = (uint8_t)(count >> 8);
    frame[5] = (uint8_t)(count & 0x00FFU);
    frame[6] = (uint8_t)byteCount;

    index = 7U;
    for (uint16_t i = 0U; i < count; i++) {
        frame[index++] = (uint8_t)(values[i] >> 8);
        frame[index++] = (uint8_t)(values[i] & 0x00FFU);
    }

    length = uart2_AppendCRC(frame, index);

    return uart2_SendRaw(frame, length);
}

bool uart2_ZDT_SetEnable(uint8_t addr, ZDT_FirmwareType firmware,
    bool enable, bool sync)
{
    uint16_t values[2];
    uint16_t reg = (firmware == ZDT_FIRMWARE_X) ?
        ZDT_REG_X_ENABLE : ZDT_REG_EMM_ENABLE;

    values[0] = uart2_PackBytes(0xABU, enable ? 1U : 0U);
    values[1] = uart2_PackBytes(sync ? 1U : 0U, 0U);

    return uart2_ModbusWriteMultipleRegisters(addr, reg, values, 2U);
}

bool uart2_ZDT_Stop(uint8_t addr, bool sync)
{
    return uart2_ModbusWriteSingleRegister(addr, ZDT_REG_STOP,
        uart2_PackBytes(0x98U, sync ? 1U : 0U));
}

bool uart2_ZDT_StartSynchronousMotion(uint8_t addr)
{
    return uart2_ModbusWriteSingleRegister(addr, ZDT_REG_SYNC_START, 0x6600U);
}

bool uart2_ZDT_EmmSpeed(uint8_t addr, ZDT_Direction dir, uint16_t speedRpm,
    uint8_t accelLevel, bool sync)
{
    uint16_t values[3];

    values[0] = uart2_PackBytes((uint8_t)dir, accelLevel);
    values[1] = speedRpm;
    values[2] = uart2_PackBytes(sync ? 1U : 0U, 0U);

    return uart2_ModbusWriteMultipleRegisters(addr, ZDT_REG_EMM_SPEED,
        values, 3U);
}

bool uart2_ZDT_EmmPosition(uint8_t addr, ZDT_Direction dir,
    uint16_t speedRpm, uint8_t accelLevel, uint32_t pulses,
    ZDT_MoveMode mode, bool sync)
{
    uint16_t values[5];

    values[0] = uart2_PackBytes((uint8_t)dir, accelLevel);
    values[1] = speedRpm;
    values[2] = uart2_HighWord(pulses);
    values[3] = uart2_LowWord(pulses);
    values[4] = uart2_PackBytes((uint8_t)mode, sync ? 1U : 0U);

    return uart2_ModbusWriteMultipleRegisters(addr, ZDT_REG_EMM_POSITION,
        values, 5U);
}

bool uart2_ZDT_EmmQuickPositionConfig(uint8_t addr, uint16_t speedRpm,
    uint8_t accelLevel, ZDT_MoveMode mode, bool sync)
{
    uint16_t values[3];

    values[0] = uart2_PackBytes(0U, accelLevel);
    values[1] = speedRpm;
    values[2] = uart2_PackBytes((uint8_t)mode, sync ? 1U : 0U);

    return uart2_ModbusWriteMultipleRegisters(addr,
        ZDT_REG_EMM_QUICK_POS_PARAM, values, 3U);
}

bool uart2_ZDT_EmmQuickPositionMove(uint8_t addr, int32_t pulses)
{
    uint16_t values[2];
    uint32_t raw = (uint32_t)pulses;

    values[0] = uart2_HighWord(raw);
    values[1] = uart2_LowWord(raw);

    return uart2_ModbusWriteMultipleRegisters(addr,
        ZDT_REG_EMM_QUICK_POS_MOVE, values, 2U);
}

bool uart2_ZDT_XSpeed(uint8_t addr, ZDT_Direction dir,
    uint16_t accelRpmPerSec, uint16_t speed0p1Rpm, bool sync)
{
    uint16_t values[4];

    values[0] = (uint16_t)dir;
    values[1] = accelRpmPerSec;
    values[2] = speed0p1Rpm;
    values[3] = uart2_PackBytes(sync ? 1U : 0U, 0U);

    return uart2_ModbusWriteMultipleRegisters(addr, ZDT_REG_X_SPEED,
        values, 4U);
}

bool uart2_ZDT_XSpeedLimitCurrent(uint8_t addr, ZDT_Direction dir,
    uint16_t accelRpmPerSec, uint16_t speed0p1Rpm, bool sync,
    uint16_t maxCurrentMa)
{
    uint16_t values[5];

    values[0] = (uint16_t)dir;
    values[1] = accelRpmPerSec;
    values[2] = speed0p1Rpm;
    values[3] = uart2_PackBytes(sync ? 1U : 0U, 0U);
    values[4] = maxCurrentMa;

    return uart2_ModbusWriteMultipleRegisters(addr, ZDT_REG_X_SPEED,
        values, 5U);
}

bool uart2_ZDT_XDirectPosition(uint8_t addr, ZDT_Direction dir,
    uint16_t speed0p1Rpm, uint32_t angle0p1Deg, ZDT_MoveMode mode,
    bool sync)
{
    uint16_t values[5];

    values[0] = (uint16_t)dir;
    values[1] = speed0p1Rpm;
    values[2] = uart2_LowWord(angle0p1Deg);
    values[3] = uart2_HighWord(angle0p1Deg);
    values[4] = uart2_PackBytes((uint8_t)mode, sync ? 1U : 0U);

    return uart2_ModbusWriteMultipleRegisters(addr,
        ZDT_REG_X_DIRECT_POSITION, values, 5U);
}

bool uart2_ZDT_XDirectPositionLimitCurrent(uint8_t addr, ZDT_Direction dir,
    uint16_t speed0p1Rpm, uint32_t angle0p1Deg, ZDT_MoveMode mode,
    bool sync, uint16_t maxCurrentMa)
{
    uint16_t values[6];

    values[0] = (uint16_t)dir;
    values[1] = speed0p1Rpm;
    values[2] = uart2_LowWord(angle0p1Deg);
    values[3] = uart2_HighWord(angle0p1Deg);
    values[4] = uart2_PackBytes((uint8_t)mode, sync ? 1U : 0U);
    values[5] = maxCurrentMa;

    return uart2_ModbusWriteMultipleRegisters(addr,
        ZDT_REG_X_DIRECT_POSITION, values, 6U);
}

bool uart2_ZDT_XTrapezoidPosition(uint8_t addr, ZDT_Direction dir,
    uint16_t accelRpmPerSec, uint16_t decelRpmPerSec,
    uint16_t maxSpeed0p1Rpm, uint32_t angle0p1Deg, ZDT_MoveMode mode,
    bool sync)
{
    uint16_t values[7];

    values[0] = (uint16_t)dir;
    values[1] = accelRpmPerSec;
    values[2] = decelRpmPerSec;
    values[3] = maxSpeed0p1Rpm;
    values[4] = uart2_LowWord(angle0p1Deg);
    values[5] = uart2_HighWord(angle0p1Deg);
    values[6] = uart2_PackBytes((uint8_t)mode, sync ? 1U : 0U);

    return uart2_ModbusWriteMultipleRegisters(addr,
        ZDT_REG_X_TRAPEZOID_POS, values, 7U);
}

bool uart2_ZDT_XTrapezoidPositionLimitCurrent(uint8_t addr,
    ZDT_Direction dir, uint16_t accelRpmPerSec, uint16_t decelRpmPerSec,
    uint16_t maxSpeed0p1Rpm, uint32_t angle0p1Deg, ZDT_MoveMode mode,
    bool sync, uint16_t maxCurrentMa)
{
    uint16_t values[8];

    values[0] = (uint16_t)dir;
    values[1] = accelRpmPerSec;
    values[2] = decelRpmPerSec;
    values[3] = maxSpeed0p1Rpm;
    values[4] = uart2_LowWord(angle0p1Deg);
    values[5] = uart2_HighWord(angle0p1Deg);
    values[6] = uart2_PackBytes((uint8_t)mode, sync ? 1U : 0U);
    values[7] = maxCurrentMa;

    return uart2_ModbusWriteMultipleRegisters(addr,
        ZDT_REG_X_TRAPEZOID_POS, values, 8U);
}

bool uart2_ZDT_XQuickPositionConfig(uint8_t addr, uint16_t accelRpmPerSec,
    uint16_t decelRpmPerSec, uint16_t maxSpeed0p1Rpm, ZDT_MoveMode mode,
    bool sync, uint16_t maxCurrentMa)
{
    uint16_t values[5];

    values[0] = accelRpmPerSec;
    values[1] = decelRpmPerSec;
    values[2] = maxSpeed0p1Rpm;
    values[3] = uart2_PackBytes((uint8_t)mode, sync ? 1U : 0U);
    values[4] = maxCurrentMa;

    return uart2_ModbusWriteMultipleRegisters(addr,
        ZDT_REG_X_QUICK_POS_PARAM, values, 5U);
}

bool uart2_ZDT_XQuickPositionMove(uint8_t addr, int32_t angle0p1Deg)
{
    uint16_t values[2];
    uint32_t raw = (uint32_t)angle0p1Deg;

    values[0] = uart2_LowWord(raw);
    values[1] = uart2_HighWord(raw);

    return uart2_ModbusWriteMultipleRegisters(addr,
        ZDT_REG_X_QUICK_POS_MOVE, values, 2U);
}

void UART2_ZDT_INST_IRQHandler(void)
{
    switch (DL_UART_Main_getPendingInterrupt(UART2_ZDT_INST)) {
        case DL_UART_MAIN_IIDX_RX:
            while (!DL_UART_Main_isRXFIFOEmpty(UART2_ZDT_INST)) {
                uint8_t data =
                    (uint8_t)DL_UART_Main_receiveData(UART2_ZDT_INST);

                if (gUart2RxCount < UART2_ZDT_RX_BUFFER_SIZE) {
                    gUart2RxBuffer[gUart2RxCount++] = data;
                } else {
                    gUart2RxOverflow = true;
                }
            }
            break;


        default:
            break;
    }
}
