#ifndef PHOTO_INPUT_H
#define PHOTO_INPUT_H
#include <stdint.h>
#include <stdbool.h>
void PhotoelectricSpeed_Init(void);
bool PhotoelectricSpeed_AnyBlocked(void);
void PhotoelectricSpeed_GPIO_IRQHandler(void);
extern volatile uint32_t photoFirstEdges, photoSecondEdges;
#endif
