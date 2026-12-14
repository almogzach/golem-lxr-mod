/*
 * UserSamples.h
 *
 * GOLEM 2: user samples. WAV files from the SAMPLES folder on the SD card are
 * kept in the free flash (copied when the card changes) and RAM at start-up and can be chosen as the oscillator waveform of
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
/** RAM reserved for sample data that does not fit in flash, in 16 bit frames (256 KB = 2.97 s at 44.1 kHz).
 *  The flash area (sectors 6 and 7) holds another 256k frames (5.9 s). */
#define USER_SAMPLE_POOL_FRAMES		(128u*1024u)
/** fractional bits of the oscillator phase while a sample plays (phase>>13 = frame index; 32 bit phase allows samples up to 512k frames) */
#define USER_SAMPLE_FRAC_BITS		13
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
 *  When the files changed since the last start, they are first copied into the free flash
 *  (progress is called with 0..100 during that copy, it may be 0). Returns the number of
 *  samples that were loaded. Call once at start-up, before audio runs. */
uint8_t userSamples_loadFromSd(void (*progress)(uint8_t percent));

/** number of samples that are loaded and can play (all folders) */
uint8_t userSamples_getCount(void);

/** number of sample files found on the card (up to USER_SAMPLE_MAX_FILES). Every file keeps its
 *  place in the voice lists; a file that did not fit in memory is a silent entry. */
uint8_t userSamples_getFileCount(void);

/** where the samples are kept, for the start-up screen */
enum
{
	USER_SAMPLES_NONE = 0,			/**< no sample files on the card */
	USER_SAMPLES_FLASH,				/**< in flash (and RAM for what does not fit) */
	USER_SAMPLES_RAM_ONLY,			/**< this chip has no free flash area: RAM only (about 3 s) */
	USER_SAMPLES_RAM_FLASH_ERROR	/**< writing the flash failed: RAM only (about 3 s) */
};
uint8_t userSamples_getStorage(void);

/** number of samples voice (0..6) can choose: its own folder plus the shared files */
uint8_t userSamples_getVoiceCount(uint8_t voice);

/** name (without extension) of entry idx in the list of voice (0..6), or 0 */
const char* userSamples_getVoiceName(uint8_t voice, uint8_t idx);

/** 1 if entry idx of the list of voice (0..6) is loaded and can play */
uint8_t userSamples_isVoiceSampleLoaded(uint8_t voice, uint8_t idx);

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
