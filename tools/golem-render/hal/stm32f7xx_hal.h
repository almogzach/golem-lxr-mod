/*
 * Host (PC) stand-in for the STM32 HAL, used only by the GOLEM 2 desktop renderer.
 * It provides the Cortex-M7 DSP intrinsics the sound engine uses as portable C.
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

static inline int32_t __SSAT(int32_t x, uint32_t bits)
{
	const int32_t max = (1 << (bits - 1)) - 1;
	const int32_t min = -(1 << (bits - 1));
	return x > max ? max : (x < min ? min : x);
}
static inline uint32_t __USAT(int32_t x, uint32_t bits)
{
	const int32_t max = (1 << bits) - 1;
	return x > max ? (uint32_t)max : (x < 0 ? 0u : (uint32_t)x);
}
static inline int32_t host_sat16(int32_t x) { return x > 32767 ? 32767 : (x < -32768 ? -32768 : x); }
static inline int32_t __QADD16(int32_t a, int32_t b)
{
	int32_t lo = host_sat16((int16_t)(a & 0xFFFF) + (int16_t)(b & 0xFFFF));
	int32_t hi = host_sat16((int16_t)((uint32_t)a >> 16) + (int16_t)((uint32_t)b >> 16));
	return (int32_t)(((uint32_t)hi << 16) | ((uint32_t)lo & 0xFFFF));
}
static inline int32_t __QSUB16(int32_t a, int32_t b)
{
	int32_t lo = host_sat16((int16_t)(a & 0xFFFF) - (int16_t)(b & 0xFFFF));
	int32_t hi = host_sat16((int16_t)((uint32_t)a >> 16) - (int16_t)((uint32_t)b >> 16));
	return (int32_t)(((uint32_t)hi << 16) | ((uint32_t)lo & 0xFFFF));
}
static inline int32_t __SADD16(int32_t a, int32_t b)
{
	int32_t lo = (int16_t)(a & 0xFFFF) + (int16_t)(b & 0xFFFF);
	int32_t hi = (int16_t)((uint32_t)a >> 16) + (int16_t)((uint32_t)b >> 16);
	return (int32_t)(((uint32_t)hi << 16) | ((uint32_t)lo & 0xFFFF));
}
#define __PKHBT(a, b, shift) ((int32_t)((((uint32_t)(int32_t)(a)) & 0x0000FFFFu) | ((((uint32_t)(int32_t)(b)) << (shift)) & 0xFFFF0000u)))
static inline uint32_t __CLZ(uint32_t x) { return x ? (uint32_t)__builtin_clz(x) : 32u; }

typedef union { struct { uint32_t _r:27; uint32_t Q:1; uint32_t V:1; uint32_t C:1; uint32_t Z:1; uint32_t N:1; } b; uint32_t w; } APSR_Type;
static inline uint32_t __get_APSR(void) { return 0; }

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
#define __fp16 _Float16
#define I2S_AUDIOFREQ_44K 44100u

#endif
