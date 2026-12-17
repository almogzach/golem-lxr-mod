/*
 * GolemClock.c
 *
 * GOLEM 2: tempo from a clock on CV5, or from the hits of the beat voice. See GolemClock.h.
 *
 * Copyright (C) 2012-2026 Erica Synths
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * This file is part of the LXR firmware. It is licensed under the GNU General
 * Public License version 3, with the additional permission and terms in
 * NOTICE.md. See LICENSE and NOTICE.md in the root of the repository.
 */

#include "Soundengine/GolemClock.h"
#include "stm32f7xx_hal.h"
#include "Soundengine/FxBus.h"
#include "Soundengine/DSPAudio/lfo.h"
#include "Soundengine/DSPAudio/DrumVoice.h"
#include "Soundengine/DSPAudio/Snare.h"
#include "Soundengine/DSPAudio/CymbalVoice.h"
#include "Soundengine/DSPAudio/HiHat.h"
#include "Soundengine/config.h"
#include <math.h>

#if defined(USER_SAMPLES_HOST_BUILD) || defined(USER_SAMPLES_FLASH_EMULATION)
// PC builds: tests set the CV5 voltage (0..4095, already in the right polarity)
uint16_t golemClock_testCv5 = 0;
static inline uint16_t readCv5(void) { return golemClock_testCv5; }
#else
#include "IO/adcPots.h"
// CV inputs are inverted by the analogue front end; the ADC data is left aligned
static inline uint16_t readCv5(void) { return (uint16_t)(4095u - (adc_buf[12] >> 4)); }
#endif

uint8_t golemClock_cv5Mode = GOLEM_CV5_CV;
uint8_t golemClock_beatVoice = 0;
uint8_t golemClock_delaySync = 0;

// --- beat state, shared by both sources ---
static volatile float tempo_periodMs = 0;		// 0 = no tempo
static volatile uint32_t tempo_anchorMs = 0;	// time of the last beat
static volatile uint32_t tempo_beatCount = 0;	// beats so far
static volatile uint8_t tempo_source = GOLEM_TEMPO_NONE;
static volatile uint32_t lastHitMs = 0;

// --- CV5 clock ---
static uint16_t clk_lo = 4095, clk_hi = 0;
static uint8_t clk_high = 0;
static uint32_t clk_pulses = 0;
static volatile uint32_t clk_lastBeatMs = 0;
static volatile uint32_t clk_lastPulseMs = 0;

// --- beat voice hits ---
#define HIT_HISTORY 10
static uint32_t hitTimes[HIT_HISTORY];
static uint8_t hitPos = 0, hitNum = 0;
static float hits_periodMs = 0;
static uint32_t hits_lastBeatVoiceMs = 0;

static const uint8_t ppqForMode[GOLEM_CV5_NUM_MODES] = {0, 1, 4, 24};

