#ifndef UART1_H
#define UART1_H

#include "ti_msp_dl_config.h"
#include <stdbool.h>
#include <stdint.h>

/* ================= 1. 解析后的三个业务变量 ================= */
extern volatile char uart1_a;      /* 第一个变量：ASCII 字符，例如 '2' */
extern volatile int32_t uart1_b;   /* 第二个变量：六字符有符号整数 */
extern volatile char uart1_c;      /* 第三个变量：ASCII 字符，例如 '6' */

/* ================= 2. 固定帧长度与接收策略 ================= */
#define UART1_PACKET_LEN (12U) /* 固定格式：$2,+12000,6# */
#define UART1_RX_DMA_LEN (UART1_PACKET_LEN - 1U)

/* ================= 3. 调试缓冲区与状态量 ================= */
extern uint8_t gUart1TxPacket[128];
extern uint8_t gUart1RxPacket[UART1_PACKET_LEN];

extern volatile bool gUart1CheckUART;
extern volatile bool gUart1DmaDoneTx;
extern volatile bool gUart1DmaDoneRx;

extern volatile uint32_t gUart1TxQueueOverflowCount;
extern volatile uint32_t gUart1RxShortFrameCount;
extern volatile uint32_t gUart1RxInvalidFrameCount;
extern volatile bool gUart1FrameReady;

/* ================= 4. 对外接口 ================= */

/**
 * @brief 将一帧固定格式数据加入 UART1 DMA 发送队列
 * @param var1 第一个单字符变量
 * @param var2 六字符字符串，例如 "+12000"
 * @param var3 第三个单字符变量
 * @note 允许连续调用；上一帧 EOT 后自动发送队列中的下一帧。
 */
void uart1_Send(char var1, const char *var2, char var3);

/**
 * @brief 启动 UART1 的 DMA 接收
 * @note 系统初始化后调用一次；后续每帧结束时由中断自动重装 DMA。
 */
void uart1_Receive_Start(void);

/**
 * @brief 非阻塞读取并清除“收到有效新帧”标志
 * @return true 表示自上次调用后收到过有效帧；否则返回 false。
 */
bool uart1_Receive_Process(void);

/**
 * @brief 原子读取最近一帧并清除就绪标志
 * @param var1 返回第一个标志字符
 * @param var2 返回六字符字段解析后的32位整数
 * @param var3 返回最后一个标志字符
 * @return true 表示成功取出一帧，否则表示当前没有新帧
 */
bool uart1_ReadFrame(char *var1, int32_t *var2, char *var3);

/**
 * @brief UART1 中断服务函数
 */
void UART_1_INST_IRQHandler(void);

#endif /* UART1_H */
