/*
 * GOLEM 2 screensaver preview: plays a drum pattern into the tempo clock and the animation
 * code and writes the frames (100x16, one byte per pixel, 25 frames per second) to stdout.
 *   ./preview golem|idle|meter|roll|all
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "menu/golemScreen.h"
#include "Soundengine/GolemClock.h"

extern uint32_t host_tick;
static float level[7];
static const float decayS[7] = {0.30f, 0.30f, 0.25f, 0.18f, 1.2f, 0.06f, 0.35f};

float golemScreen_voiceLevel(uint8_t v) { return v < 7 ? level[v] : 0; }
void golemScreen_kitName(char name[9]) { memcpy(name, "90-TECHN", 9); }

/** 16-step pattern at 120 BPM; bar is the bar number (fills vary) */
static void playStep(int bar, int step)
{
	uint8_t hit[7] = {0};
	if((step & 3) == 0) hit[0] = 120;										// kick 4/4
	if(step == 4 || step == 12) hit[3] = 110;								// snare 2 and 4
	if((step & 1) == 0 && step != 14) hit[5] = (step & 3) ? 70 : 100;		// closed hats
	if(step == 14) hit[6] = 90;												// open hat
	if((bar & 1) && (step == 7 || step == 10 || step == 15)) hit[2] = 100;	// toms
	if((bar & 3) == 0 && step == 0) hit[4] = 110;							// crash
	if((bar & 3) == 3 && step >= 12) hit[3] = (uint8_t)(70 + (step-12)*15);	// snare fill
	for(uint8_t v=0; v<7; v++)
	{
		if(!hit[v]) continue;
		level[v] = hit[v] / 127.f;
		golemClock_hit(v, hit[v]);
		golemScreen_hit(v, hit[v]);
	}
}

int main(int argc, char** argv)
{
	const char* what = argc > 1 ? argv[1] : "golem";
	uint8_t setting = GOLEM_SAVER_GOLEM;
	uint32_t fromMs = 40, toMs = 9000;
	uint32_t silentFrom = 0xffffffff, silentTo = 0;
	if(!strcmp(what, "meter")) setting = GOLEM_SAVER_METER;
	else if(!strcmp(what, "roll")) setting = GOLEM_SAVER_ROLL;
	else if(!strcmp(what, "idle")) { fromMs = 40; toMs = 13000; silentFrom = 0; silentTo = 11000; }
	else if(!strcmp(what, "all")) { setting = GOLEM_SAVER_ALL; toMs = 27000; }

	GolemFrame fb;
	const uint32_t stepMs = 125;	// 16ths at 120 BPM
	host_tick = 1;
	golemScreen_start(host_tick);
	for(uint32_t t=1; t<=toMs; t++)
	{
		host_tick = t;
		golemClock_tick1ms();
		for(int v=0; v<7; v++) level[v] *= expf(-0.001f / decayS[v] * 4.6f);	// -40 dB over decayS
		const int playing = t < silentFrom || t >= silentTo;
		if(playing && (t % stepMs) == 100)
		{
			const uint32_t s = t / stepMs;
			playStep((int)(s / 16), (int)(s % 16));
		}
		if(t % 40 == 0)
		{
			golemScreen_render(t, setting, fb);
			if(t >= fromMs)
			{
				uint8_t out[GOLEM_SCREEN_H][GOLEM_SCREEN_W];
				for(int y=0;y<GOLEM_SCREEN_H;y++)
					for(int x=0;x<GOLEM_SCREEN_W;x++)
						out[y][x] = (fb[y >> 3][x] >> (y & 7)) & 1;
				fwrite(out, 1, sizeof out, stdout);
			}
		}
	}
	// the end: the saucer beams the alien up (a knob was touched)
	if(setting != GOLEM_SAVER_METER && setting != GOLEM_SAVER_ROLL)
		for(uint32_t t=0; t<GOLEM_OUTRO_MS + 200; t+=40)
		{
			if(!golemScreen_renderOutro(t, fb)) memset(fb, 0, sizeof fb);
			uint8_t out[GOLEM_SCREEN_H][GOLEM_SCREEN_W];
			for(int y=0;y<GOLEM_SCREEN_H;y++)
				for(int x=0;x<GOLEM_SCREEN_W;x++)
					out[y][x] = (fb[y >> 3][x] >> (y & 7)) & 1;
			fwrite(out, 1, sizeof out, stdout);
		}
	return 0;
}
