/*
 * UserSamples.h
 *
 * GOLEM 2: user samples. WAV files from the SAMPLES folder on the SD card are
 * loaded into RAM at start-up and can be chosen as the oscillator waveform of
 * any voice (waveform values after "pwm", shown as s01, s02, ...).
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

/** maximum number of sample files that are loaded */
#define USER_SAMPLE_MAX_FILES		32
/** RAM reserved for sample data, in 16 bit sample frames (256 KB = 2.97 s at 44.1 kHz) */
#define USER_SAMPLE_POOL_FRAMES		(128u*1024u)
/** fractional bits of the oscillator phase while a sample plays (phase>>15 = frame index) */
#define USER_SAMPLE_FRAC_BITS		15
/** the coarse tune value (on the default note) that plays a sample at its original speed */
#define USER_SAMPLE_ROOT_NOTE		60

typedef struct
{
	const int16_t*	data;		/**< mono 16 bit frames in the sample pool */
	uint32_t		length;		/**< number of frames */
	float			rateRatio;	/**< file sample rate / engine sample rate */
	char			name[9];	/**< 8.3 file name without extension */
} UserSample;

/** Scan /SAMPLES on the mounted SD card and load the WAV files (sorted by file name).
 *  Returns the number of samples that were loaded. Call once at start-up, before audio runs. */
uint8_t userSamples_loadFromSd(void);

/** number of loaded samples */
uint8_t userSamples_getCount(void);

/** name (without extension) of sample idx, or 0 */
const char* userSamples_getName(uint8_t idx);

/** oscillator waveform value -> sample index, or -1 if the waveform is not a loaded sample */
int16_t userSamples_indexFromWaveform(uint8_t waveform);

/** calculate the phase increment of an oscillator playing a sample */
void userSamples_setFreq(OscInfo* osc, float currentFreq);

/** render a block of a one-shot sample oscillator. Silence when the sample is missing or finished. */
void userSamples_calcBlock(OscInfo* osc, int16_t* buf, const uint8_t size, const float gain);

#endif /* USERSAMPLES_H_ */