//-----------------------------------------------------------------------------------
static void newBeat(uint32_t now, float intervalMs)
{
	// smooth the period, but follow a real tempo change at once
	if((tempo_periodMs > 0) && (intervalMs > tempo_periodMs*0.8f) && (intervalMs < tempo_periodMs*1.25f))
	{
		tempo_periodMs = tempo_periodMs*0.7f + intervalMs*0.3f;
	}
	else
	{
		tempo_periodMs = intervalMs;
	}
	tempo_anchorMs = now;
	tempo_beatCount++;
}
//-----------------------------------------------------------------------------------
void golemClock_tick1ms(void)
{
	if(golemClock_cv5Mode == GOLEM_CV5_CV || golemClock_cv5Mode >= GOLEM_CV5_NUM_MODES) return;

	const uint16_t v = readCv5();
	const uint32_t now = HAL_GetTick();

	// follow the signal's low and high level (the threshold adapts to any clock voltage)
	if(v > clk_hi) clk_hi = v; else if(clk_hi > v + 2) clk_hi -= 1;
	if(v < clk_lo) clk_lo = v; else if(clk_lo + 2 < v) clk_lo += 1;
	const int32_t span = (int32_t)clk_hi - (int32_t)clk_lo;
	if(span < 400) { clk_high = 0; return; }	// less than about 1 V: no clock
	const uint16_t onAt = (uint16_t)(clk_lo + span*6/10);
	const uint16_t offAt = (uint16_t)(clk_lo + span*4/10);

	if(!clk_high && v >= onAt)
	{
		clk_high = 1;
		clk_lastPulseMs = now;
		const uint8_t ppq = ppqForMode[golemClock_cv5Mode];
		if((clk_pulses % ppq) == 0)
		{
			const uint32_t interval = now - clk_lastBeatMs;
			// a gap of more than 2 s starts over (clock stopped and started again)
			if(clk_lastBeatMs && interval > 150 && interval < 2000)
			{
				tempo_source = GOLEM_TEMPO_CLOCK;
				newBeat(now, (float)interval);
			}
			else
			{
				tempo_anchorMs = now;
			}
			clk_lastBeatMs = now;
		}
		clk_pulses++;
	}
	else if(clk_high && v <= offAt)
	{
		clk_high = 0;
	}
}
//-----------------------------------------------------------------------------------
// tempo from the beat voice: the most common distance between its hits, folded into
// 80..160 BPM (375..750 ms)
static float hits_estimate(void)
{
	enum { BINS = 48, LO = 375, HI = 750 };
	uint8_t score[BINS] = {0};
	float sum[BINS] = {0};
	for(uint8_t i=0; i<hitNum; i++)
	{
		for(uint8_t j=i+1; j<hitNum; j++)
		{
			const uint32_t a = hitTimes[(hitPos + HIT_HISTORY - 1 - i) % HIT_HISTORY];
			const uint32_t b = hitTimes[(hitPos + HIT_HISTORY - 1 - j) % HIT_HISTORY];
			float d = (float)(a - b);
			if(d < 180.f || d > 3000.f) continue;
			while(d < LO) d *= 2.f;
			while(d >= HI) d *= 0.5f;
			const int bin = (int)((d - LO) * BINS / (HI - LO));
			if(bin < 0 || bin >= BINS) continue;
			score[bin]++;
			sum[bin] += d;
		}
	}
	int best = -1, bestScore = 0;
	for(int b=0; b<BINS; b++)
	{
		const int s = score[b] + (b > 0 ? score[b-1] : 0) + (b < BINS-1 ? score[b+1] : 0);
		if(s > bestScore) { bestScore = s; best = b; }
	}
	if(best < 0 || bestScore < 3) return 0;
	float total = 0; int n = 0;
	for(int b=best-1; b<=best+1; b++) if(b >= 0 && b < BINS) { total += sum[b]; n += score[b]; }
	return n ? total / n : 0;
}
//-----------------------------------------------------------------------------------
void golemClock_hit(uint8_t voice, uint8_t vel)
{
	(void)vel;
	const uint32_t now = HAL_GetTick();
	lastHitMs = now ? now : 1;
	if(voice != golemClock_beatVoice) return;
	if(tempo_source == GOLEM_TEMPO_CLOCK) return;

	// a second hit right after the first (flam, double trigger) is not a new beat
	if(hits_lastBeatVoiceMs && (now - hits_lastBeatVoiceMs) < 120) return;
	if(hits_lastBeatVoiceMs && (now - hits_lastBeatVoiceMs) > 3000) hitNum = 0;	// a long pause starts over
	hits_lastBeatVoiceMs = now;

	hitTimes[hitPos] = now;
	hitPos = (uint8_t)((hitPos + 1) % HIT_HISTORY);
	if(hitNum < HIT_HISTORY) hitNum++;

	const float p = hits_estimate();
	if(p > 0)
	{
		hits_periodMs = (hits_periodMs > 0 && fabsf(p - hits_periodMs) < hits_periodMs*0.06f) ? hits_periodMs*0.6f + p*0.4f : p;
		tempo_periodMs = hits_periodMs;
		tempo_source = GOLEM_TEMPO_HITS;
		// put the beat on this hit if it is close to a beat of the running grid, keep the count going
		const float since = (float)(now - tempo_anchorMs);
		const float beats = since / tempo_periodMs;
		const float frac = beats - floorf(beats);
		const uint32_t whole = (uint32_t)(beats + 0.5f);
		if(frac < 0.3f || frac > 0.7f)
		{
			tempo_beatCount += whole;
			tempo_anchorMs = now;
		}
	}
}
//-----------------------------------------------------------------------------------
uint8_t golemClock_source(void)
{
	const uint32_t now = HAL_GetTick();
	if(tempo_source == GOLEM_TEMPO_CLOCK)
	{
		if(golemClock_cv5Mode != GOLEM_CV5_CV && (now - clk_lastPulseMs) < 2000) return GOLEM_TEMPO_CLOCK;
		tempo_source = GOLEM_TEMPO_NONE;	// clock stopped
		hitNum = 0;
	}
	if(tempo_source == GOLEM_TEMPO_HITS)
	{
		const float timeout = tempo_periodMs * 4.f + 1000.f;
		if((float)(now - hits_lastBeatVoiceMs) < timeout) return GOLEM_TEMPO_HITS;
		tempo_source = GOLEM_TEMPO_NONE;	// stopped playing
		hitNum = 0;
	}
	return GOLEM_TEMPO_NONE;
}
//-----------------------------------------------------------------------------------
float golemClock_periodMs(void)
{
	return golemClock_source() == GOLEM_TEMPO_NONE ? 0.f : tempo_periodMs;
}
//-----------------------------------------------------------------------------------
float golemClock_bpm(void)
{
	const float p = golemClock_periodMs();
	return p > 0 ? 60000.f / p : 0.f;
}
//-----------------------------------------------------------------------------------
float golemClock_beatPos(uint32_t nowMs)
{
	const float p = tempo_periodMs;
	if(p <= 0) return 0;
	float frac = (float)(nowMs - tempo_anchorMs) / p;
	if(frac < 0) frac = 0;
	if(frac > 4.f) frac = 4.f;	// no beats for a while: do not run away
	return (float)(tempo_beatCount % 48u) + frac;
}
//-----------------------------------------------------------------------------------
uint32_t golemClock_lastHitMs(void)
{
	return lastHitMs;
}
//-----------------------------------------------------------------------------------
uint8_t golemClock_cv5IsClock(void)
{
	return golemClock_cv5Mode != GOLEM_CV5_CV;
}
//-----------------------------------------------------------------------------------
// --- synced delay: note values from short to long, in beats ---
#define NUM_DELAY_NOTES 8
static const char delayNoteNames[NUM_DELAY_NOTES][4] = {"32", "16t", "16", "16d", "8t", "1/8", "8d", "1/4"};
static const float delayNoteBeats[NUM_DELAY_NOTES] = {0.125f, 1.f/6.f, 0.25f, 0.375f, 1.f/3.f, 0.5f, 0.75f, 1.f};

