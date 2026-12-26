#include "interrupt.h"
#include "Motor.h"
#include "global.h"
#include "ti_msp_dl_config.h"
#include "photoelectric_speed.h"
#include "wit.h"


volatile int32_t encoderLeftCount = 0;
volatile int32_t encoderRightCount = 0;
static uint8_t right_B_at_A_fall = 0;
static uint8_t right_A_falling_flag = 0;

static uint8_t left_B_at_A_fall = 0;
static uint8_t left_A_falling_flag = 0;

// GPIO外设组中断函数，读取编码器的值
void GROUP1_IRQHandler(void) {
    uint32_t pending;

    /*
     * 编码器与光电测速传感器共用 GPIOB/GROUP1 中断。
     * 一次性保存所有相关引脚的挂起状态，再按照原有 if 结构分别处理。
     * 编码器频率更高，因此优先处理编码器；只有 PB12/PB13 真正挂起时
     * 才执行光电测速中断处理。
     */
    pending = DL_GPIO_getEnabledInterruptStatus(
        GPIOB,
        Encoder_Left_A_PIN |
        Encoder_Right_A_PIN |
        PHOTOELECTRIC_SENSOR_FIRST_PIN |
        PHOTOELECTRIC_SENSOR_SECOND_PIN);

    // ================= 处理右轮编码器 =================
    if ((pending & Encoder_Right_A_PIN) != 0U) {
        // 读取当前 A 相和 B 相的引脚电平
        uint32_t right_A_state = DL_GPIO_readPins(Encoder_PORT, Encoder_Right_A_PIN);
        uint32_t right_B_state = DL_GPIO_readPins(Encoder_PORT, Encoder_Right_B_PIN);

        if ((right_A_state & Encoder_Right_A_PIN) == 0) {
            // 1. A相当前为低电平 -> 说明本次中断由【下降沿】触发
            right_B_at_A_fall = (right_B_state & Encoder_Right_B_PIN) ? 1 : 0; // 记录此刻B相状态
            right_A_falling_flag = 1; // 标记已经发生过有效下降沿
        }
        else {
            // 2. A相当前为高电平 -> 说明本次中断由【上升沿】触发
            if (right_A_falling_flag) {
                // 必须是在记录过下降沿的前提下，才进行比对（防止系统刚启动时的误判）
                uint8_t current_B = (right_B_state & Encoder_Right_B_PIN) ? 1 : 0;

                // 3. 核心消抖逻辑：比较半个周期内B相是否发生了翻转
                if (current_B != right_B_at_A_fall) {
                    // B相发生了改变，说明电机确实向前/后转动了，脉冲有效
                    /*
                     * 右轮物理编码器为 PB10/PB11。保持该组引脚原有的
                     * 正反向计数关系，只修正左右轮的逻辑命名。
                     */
                    if (current_B) {
                        encoderRightCount--;
                    } else {
                        encoderRightCount++;
                    }
                }
                // 一次完整的周期判断结束，清除标志位，等待下一次下降沿
                right_A_falling_flag = 0;
            }
        }
        // 清除右轮中断标志
        DL_GPIO_clearInterruptStatus(GPIOB, Encoder_Right_A_PIN);
    }

    // ================= 处理左轮编码器 =================
    if ((pending & Encoder_Left_A_PIN) != 0U) {
        uint32_t left_A_state = DL_GPIO_readPins(Encoder_PORT, Encoder_Left_A_PIN);
        uint32_t left_B_state = DL_GPIO_readPins(Encoder_PORT, Encoder_Left_B_PIN);

        if ((left_A_state & Encoder_Left_A_PIN) == 0) {
            // 1. A相下降沿
            left_B_at_A_fall = (left_B_state & Encoder_Left_B_PIN) ? 1 : 0;
            left_A_falling_flag = 1;
        }
        else {
            // 2. A相上升沿
            if (left_A_falling_flag) {
                uint8_t current_B = (left_B_state & Encoder_Left_B_PIN) ? 1 : 0;

                // 3. 核心比对
                if (current_B != left_B_at_A_fall) {
                    /*
                     * 左轮物理编码器为 PB7/PB6。保持该组引脚原有的
                     * 正反向计数关系，只修正左右轮的逻辑命名。
                     */
                    if (current_B) {
                        encoderLeftCount++;
                    } else {
                        encoderLeftCount--;
                    }
                }
                left_A_falling_flag = 0;
            }
        }
        // 清除左轮中断标志
        DL_GPIO_clearInterruptStatus(GPIOB, Encoder_Left_A_PIN);
    }

    // ================= 处理光电测速传感器 =================
    if ((pending &
         (PHOTOELECTRIC_SENSOR_FIRST_PIN |
          PHOTOELECTRIC_SENSOR_SECOND_PIN)) != 0U) {
        PhotoelectricSpeed_GPIO_IRQHandler();
    }
}


