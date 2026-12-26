#ifndef __SERVO_H__
#define __SERVO_H__

#include "ti_msp_dl_config.h"
#include <stdint.h>

#define SERVO_PWM_PERIOD_COUNT    (6400U)
#define SERVO_MIN_PULSE_COUNT     (160U)
#define SERVO_MIDDLE_PULSE_COUNT  (480U)
#define SERVO_MAX_PULSE_COUNT     (800U)
#define SERVO_INITIAL_ANGLE_DEG   (148.0f)

void Servo1_SetAngle(float angle);
void Servo_Init(void);
void Servo_SetAngle(float angle);
void Servo_SetPulseCount(uint32_t pulseCount);

#endif /* __SERVO_H__ */
