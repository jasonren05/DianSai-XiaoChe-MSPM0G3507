#include "uart1.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ================= 1. 解析后的业务变量 ================= */
volatile char uart1_a = '0';
volatile int32_t uart1_b = 0;
volatile char uart1_c = '0';

/* ================= 2. 收发缓冲区与状态量 ================= */
uint8_t gUart1TxPacket[128];
uint8_t gUart1RxPacket[UART1_PACKET_LEN];

#define UART1_TX_QUEUE_CAPACITY (8U)

static uint8_t uart1TxQueue[UART1_TX_QUEUE_CAPACITY][UART1_PACKET_LEN];
static volatile uint8_t uart1TxQueueHead = 0U;
static volatile uint8_t uart1TxQueueTail = 0U;
static volatile uint8_t uart1TxQueueCount = 0U;
static volatile bool uart1TxActive = false;

volatile bool gUart1CheckUART = false;
volatile bool gUart1DmaDoneTx = false;
volatile bool gUart1DmaDoneRx = false;

volatile uint32_t gUart1TxQueueOverflowCount = 0U;
volatile uint32_t gUart1RxShortFrameCount = 0U;
volatile uint32_t gUart1RxInvalidFrameCount = 0U;
volatile bool gUart1FrameReady = false;

/* ================= 3. 内部 DMA 控制函数 ================= */

static void uart1_StartDmaTx(const uint8_t *data, uint16_t length)
{
    DL_DMA_setSrcAddr(DMA, UART1_TX_DMA_CHAN_ID, (uint32_t)data);
    DL_DMA_setDestAddr(
        DMA, UART1_TX_DMA_CHAN_ID, (uint32_t)(&UART_1_INST->TXDATA));
    DL_DMA_setTransferSize(DMA, UART1_TX_DMA_CHAN_ID, length);

    gUart1CheckUART = false;
    gUart1DmaDoneTx = false;

    NVIC_EnableIRQ(UART_1_INST_INT_IRQN);
    DL_DMA_enableChannel(DMA, UART1_TX_DMA_CHAN_ID);
}

/*
 * 一帧完全离开发送器后释放队首槽位，并自动启动下一帧。
 * 必须等待 EOT 而不只是 DMA_DONE_TX：DMA 完成只表示数据已经进入
 * UART FIFO，此时复用队首缓冲区仍可能破坏尚未发到线上的数据。
 */
static void uart1_HandleTxEot(void)
{
    gUart1CheckUART = true;

    if (uart1TxActive && (uart1TxQueueCount > 0U)) {
        uart1TxQueueHead =
            (uint8_t)((uart1TxQueueHead + 1U) %
                      UART1_TX_QUEUE_CAPACITY);
        uart1TxQueueCount--;
    }

    if (uart1TxQueueCount > 0U) {
        uart1_StartDmaTx(uart1TxQueue[uart1TxQueueHead],
                         UART1_PACKET_LEN);
    } else {
        uart1TxActive = false;
    }
}

static void uart1_StartDmaRx(uint8_t *buffer, uint16_t length)
{
    DL_DMA_setSrcAddr(
        DMA, UART1_RX_DMA_CHAN_ID, (uint32_t)(&UART_1_INST->RXDATA));
    DL_DMA_setDestAddr(DMA, UART1_RX_DMA_CHAN_ID, (uint32_t)buffer);
    DL_DMA_setTransferSize(DMA, UART1_RX_DMA_CHAN_ID, length);

    gUart1DmaDoneRx = false;

    NVIC_EnableIRQ(UART_1_INST_INT_IRQN);
    DL_DMA_enableChannel(DMA, UART1_RX_DMA_CHAN_ID);
}

/*
 * 停止 RX DMA，统计已经搬入内存的字节，再把 FIFO 中保留的尾字节
 * 补入接收缓冲区。该处理流程与 UART0 完全一致。
 */
static uint16_t uart1_StopRxDmaAndCollectFifo(void)
{
    uint16_t received;

    DL_DMA_disableChannel(DMA, UART1_RX_DMA_CHAN_ID);

    uint32_t remaining =
        DL_DMA_getTransferSize(DMA, UART1_RX_DMA_CHAN_ID);

    if (remaining > UART1_RX_DMA_LEN) {
        return 0U;
    }

    received = (uint16_t)(UART1_RX_DMA_LEN - remaining);

    while ((received < UART1_PACKET_LEN) &&
           !DL_UART_Main_isRXFIFOEmpty(UART_1_INST)) {
        gUart1RxPacket[received++] =
            (uint8_t)DL_UART_Main_receiveData(UART_1_INST);
    }

    return received;
}

/* 清除旧事件并重新启动 11 字节 RX DMA。 */
static void uart1_RearmRxDma(void)
{
    while (!DL_UART_Main_isRXFIFOEmpty(UART_1_INST)) {
        (void)DL_UART_Main_receiveData(UART_1_INST);
    }

    DL_UART_Main_clearInterruptStatus(UART_1_INST,
        DL_UART_MAIN_INTERRUPT_DMA_DONE_RX |
            DL_UART_MAIN_INTERRUPT_RX_TIMEOUT_ERROR);

    uart1_StartDmaRx(gUart1RxPacket, UART1_RX_DMA_LEN);
}

/* 丢弃当前接收内容，并重新准备接收一帧完整数据。 */
static void uart1_AbortAndRearmRxDma(void)
{
    DL_DMA_disableChannel(DMA, UART1_RX_DMA_CHAN_ID);
    memset(gUart1RxPacket, 0, sizeof(gUart1RxPacket));
    uart1_RearmRxDma();
}

/* ================= 4. 对外收发接口 ================= */

