#include "Motor.h"

void Speed_Init(void)
{
    /* 保持原 SysConfig 的 GPIOB 共用中断及编码器定时器配置。 */
    NVIC_EnableIRQ(GPIO_MULTIPLE_GPIOB_INT_IRQN);
    NVIC_EnableIRQ(TIMER_Encoder_INST_INT_IRQN);
    DL_TimerG_startCounter(TIMER_Encoder_INST);
}

static int32_t Motor_LimitSignedPwm(int32_t pwm)
{
    if (pwm > 800) return 800;
    if (pwm < -800) return -800;
    return pwm;
}

void Motor_SetRawPwmTargets(int32_t leftSignedPwm,
                                 int32_t rightSignedPwm)
{
    int32_t leftPwm = Motor_LimitSignedPwm(leftSignedPwm);
    int32_t rightPwm = Motor_LimitSignedPwm(rightSignedPwm);

    /*
     * 左轮实际连接 TB6612 A 通道和 PWM C0。
     * 符号决定方向，写入比较寄存器前转换为 PWM 绝对值。
     */
    if (leftPwm == 0) {
        AIN1_OUT(0);
        AIN2_OUT(0);
    } else if (leftPwm > 0) {
        AIN1_OUT(0);
        AIN2_OUT(1);
    } else {
        AIN1_OUT(1);
        AIN2_OUT(0);
        leftPwm = -leftPwm;
    }

    DL_TimerG_setCaptureCompareValue(
        PWM_0_INST, (uint32_t)leftPwm, GPIO_PWM_0_C0_IDX);

    /*
     * 右轮实际连接 TB6612 B 通道和 PWM C1。
     * 符号决定方向，写入比较寄存器前转换为 PWM 绝对值。
     */
    if (rightPwm == 0) {
        BIN1_OUT(0);
        BIN2_OUT(0);
    } else if (rightPwm > 0) {
        BIN1_OUT(1);
        BIN2_OUT(0);
    } else {
        BIN1_OUT(0);
        BIN2_OUT(1);
        rightPwm = -rightPwm;
    }

    DL_TimerG_setCaptureCompareValue(
        PWM_0_INST, (uint32_t)rightPwm, GPIO_PWM_0_C1_IDX);
}

void Motor_Stop(void)
{
    Motor_SetRawPwmTargets(0, 0);
}
