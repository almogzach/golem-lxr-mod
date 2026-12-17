/* UI test: the renderer's host HAL plus GPIO, tick and timer stand-ins. SPDX-License-Identifier: GPL-3.0-only */
#ifndef UITEST_HAL_H
#define UITEST_HAL_H
#include "../../hal/stm32f7xx_hal.h"
/* the cycle counter moves on 10 us at every read, so waits on it end (OLED writer) */
#undef DWT
static inline DWT_Type* host_dwtStep(void) { host_dwt.CYCCNT += 2160u; return &host_dwt; }
#define DWT (host_dwtStep())
extern GPIO_TypeDef host_gpio[8];
#define GPIOA (&host_gpio[0])
#define GPIOB (&host_gpio[1])
#define GPIOC (&host_gpio[2])
#define GPIOD (&host_gpio[3])
#define GPIOE (&host_gpio[4])
#define GPIO_PIN_0 ((uint16_t)0x0001)
#define GPIO_PIN_1 ((uint16_t)0x0002)
#define GPIO_PIN_2 ((uint16_t)0x0004)
#define GPIO_PIN_3 ((uint16_t)0x0008)
#define GPIO_PIN_4 ((uint16_t)0x0010)
#define GPIO_PIN_5 ((uint16_t)0x0020)
#define GPIO_PIN_6 ((uint16_t)0x0040)
#define GPIO_PIN_7 ((uint16_t)0x0080)
#define GPIO_PIN_8 ((uint16_t)0x0100)
#define GPIO_PIN_9 ((uint16_t)0x0200)
#define GPIO_PIN_10 ((uint16_t)0x0400)
#define GPIO_PIN_11 ((uint16_t)0x0800)
#define GPIO_PIN_12 ((uint16_t)0x1000)
#define GPIO_PIN_13 ((uint16_t)0x2000)
#define GPIO_PIN_14 ((uint16_t)0x4000)
#define GPIO_PIN_15 ((uint16_t)0x8000)
uint32_t HAL_GetTick(void);
void HAL_Delay(uint32_t d);
#define TIM_IT_UPDATE 1
#define __HAL_TIM_DISABLE_IT(h,i) ((void)0)
#define __HAL_TIM_ENABLE_IT(h,i) ((void)0)
#define HAL_TIM_Base_Start_IT(h) ((void)0)
#define HAL_TIM_Base_Stop_IT(h) ((void)0)
#define HAL_TIM_Base_Stop(h) ((void)0)
#endif