static bool uart1_IsValueFieldValid(const uint8_t *field)
{
    uint8_t index = 0U;

    if (field[0] == '-') {
        index = 1U;
    }

    for (; index < 6U; index++) {
        if ((field[index] < '0') || (field[index] > '9')) {
            return false;
        }
    }

    return true;
}

void uart1_Send(char var1, const char *var2, char var3)
{
    char formattedPacket[UART1_PACKET_LEN + 1U];
    int formattedLength;
    uint32_t interruptState;

    /*
     * 示例输入：'2'、"+12000"、'6'
     * 生成固定格式：$2,+12000,6#
     *
     * 帧先复制到独立队列槽位；如果 DMA 正忙，EOT 中断会在上一帧
     * 完全发送后自动启动本帧，因而允许主循环连续调用 uart1_Send()。
     */
    if (var2 == NULL) {
        return;
    }

    formattedLength =
        snprintf(formattedPacket, sizeof(formattedPacket),
                 "$%c,%s,%c#", var1, var2, var3);
    if (formattedLength != (int)UART1_PACKET_LEN) {
        return;
    }

    interruptState = __get_PRIMASK();
    __disable_irq();

    if (uart1TxQueueCount >= UART1_TX_QUEUE_CAPACITY) {
        gUart1TxQueueOverflowCount++;
        if (interruptState == 0U) {
            __enable_irq();
        }
        return;
    }

    memcpy(uart1TxQueue[uart1TxQueueTail],
           formattedPacket,
           UART1_PACKET_LEN);
    memcpy(gUart1TxPacket,
           formattedPacket,
           UART1_PACKET_LEN);
    gUart1TxPacket[UART1_PACKET_LEN] = '\0';

    uart1TxQueueTail =
        (uint8_t)((uart1TxQueueTail + 1U) %
                  UART1_TX_QUEUE_CAPACITY);
    uart1TxQueueCount++;

    if (!uart1TxActive) {
        uart1TxActive = true;
        uart1_StartDmaTx(uart1TxQueue[uart1TxQueueHead],
                         UART1_PACKET_LEN);
    }

    if (interruptState == 0U) {
        __enable_irq();
    }
}

void uart1_Receive_Start(void)
{
    gUart1FrameReady = false;
    memset(gUart1RxPacket, 0, sizeof(gUart1RxPacket));
    DL_DMA_disableChannel(DMA, UART1_RX_DMA_CHAN_ID);
    uart1_RearmRxDma();
}

/*
 * 校验并解析固定 12 字节帧：
 * [0]=$ [1]=var1 [2]=, [3..8]=var2 [9]=, [10]=var3 [11]=#
 */
static bool uart1_ParseCompletedFrame(void)
{
    if (!gUart1DmaDoneRx) {
        return false;
    }

    bool valid = false;

    if ((gUart1RxPacket[0] == '$') &&
        (gUart1RxPacket[2] == ',') &&
        (gUart1RxPacket[9] == ',') &&
        (gUart1RxPacket[11] == '#') &&
        uart1_IsValueFieldValid(&gUart1RxPacket[3])) {
        uart1_a = (char)gUart1RxPacket[1];
        uart1_c = (char)gUart1RxPacket[10];

        gUart1RxPacket[9] = '\0';
        uart1_b = (int32_t)strtol((char *)&gUart1RxPacket[3], NULL, 10);
        gUart1RxPacket[9] = ',';

        valid = true;
    } else {
        gUart1RxInvalidFrameCount++;
        uart1_AbortAndRearmRxDma();
        return false;
    }

    uart1_RearmRxDma();

    return valid;
}

bool uart1_Receive_Process(void)
{
    bool ready;
    uint32_t interruptState = __get_PRIMASK();

    __disable_irq();
    ready = gUart1FrameReady;
    gUart1FrameReady = false;
    if (interruptState == 0U) {
        __enable_irq();
    }

    return ready;
}

bool uart1_ReadFrame(char *var1, int32_t *var2, char *var3)
{
    bool ready;
    uint32_t interruptState = __get_PRIMASK();

    __disable_irq();
    ready = gUart1FrameReady;
    if (ready) {
        if (var1 != NULL) {
            *var1 = uart1_a;
        }
        if (var2 != NULL) {
            *var2 = uart1_b;
        }
        if (var3 != NULL) {
            *var3 = uart1_c;
        }
        gUart1FrameReady = false;
    }
    if (interruptState == 0U) {
        __enable_irq();
    }

    return ready;
}

/*
 * DMA 完成和 RX timeout 共用收尾逻辑：
 * 仅当收到 12 字节时进行校验；短帧丢弃并重新对齐。
 */
static void uart1_HandleRxEvent(void)
{
    uint16_t received = uart1_StopRxDmaAndCollectFifo();

    if (received == UART1_PACKET_LEN) {
        gUart1DmaDoneRx = true;
        if (uart1_ParseCompletedFrame()) {
            gUart1FrameReady = true;
        }
    } else {
        if (received > 0U) {
            gUart1RxShortFrameCount++;
        }
        uart1_AbortAndRearmRxDma();
    }
}

/* ================= 5. UART1 中断服务函数 ================= */

void UART_1_INST_IRQHandler(void)
{
    switch (DL_UART_Main_getPendingInterrupt(UART_1_INST)) {
        case DL_UART_MAIN_IIDX_EOT_DONE:
            uart1_HandleTxEot();
            break;

        case DL_UART_MAIN_IIDX_DMA_DONE_TX:
            gUart1DmaDoneTx = true;
            break;

        case DL_UART_MAIN_IIDX_DMA_DONE_RX:
            uart1_HandleRxEvent();
            break;

        case DL_UART_MAIN_IIDX_RX_TIMEOUT_ERROR:
            uart1_HandleRxEvent();
            break;

        default:
            break;
    }
}
