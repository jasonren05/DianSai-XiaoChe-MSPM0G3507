#include "photoelectric_speed.h"
#include "ti_msp_dl_config.h"

volatile uint32_t photoFirstEdges, photoSecondEdges;
#define PHOTO_MASK (PHOTOELECTRIC_SENSOR_FIRST_PIN | PHOTOELECTRIC_SENSOR_SECOND_PIN)

void PhotoelectricSpeed_Init(void)
{
    DL_GPIO_clearInterruptStatus(PHOTOELECTRIC_PORT, PHOTO_MASK);
    NVIC_EnableIRQ(GPIO_MULTIPLE_GPIOB_INT_IRQN);
}

bool PhotoelectricSpeed_AnyBlocked(void)
{
    return DL_GPIO_readPins(PHOTOELECTRIC_PORT, PHOTO_MASK) != PHOTO_MASK;
}

void PhotoelectricSpeed_GPIO_IRQHandler(void)
{
    uint32_t pins = DL_GPIO_getEnabledInterruptStatus(PHOTOELECTRIC_PORT, PHOTO_MASK);
    DL_GPIO_clearInterruptStatus(PHOTOELECTRIC_PORT, pins);
    if (pins & PHOTOELECTRIC_SENSOR_FIRST_PIN) ++photoFirstEdges;
    if (pins & PHOTOELECTRIC_SENSOR_SECOND_PIN) ++photoSecondEdges;
}
