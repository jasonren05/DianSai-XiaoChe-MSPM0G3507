#include "servo.h"

#define SERVO_ANGLE_MIN_DEG (0.0f)
#define SERVO_ANGLE_MAX_DEG (180.0f)

static float Servo_LimitFloat(float value, float minValue, float maxValue)
{
    if (value < minValue) {
        return minValue;
    }
    if (value > maxValue) {
        return maxValue;
    }
    return value;
}

static uint32_t Servo_AngleToPulseCount(float angle)
{
    float limitedAngle =
        Servo_LimitFloat(angle, SERVO_ANGLE_MIN_DEG, SERVO_ANGLE_MAX_DEG);
    float pulseRange =
        (float)(SERVO_MAX_PULSE_COUNT - SERVO_MIN_PULSE_COUNT);

    return SERVO_MIN_PULSE_COUNT +
        (uint32_t)((limitedAngle / SERVO_ANGLE_MAX_DEG) * pulseRange + 0.5f);
}

void Servo_SetPulseCount(uint32_t pulseCount)
{
    if (pulseCount < SERVO_MIN_PULSE_COUNT) {
        pulseCount = SERVO_MIN_PULSE_COUNT;
    }
    if (pulseCount > SERVO_MAX_PULSE_COUNT) {
        pulseCount = SERVO_MAX_PULSE_COUNT;
    }

    DL_TimerG_setCaptureCompareValue(
        PWM_SERVO_INST,
        SERVO_PWM_PERIOD_COUNT - pulseCount,
        GPIO_PWM_SERVO_C0_IDX);
}

void Servo_SetAngle(float angle)
{
    Servo_SetPulseCount(Servo_AngleToPulseCount(angle));
}

void Servo_Init(void)
{
    DL_TimerG_startCounter(PWM_SERVO_INST);
    Servo_SetAngle(SERVO_INITIAL_ANGLE_DEG);
}

void Servo1_SetAngle(float angle)
{
    DL_TimerG_setCaptureCompareValue(PWM_SERVO_INST,
        SERVO_PWM_PERIOD_COUNT - Servo_AngleToPulseCount(angle),
        GPIO_PWM_SERVO_C1_IDX);
}
