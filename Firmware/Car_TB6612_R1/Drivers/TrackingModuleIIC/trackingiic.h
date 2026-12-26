#ifndef TRACKINGIIC_H
#define TRACKINGIIC_H

#include "ti_msp_dl_config.h"
#include <stdbool.h>
#include <stdint.h>
#include "tracking_gpio_config.h"

/* 主开关：0=8 路 GPIO 直读，1=I2C（默认使用 12 路）。 */
#ifndef TRACK_SENSOR_MODEL
#define TRACK_SENSOR_MODEL (1)
#endif

/* I2C 模式的模块选择：0=12 路 PCA9555，1=历史 8 路 I2C 模块。 */
#ifndef TRACK_SENSOR_I2C_8CH
#define TRACK_SENSOR_I2C_8CH (0)
#endif
#if (TRACK_SENSOR_I2C_8CH != 0) && (TRACK_SENSOR_I2C_8CH != 1)
#error "TRACK_SENSOR_I2C_8CH must be 0 or 1."
#endif

#if TRACK_SENSOR_MODEL == 0
#define TRACK_SENSOR_CHANNEL_COUNT (8U)
#define TRACK_SENSOR_MODEL_NAME "8GPIO"
#elif TRACK_SENSOR_MODEL == 1
#if TRACK_SENSOR_I2C_8CH
#define TRACK_SENSOR_CHANNEL_COUNT (8U)
#define TRACK_SENSOR_MODEL_NAME "8I2C"
#else
#define TRACK_SENSOR_CHANNEL_COUNT (12U)
#define TRACK_SENSOR_MODEL_NAME "12I2C"
#endif
#else
#error "TRACK_SENSOR_MODEL must be 0 (8-channel GPIO) or 1 (I2C)."
#endif


/* 12 路位图使用 bit11..0，8 路位图使用 bit9..2。 */
extern uint16_t gTrackRawState12;
extern volatile bool gTrackSensorOnline;
bool trackSensorInit(void);
bool trackSensorIsConfigured(void);
bool trackSensorUpdate(void);
#endif
