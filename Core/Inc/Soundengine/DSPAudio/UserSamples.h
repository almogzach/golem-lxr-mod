/*
 * UserSamples.h
 *
 * GOLEM 2: user samples. WAV files from the SAMPLES folder on the SD card are
 * loaded into RAM at start-up and can be chosen as the oscillator waveform of
 * a voice (waveform values after "pwm", shown as s01, s02, ...).
 * /SAMPLES/1 ... /SAMPLES/7 belong to voice 1..7, files directly in /SAMPLES are shared.
 *
 * Copyright (C) 2012-2026 Erica Synths
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * This file is part of the LXR firmware. It is licensed under the GNU General
 * Public License version 3, with the additional permission and terms in
 * NOTICE.md. See LICENSE and NOTICE.md in the root of the repository.
 */

#ifndef USERSAMPLES_H_
#define USERSAMPLES_H_

#include <stdint.h>
#include "Soundengine/DSPAudio/Oscillator.h"

/** maximum number of sample files that are loaded (all folders together) */
#define USER_SAMPLE_MAX_FILES		64
/** number of voices with their own sample folder */
#define USER_SAMPLE_VOICES			7
/** RAM reserved for sample data, in 16 bit sample frames (256 KB = 2.97 s at 44.1 kHz) */
#define USER_SAMPLE_POOL_FRAMES		(128u*1024u)
/** fractional bits of the oscillator phase while a sample plays (phase>>14 = frame index) */
#define USER_SAMPLE_FRAC_BITS		14
/** the coarse tune value (on the default note) that plays a sample at its original speed */
#define USER_SAMPLE_ROOT_NOTE		60

typedef struct
{
	const int16_t*	data;		/**< mono 16 bit frames in the sample pool */
	uint32_t		length;		/**< number of frames */
	float			rateRatio;	/**< file sample rate / engine sample rate */
	char			name[9];	/**< 8.3 file name without extension */
	uint8_t			owner;		/**< 0 = shared (/SAMPLES), 1..7 = voice folder */
} UserSample;

/** Scan /SAMPLES/1../SAMPLES/7 and /SAMPLES on the mounted SD card and load the WAV files.
 *  Returns the number of samples that were loaded. Call once at start-up, before audio runs. */
uint8_t userSamples_loadFromSd(void);

/** number of loaded samples (all folders) */
uint8_t userSamples_getCount(void);

/** number of samples voice (0..6) can choose: its own folder plus the shared files */
uint8_t userSamples_getVoiceCount(uint8_t voice);

/** name (without extension) of entry idx in the list of voice (0..6), or 0 */
const char* userSamples_getVoiceName(uint8_t voice, uint8_t idx);

/** sample start (0..1) and length (0..1 of what is left after the start) of voice 0..6 */
void userSamples_setStart(uint8_t voice, float start);
void userSamples_setLength(uint8_t voice, float length);

/** restart a sample oscillator at the start point (does nothing for other waveforms) */
void userSamples_retrigger(OscInfo* osc);

/** calculate the phase increment of an oscillator playing a sample */
void userSamples_setFreq(OscInfo* osc, float currentFreq);

/** render a block of a one-shot sample oscillator. Silence when the sample is missing or finished. */
void userSamples_calcBlock(OscInfo* osc, int16_t* buf, const uint8_t size, const float gain);

#endif /* USERSAMPLES_H_ */