static uint8_t delayNoteForKnob(uint8_t knob)
{
	const uint8_t i = (uint8_t)(knob * NUM_DELAY_NOTES / 128);
	return i < NUM_DELAY_NOTES ? i : NUM_DELAY_NOTES-1;
}
const char* golemClock_delayNoteName(uint8_t knob)
{
	return delayNoteNames[delayNoteForKnob(knob)];
}
//-----------------------------------------------------------------------------------
// LFO clock sync: cycles per beat of the sync settings (see lfo_calcPhaseInc)
static const float lfoCyclesPerBeat[12] = {0, 1/16.f, 1/8.f, 1/4.f, 1/2.f, 3/4.f, 1.f, 3/2.f, 2.f, 3.f, 4.f, 8.f};

static void lockLfo(Lfo* lfo, uint32_t beat)
{
	if(lfo->sync == 0 || lfo->sync >= 12) return;
	// 48 beats hold a whole number of cycles of every sync rate
	const float cycles = (float)(beat % 48u) * lfoCyclesPerBeat[lfo->sync];
	const float frac = cycles - floorf(cycles);
	lfo->phase = (uint32_t)(frac * 4294967295.f) + lfo->phaseOffset;
}
//-----------------------------------------------------------------------------------
void golemClock_process(void)
{
	static float lastPeriod = -1;
	static uint32_t lastBeat = 0;
	static float lastDelaySamples = -1;
	static uint8_t lastNote = 0xff;

	const float period = golemClock_periodMs();

	// LFO rates follow the tempo
	if(fabsf(period - lastPeriod) > 0.002f * (lastPeriod > 0 ? lastPeriod : 1.f))
	{
		lastPeriod = period;
		lfo_recalcSync();
		lastDelaySamples = -1;
	}

	// with a clock, the synced LFOs also start their cycles on the beat
	if(tempo_source == GOLEM_TEMPO_CLOCK && tempo_beatCount != lastBeat)
	{
		lastBeat = tempo_beatCount;
		lockLfo(&voiceArray[0].lfo, lastBeat);
		lockLfo(&voiceArray[1].lfo, lastBeat);
		lockLfo(&voiceArray[2].lfo, lastBeat);
		lockLfo(&snareVoice.lfo, lastBeat);
		lockLfo(&cymbalVoice.lfo, lastBeat);
		lockLfo(&hatVoice.lfo, lastBeat);
	}

	// synced delay time
	if(fxBus.fxType == FX_DELAY && golemClock_delaySync && period > 0)
	{
		const uint8_t note = delayNoteForKnob((uint8_t)(fxBus.parameter[0] * 127.f + 0.5f));
		float samples = period * 0.001f * REAL_FS * delayNoteBeats[note];
		const float maxSamples = (fxBus.delay.delayType == DELAY_NORMAL ? FX_BUFFER_SIZE : (FX_BUFFER_SIZE >> 1)) - 64.f;
		while(samples > maxSamples) samples *= 0.5f;	// too long for the delay memory: half as long
		if(note != lastNote || lastDelaySamples < 0 || fabsf(samples - lastDelaySamples) > samples * 0.004f)
		{
			if(Delay_setDelaySamples(&fxBus.delay, samples))
			{
				lastNote = note;
				lastDelaySamples = samples;
			}
		}
	}
	else
	{
		if(lastDelaySamples >= 0 && fxBus.fxType == FX_DELAY)
		{
			// sync switched off: back to the time knob
			Delay_setDelayTime(&fxBus.delay, fxBus.parameter[0]);
		}
		lastDelaySamples = -1;
		lastNote = 0xff;
	}
}
