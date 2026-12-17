/*
 * GolemClock.h
 *
 * GOLEM 2: tempo for the module. The tempo comes from a clock on CV5 (when CV5 is set to a
 * clock mode in the global menu) or, without a clock, is worked out from the hits of one voice
 * (the "beat voice", the kick by default). It drives the LFO clock sync, the synced delay times
 * and the screensaver.
 *
 * Copyright (C) 2012-2026 Erica Synths
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * This file is part of the LXR firmware. It is licensed under the GNU General
 * Public License version 3, with the additional permission and terms in
 * NOTICE.md. See LICENSE and NOTICE.md in the root of the repository.
 */

#ifndef GOLEMCLOCK_H_
#define GOLEMCLOCK_H_

#include <stdint.h>

enum
{
	GOLEM_TEMPO_NONE,		/**< no clock and no steady hits */
	GOLEM_TEMPO_HITS,		/**< worked out from the beat voice */
	GOLEM_TEMPO_CLOCK,		/**< clock on CV5 */
};

/** CV5 modes (global parameter): normal CV, or clock with 1, 4 or 24 pulses per beat */
enum
{
	GOLEM_CV5_CV,
	GOLEM_CV5_CLOCK_1,
	GOLEM_CV5_CLOCK_4,
	GOLEM_CV5_CLOCK_24,
	GOLEM_CV5_NUM_MODES
};

extern uint8_t golemClock_cv5Mode;		/**< GOLEM_CV5_* */
extern uint8_t golemClock_beatVoice;	/**< 0..6, voice whose hits give the tempo without a clock */
extern uint8_t golemClock_delaySync;	/**< 1: the delay time knob picks a note value */

/** read the CV5 clock; called every 1 ms from the SysTick interrupt */
void golemClock_tick1ms(void);
/** a voice was triggered (called by the trigger queue) */
void golemClock_hit(uint8_t voice, uint8_t vel);
/** main loop: follows tempo changes (LFO sync, synced delay) */
void golemClock_process(void);

/** GOLEM_TEMPO_* */
uint8_t golemClock_source(void);
/** current tempo in BPM, 0 without tempo */
float golemClock_bpm(void);
/** beat period in ms (500 = 120 BPM), 0 without tempo */
float golemClock_periodMs(void);
/** position in beats (counts up, wraps every 48 beats), continuous between beats */
float golemClock_beatPos(uint32_t nowMs);
/** time of the last hit of any voice (HAL_GetTick ms), 0 if none yet */
uint32_t golemClock_lastHitMs(void);
/** 1 while CV5 is a clock input: it is then not a modulation source */
uint8_t golemClock_cv5IsClock(void);

/** synced delay: the note value for a time knob value (0..127), as 3 characters */
const char* golemClock_delayNoteName(uint8_t knob);

#endif /* GOLEMCLOCK_H_ */
