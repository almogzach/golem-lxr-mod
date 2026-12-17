/*
 * Stand-in for the STM32 HAL for the GOLEM 2 CPU load test (Cortex-M7 code run in QEMU).
 * The DSP intrinsics are the real CMSIS ones.
 * SPDX-License-Identifier: GPL-3.0-only
 */
#ifndef HOST_STM32F7XX_HAL_H
#define HOST_STM32F7XX_HAL_H

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define __IO volatile
#define __STATIC_INLINE static inline

#include "cmsis_gcc.h"
typedef union { struct { uint32_t _r:27; uint32_t Q:1; uint32_t V:1; uint32_t C:1; uint32_t Z:1; uint32_t N:1; } b; uint32_t w; } APSR_Type;


typedef struct { volatile uint32_t IDR, ODR; } GPIO_TypeDef;
typedef struct { volatile uint32_t FPDSCR; } FPU_Type;
extern FPU_Type host_fpu;
#define FPU (&host_fpu)
#define FPU_FPDSCR_FZ_Msk (1u<<24)

typedef enum { HAL_OK = 0, HAL_ERROR } HAL_StatusTypeDef;
typedef struct { volatile uint32_t CYCCNT; } DWT_Type;
extern DWT_Type host_dwt;
#define DWT (&host_dwt)
uint32_t HAL_GetTick(void);	/* GOLEM 2: GolemClock (stubs.c) */
static inline uint32_t HAL_RCC_GetHCLKFreq(void) { return 216000000u; }
typedef struct { int dummy; } RNG_HandleTypeDef;
uint32_t HAL_RNG_GetRandomNumber(RNG_HandleTypeDef* h);
typedef struct { int dummy; } TIM_HandleTypeDef;
typedef struct { int dummy; } UART_HandleTypeDef;
typedef struct { int dummy; } ADC_HandleTypeDef;
typedef struct { int dummy; } I2S_HandleTypeDef;
typedef struct { int dummy; } DMA_HandleTypeDef;
typedef struct { int dummy; } SPI_HandleTypeDef;
typedef struct { int dummy; } SD_HandleTypeDef;
typedef struct { int dummy; } RTC_HandleTypeDef;
#define I2S_AUDIOFREQ_44K 44100u

#endif
