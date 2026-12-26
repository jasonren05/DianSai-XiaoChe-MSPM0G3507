#ifndef UART2_H
#define UART2_H

#include "ti_msp_dl_config.h"
#include <stdbool.h>
#include <stdint.h>

#define UART2_ZDT_DEFAULT_ADDR          (1U)
#define UART2_ZDT_BROADCAST_ADDR        (0U)
#define UART2_ZDT_MAX_REGISTERS         (8U)
#define UART2_ZDT_MAX_FRAME_LEN         (32U)
#define UART2_ZDT_RX_BUFFER_SIZE        (64U)

#if defined(UART_2_INST)
#define UART2_ZDT_INST                  UART_2_INST
#define UART2_ZDT_INST_INT_IRQN         UART_2_INST_INT_IRQN
#define UART2_ZDT_INST_IRQHandler       UART_2_INST_IRQHandler
#elif defined(MSPMotor_INST)
#define UART2_ZDT_INST                  MSPMotor_INST
#define UART2_ZDT_INST_INT_IRQN         MSPMotor_INST_INT_IRQN
#define UART2_ZDT_INST_IRQHandler       MSPMotor_INST_IRQHandler
#else
#error "UART2 ZDT driver needs UART_2_INST or MSPMotor_INST from SysConfig."
#endif

typedef enum {
    ZDT_DIR_CW = 0U,
    ZDT_DIR_CCW = 1U,
} ZDT_Direction;

typedef enum {
    ZDT_MOVE_REL_LAST_TARGET = 0U,
    ZDT_MOVE_ABSOLUTE_ZERO = 1U,
    ZDT_MOVE_REL_CURRENT_POS = 2U,
} ZDT_MoveMode;

typedef enum {
    ZDT_FIRMWARE_EMM = 0U,
    ZDT_FIRMWARE_X = 1U,
} ZDT_FirmwareType;

extern volatile uint8_t gUart2RxBuffer[UART2_ZDT_RX_BUFFER_SIZE];
extern volatile uint16_t gUart2RxCount;
extern volatile bool gUart2RxOverflow;
extern volatile bool gUart2TxDone;

void uart2_Init(void);
void uart2_ClearRxBuffer(void);
uint16_t uart2_ReadRxBuffer(uint8_t *buffer, uint16_t maxLength);

uint16_t uart2_ModbusCRC16(const uint8_t *data, uint16_t length);
bool uart2_SendRaw(const uint8_t *data, uint16_t length);
bool uart2_ModbusWriteSingleRegister(uint8_t addr, uint16_t reg,
    uint16_t value);
bool uart2_ModbusWriteMultipleRegisters(uint8_t addr, uint16_t startReg,
    const uint16_t *values, uint16_t count);

bool uart2_ZDT_SetEnable(uint8_t addr, ZDT_FirmwareType firmware,
    bool enable, bool sync);
bool uart2_ZDT_Stop(uint8_t addr, bool sync);
bool uart2_ZDT_StartSynchronousMotion(uint8_t addr);

bool uart2_ZDT_EmmSpeed(uint8_t addr, ZDT_Direction dir, uint16_t speedRpm,
    uint8_t accelLevel, bool sync);
bool uart2_ZDT_EmmPosition(uint8_t addr, ZDT_Direction dir,
    uint16_t speedRpm, uint8_t accelLevel, uint32_t pulses,
    ZDT_MoveMode mode, bool sync);
bool uart2_ZDT_EmmQuickPositionConfig(uint8_t addr, uint16_t speedRpm,
    uint8_t accelLevel, ZDT_MoveMode mode, bool sync);
bool uart2_ZDT_EmmQuickPositionMove(uint8_t addr, int32_t pulses);

bool uart2_ZDT_XSpeed(uint8_t addr, ZDT_Direction dir,
    uint16_t accelRpmPerSec, uint16_t speed0p1Rpm, bool sync);
bool uart2_ZDT_XSpeedLimitCurrent(uint8_t addr, ZDT_Direction dir,
    uint16_t accelRpmPerSec, uint16_t speed0p1Rpm, bool sync,
    uint16_t maxCurrentMa);
bool uart2_ZDT_XDirectPosition(uint8_t addr, ZDT_Direction dir,
    uint16_t speed0p1Rpm, uint32_t angle0p1Deg, ZDT_MoveMode mode,
    bool sync);
bool uart2_ZDT_XDirectPositionLimitCurrent(uint8_t addr, ZDT_Direction dir,
    uint16_t speed0p1Rpm, uint32_t angle0p1Deg, ZDT_MoveMode mode,
    bool sync, uint16_t maxCurrentMa);
bool uart2_ZDT_XTrapezoidPosition(uint8_t addr, ZDT_Direction dir,
    uint16_t accelRpmPerSec, uint16_t decelRpmPerSec,
    uint16_t maxSpeed0p1Rpm, uint32_t angle0p1Deg, ZDT_MoveMode mode,
    bool sync);
bool uart2_ZDT_XTrapezoidPositionLimitCurrent(uint8_t addr,
    ZDT_Direction dir, uint16_t accelRpmPerSec, uint16_t decelRpmPerSec,
    uint16_t maxSpeed0p1Rpm, uint32_t angle0p1Deg, ZDT_MoveMode mode,
    bool sync, uint16_t maxCurrentMa);
bool uart2_ZDT_XQuickPositionConfig(uint8_t addr, uint16_t accelRpmPerSec,
    uint16_t decelRpmPerSec, uint16_t maxSpeed0p1Rpm, ZDT_MoveMode mode,
    bool sync, uint16_t maxCurrentMa);
bool uart2_ZDT_XQuickPositionMove(uint8_t addr, int32_t angle0p1Deg);

void UART2_ZDT_INST_IRQHandler(void);

#endif /* UART2_H */
