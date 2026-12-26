#ifndef TRACKING_GPIO_CONFIG_H
#define TRACKING_GPIO_CONFIG_H

/*
 * H1 依次使用 5、6、7、8、9、10、11、4 脚，低电平表示黑线。
 * 已核对这些引脚不与当前 SysConfig 的已用引脚冲突。
 * 表项按传感器从左到右排列，每项为 { GPIO端口, 引脚掩码, IOMUX编号 }。
 * 例如使用板级宏：{ TRACK_CH1_PORT, TRACK_CH1_PIN, TRACK_CH1_IOMUX }, ...
 * TRACK_GPIO_PIN_MAP 必须恰好包含 8 项，不能复用电机、编码器等现有引脚。
 */
#ifndef TRACK_GPIO_CONFIGURED
#define TRACK_GPIO_CONFIGURED (1)
#endif

/* 0=黑线低电平，1=黑线高电平。 */
#ifndef TRACK_GPIO_BLACK_LEVEL
#define TRACK_GPIO_BLACK_LEVEL (0)
#endif

/* 输入偏置可按模块输出类型设置；不在此处改动任何已有外设引脚。 */
#ifndef TRACK_GPIO_INPUT_RESISTOR
#define TRACK_GPIO_INPUT_RESISTOR DL_GPIO_RESISTOR_PULL_UP
#endif

#ifndef TRACK_GPIO_PIN_MAP
#define TRACK_GPIO_PIN_MAP \
    { GPIOB, DL_GPIO_PIN_24, IOMUX_PINCM52 }, \
    { GPIOB, DL_GPIO_PIN_20, IOMUX_PINCM48 }, \
    { GPIOB, DL_GPIO_PIN_18, IOMUX_PINCM44 }, \
    { GPIOB, DL_GPIO_PIN_19, IOMUX_PINCM45 }, \
    { GPIOA, DL_GPIO_PIN_12, IOMUX_PINCM34 }, \
    { GPIOB, DL_GPIO_PIN_16, IOMUX_PINCM33 }, \
    { GPIOB, DL_GPIO_PIN_15, IOMUX_PINCM32 }, \
    { GPIOA, DL_GPIO_PIN_27, IOMUX_PINCM60 }
#endif

#if (TRACK_GPIO_CONFIGURED != 0) && (TRACK_GPIO_CONFIGURED != 1)
#error "TRACK_GPIO_CONFIGURED must be 0 or 1."
#endif
#if (TRACK_GPIO_BLACK_LEVEL != 0) && (TRACK_GPIO_BLACK_LEVEL != 1)
#error "TRACK_GPIO_BLACK_LEVEL must be 0 or 1."
#endif
#if TRACK_GPIO_CONFIGURED && !defined(TRACK_GPIO_PIN_MAP)
#error "Define TRACK_GPIO_PIN_MAP with 8 verified GPIO/pin/IOMUX entries."
#endif

#endif /* TRACKING_GPIO_CONFIG_H */