static int32_t Last_Left_count = 0;
static int32_t Last_Right_count = 0;



volatile int32_t Current_Speed_Left, Current_Speed_Right;

/* 20 ms 取差，仅更新读数，不改写电机输出。 */
void TIMER_Encoder_INST_IRQHandler(void)
{
    if (DL_TimerG_getPendingInterrupt(TIMER_Encoder_INST) == DL_TIMERG_IIDX_ZERO) {
        int32_t left = encoderLeftCount;
        int32_t right = encoderRightCount;
        Current_Speed_Left = (int32_t)((uint32_t)left - (uint32_t)Last_Left_count) * 50;
        Current_Speed_Right = (int32_t)((uint32_t)right - (uint32_t)Last_Right_count) * 50;
        Last_Left_count = left;
        Last_Right_count = right;
    }
}

void SysTick_Handler(void)
{
    tick_ms++;
}

#if defined UART_WIT_INST_IRQHandler
void UART_WIT_INST_IRQHandler(void)
{
    uint8_t checkSum, packCnt = 0;
    extern uint8_t wit_dmaBuffer[33];

    DL_DMA_disableChannel(DMA, DMA_WIT_CHAN_ID);
    uint8_t rxSize = 32 - DL_DMA_getTransferSize(DMA, DMA_WIT_CHAN_ID);

    if(DL_UART_isRXFIFOEmpty(UART_WIT_INST) == false)
        wit_dmaBuffer[rxSize++] = DL_UART_receiveData(UART_WIT_INST);

    while(rxSize >= 11)
    {
        checkSum=0;
        for(int i=packCnt*11; i<(packCnt+1)*11-1; i++)
            checkSum += wit_dmaBuffer[i];

        if((wit_dmaBuffer[packCnt*11] == 0x55) && (checkSum == wit_dmaBuffer[packCnt*11+10]))
        {
            if(wit_dmaBuffer[packCnt*11+1] == 0x51)
            {
                wit_data.ax = (int16_t)((wit_dmaBuffer[packCnt*11+3]<<8)|wit_dmaBuffer[packCnt*11+2]) / 2.048; //mg
                wit_data.ay = (int16_t)((wit_dmaBuffer[packCnt*11+5]<<8)|wit_dmaBuffer[packCnt*11+4]) / 2.048; //mg
                wit_data.az = (int16_t)((wit_dmaBuffer[packCnt*11+7]<<8)|wit_dmaBuffer[packCnt*11+6]) / 2.048; //mg
                wit_data.temperature =  (int16_t)((wit_dmaBuffer[packCnt*11+9]<<8)|wit_dmaBuffer[packCnt*11+8]) / 100.0; //°C
                witAccelerationSampleCounter++;
            }
            else if(wit_dmaBuffer[packCnt*11+1] == 0x52)
            {
                wit_data.gx = (int16_t)((wit_dmaBuffer[packCnt*11+3]<<8)|wit_dmaBuffer[packCnt*11+2]) / 16.384; //°/S
                wit_data.gy = (int16_t)((wit_dmaBuffer[packCnt*11+5]<<8)|wit_dmaBuffer[packCnt*11+4]) / 16.384; //°/S
                wit_data.gz = (int16_t)((wit_dmaBuffer[packCnt*11+7]<<8)|wit_dmaBuffer[packCnt*11+6]) / 16.384; //°/S
            }
            else if(wit_dmaBuffer[packCnt*11+1] == 0x53)
            {
                wit_data.roll  = (int16_t)((wit_dmaBuffer[packCnt*11+3]<<8)|wit_dmaBuffer[packCnt*11+2]) / 32768.0 * 180.0; //°
                wit_data.pitch = (int16_t)((wit_dmaBuffer[packCnt*11+5]<<8)|wit_dmaBuffer[packCnt*11+4]) / 32768.0 * 180.0; //°
                wit_data.yaw   = (int16_t)((wit_dmaBuffer[packCnt*11+7]<<8)|wit_dmaBuffer[packCnt*11+6]) / 32768.0 * 180.0; //°
                wit_data.version = (int16_t)((wit_dmaBuffer[packCnt*11+9]<<8)|wit_dmaBuffer[packCnt*11+8]);
            }
        }

        rxSize -= 11;
        packCnt++;
    }

    uint8_t dummy[4];
    DL_UART_drainRXFIFO(UART_WIT_INST, dummy, 4);

    DL_DMA_setDestAddr(DMA, DMA_WIT_CHAN_ID, (uint32_t) &wit_dmaBuffer[0]);
    DL_DMA_setTransferSize(DMA, DMA_WIT_CHAN_ID, 32);
    DL_DMA_enableChannel(DMA, DMA_WIT_CHAN_ID);
}


#endif
