#ifndef GLOBAL_H_
#define GLOBAL_H_

#include <stdint.h>
#include <stdbool.h>
extern volatile unsigned long tick_ms;

//惯导模块采样值
typedef struct {
    float pitch;
    float roll;
    float yaw;
    float temperature;
    int16_t ax;
    int16_t ay;
    int16_t az;
    int16_t gx;
    int16_t gy;
    int16_t gz;
    int16_t version;
} WIT_Data_t;
extern volatile WIT_Data_t wit_data;

// 编码器原始计数
extern volatile int32_t encoderLeftCount;
extern volatile int32_t encoderRightCount;

#endif
