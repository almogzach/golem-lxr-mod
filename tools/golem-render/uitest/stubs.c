/* UI test: stand-ins for LCD, LEDs and hardware. SPDX-License-Identifier: GPL-3.0-only */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "stm32f7xx_hal.h"
#include "fatfs.h"
FPU_Type host_fpu; DWT_Type host_dwt; RNG_HandleTypeDef hrng; GPIO_TypeDef host_gpio[8];
FIL SDFile; FATFS SDFatFS; char SDPath[4] = "0:/";
volatile uint32_t systick_ticks; volatile uint8_t bCurrentSampleValid;
int16_t dma_buffer[64*4]; int16_t dma_buffer2[64*4];
uint8_t lcd_process_display_interrupt;
static uint32_t tick;
uint32_t HAL_GetTick(void){ return tick; }
void HAL_Delay(uint32_t d){ tick += d; }
void host_advance(uint32_t ms){ tick += ms; systick_ticks += ms; }
static uint32_t rs=0x12345678u;
uint32_t HAL_RNG_GetRandomNumber(RNG_HandleTypeDef* h){ rs^=rs<<13; rs^=rs>>17; rs^=rs<<5; return rs; }
uint8_t Trigger_getAccent(uint8_t v){ return 127; }
float adc_getCvValue(uint8_t i){ return 0.f; }
void dio_mute(uint8_t v, uint8_t o){}
int CodecInit(){ return 0; }
void uart_checkAndParse(){}
void uart_sendFrontpanelByte(uint8_t d){}
/* LCD: 2x16 text buffer */
char lcdBuf[2][17]; static int cx, cy;
static void putc_(char c){ if(cy<2 && cx<16) lcdBuf[cy][cx]=c; cx++; }
void lcd_clear(void){ memset(lcdBuf,' ',sizeof lcdBuf); lcdBuf[0][16]=lcdBuf[1][16]=0; cx=cy=0; }
uint8_t lcd_clear_nonblock(void){ lcd_clear(); return 1; }
void lcd_home(void){ cx=cy=0; }
void lcd_setcursor(uint8_t x, uint8_t y){ cx=x; cy=y? y-1:0; }
uint8_t lcd_setcursor_nonBlock(uint8_t x, uint8_t y){ lcd_setcursor(x,y); return 1; }
void lcd_string(const char* s){ while(*s) putc_(*s++); }
/* GOLEM 2: WS0010 graphic mode (0x1F graphic, 0x17 text, 0x40|row, 0x80|column, data = 8 pixels) */
uint8_t oledGraphic, oledGdram[2][100]; int oledRow, oledCol, oledBytes;
uint8_t lcd_command_nonblock(uint8_t c){
	if(c == 0x1F) oledGraphic = 1; else if(c == 0x17) oledGraphic = 0;
	else if(oledGraphic && (c & 0xC0) == 0x40) oledRow = c & 1;
	else if(oledGraphic && (c & 0x80)) oledCol = c & 0x7F;
	return 1; }
uint8_t lcd_data_nonBlock(uint8_t d){
	if(oledGraphic){ if(oledCol < 100) oledGdram[oledRow][oledCol] = d; oledCol++; oledBytes++; return 1; }
	putc_(d); return 1; }
uint8_t lcd_turnOn_nonblock(uint8_t a, uint8_t b){ return 1; }
int oledReinits; /* lcd_reinit: soft reset + set-up, ends in text mode with an empty screen */
void lcd_reinit(void (*idle)(void)){ oledGraphic = 0; lcd_clear(); oledReinits++; if(idle) idle(); }
void led_clearAllBlinkLeds(){} void led_clearLeds_1To8(){} void led_pulseLed(uint8_t l){} void led_reset(uint8_t l){}
void led_setActiveSelectButton(uint8_t b){} void led_setActiveVoice(uint8_t v){} void led_setActiveVoiceLeds(uint8_t p){}
void led_setActiveVoiceLedsTemp(uint8_t v){} void led_setMode2(uint8_t s){} void led_setValue(uint8_t v, uint8_t l){}
