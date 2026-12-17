/*
 * Stand-ins for the parts of the firmware the desktop renderer does not build
 * (UI, LEDs, buttons, CV inputs, presets). SPDX-License-Identifier: GPL-3.0-only
 */
#include <stdint.h>
#include <stdlib.h>
#include "stm32f7xx_hal.h"
#include "Parameters.h"

FPU_Type host_fpu;
DWT_Type host_dwt;
/* GOLEM 2: tempo clock and screensaver hooks (no screen and no ms clock in the renderer) */
uint32_t host_tick;
uint32_t HAL_GetTick(void) { return host_tick; }
#ifndef GOLEM_SCREEN_PREVIEW
void golemScreen_hit(uint8_t voice, uint8_t vel) { (void)voice; (void)vel; }
#endif
RNG_HandleTypeDef hrng;
uint8_t activeParameters[NUM_PARAMS];
uint8_t menu_activePage = 0;
uint8_t preset_morphValue = 0;

static uint32_t rngState = 0x12345678u;
uint32_t HAL_RNG_GetRandomNumber(RNG_HandleTypeDef* h)
{
	(void)h;
	// xorshift32, deterministic renders
	rngState ^= rngState << 13;
	rngState ^= rngState >> 17;
	rngState ^= rngState << 5;
	return rngState;
}
uint8_t Trigger_getAccent(uint8_t voice) { (void)voice; return 127; }
uint16_t adc_getCvValue(uint8_t idx) { (void)idx; return 0; }
uint8_t buttonHandler_getDrumButton(void) { return 0; }
uint8_t buttonHandler_getMutedVoices(void) { return 0; }
void dio_mute(uint8_t m) { (void)m; }
void led_pulseLed(uint8_t l) { (void)l; }
uint8_t menu_getSubPage(void) { return 0; }
void menu_switchSubPage(uint8_t s, uint8_t r) { (void)s; (void)r; }
void preset_morph(uint8_t m, uint8_t f) { (void)m; (void)f; }
void uart_sendFrontpanelByte(uint8_t b) { (void)b; }
