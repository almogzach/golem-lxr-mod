/*
 * UserSamples.c
 *
 * GOLEM 2: user samples loaded from the SD card into RAM.
 *
 * - Folder: /SAMPLES on the SD card, files *.WAV (8.3 file names, sorted by name).
 * - Formats: PCM 8, 16, 24 or 32 bit and 32 bit float, mono or stereo (mixed to mono),
 *   any sample rate (played back at the right speed).
 * - Up to USER_SAMPLE_MAX_FILES files and USER_SAMPLE_POOL_FRAMES frames in total
 *   (about 3 seconds at 44.1 kHz). A file that does not fit is cut at the end of the pool.
 * - Playback: one shot, restarted by every trigger. Coarse tune 60 on the default note is
 *   the original speed; the pitch envelope, CV and modulation change the speed like they
 *   change the pitch of the other waveforms. FM is not applied to samples.
 *
 * Copyright (C) 2012-2026 Erica Synths
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * This file is part of the LXR firmware. It is licensed under the GNU General
 * Public License version 3, with the additional permission and terms in
 * NOTICE.md. See LICENSE and NOTICE.md in the root of the repository.
 */

#include <string.h>
#include "Soundengine/DSPAudio/UserSamples.h"
#include "Soundengine/config.h"
#include "Soundengine/MIDI/MidiNoteNumbers.h"

#ifndef USER_SAMPLES_HOST_BUILD
#include "fatfs.h"
#endif

//-----------------------------------------------------------
// sample data lives in normal RAM (not DTCM), zeroed at start-up
static int16_t userSamplePool[USER_SAMPLE_POOL_FRAMES];
static UserSample userSamples[USER_SAMPLE_MAX_FILES];
static uint8_t userSampleCount = 0;
static uint32_t userSamplePoolUsed = 0;

//-----------------------------------------------------------
uint8_t userSamples_getCount(void)
{
	return userSampleCount;
}
//-----------------------------------------------------------
const char* userSamples_getName(uint8_t idx)
{
	if(idx >= userSampleCount) return 0;
	return userSamples[idx].name;
}
//-----------------------------------------------------------
int16_t userSamples_indexFromWaveform(uint8_t waveform)
{
	if(waveform < NUM_OSC_WAVEFORMS) return -1;
	const uint8_t idx = (uint8_t)(waveform - NUM_OSC_WAVEFORMS);
	if(idx >= userSampleCount) return -1;
	return idx;
}
//-----------------------------------------------------------
void userSamples_setFreq(OscInfo* osc, float currentFreq)
{
	const int16_t idx = userSamples_indexFromWaveform(osc->waveform);
	if(idx < 0)
	{
		osc->phaseInc = 0;
		return;
	}
	float speed = (currentFreq / MidiNoteFrequencies[USER_SAMPLE_ROOT_NOTE]) * userSamples[idx].rateRatio;
	if(speed < 0.f) speed = 0.f;
	if(speed > 32.f) speed = 32.f;
	osc->phaseInc = (uint32_t)(speed * (float)(1u<<USER_SAMPLE_FRAC_BITS));
}
//-----------------------------------------------------------
void userSamples_calcBlock(OscInfo* osc, int16_t* buf, const uint8_t size, const float gain)
{
	const int16_t idx = userSamples_indexFromWaveform(osc->waveform);
	if(idx < 0)
	{
		memset(buf, 0, size*sizeof(int16_t));
		osc->output = 0;
		return;
	}

	const int16_t* data = userSamples[idx].data;
	// the last frame index we may interpolate from
	const uint32_t lastFrame = userSamples[idx].length - 1;
	const uint32_t fracMask = (1u<<USER_SAMPLE_FRAC_BITS) - 1;
	const float fracScale = 1.f / (float)(1u<<USER_SAMPLE_FRAC_BITS);

	uint32_t phase = osc->phase;
	for(uint8_t i=0; i<size; i++)
	{
		const uint32_t pos = phase >> USER_SAMPLE_FRAC_BITS;
		int16_t out;
		if(pos >= lastFrame)
		{
			// one shot finished: stay silent until the next trigger resets the phase
			out = 0;
		}
		else
		{
			const float frac = (float)(phase & fracMask) * fracScale;
			const float a = data[pos];
			const float b = data[pos+1];
			out = (int16_t)(a + (b - a) * frac);
			phase += osc->phaseInc;
		}
		osc->output = out;
		buf[i] = (int16_t)(out * gain);
	}
	osc->phase = phase;
}

//-----------------------------------------------------------
// WAV loading
//-----------------------------------------------------------
#ifdef USER_SAMPLES_HOST_BUILD
// desktop renderer (tools/golem-render): add a sample that was already decoded
uint8_t userSamples_hostAdd(const int16_t* frames, uint32_t length, uint32_t rate, const char* name)
{
	if(userSampleCount >= USER_SAMPLE_MAX_FILES || length < 2) return 0;
	const uint32_t space = USER_SAMPLE_POOL_FRAMES - userSamplePoolUsed;
	if(length > space) length = space;
	if(length < 2) return 0;
	UserSample* s = &userSamples[userSampleCount++];
	memcpy(&userSamplePool[userSamplePoolUsed], frames, length*sizeof(int16_t));
	s->data = &userSamplePool[userSamplePoolUsed];
	s->length = length;
	s->rateRatio = (float)rate / REAL_FS;
	strncpy(s->name, name, 8);
	s->name[8] = 0;
	userSamplePoolUsed += length;
	return 1;
}
#else

static FIL userSampleFile;

static uint32_t rd32(const uint8_t* p) { return (uint32_t)p[0] | ((uint32_t)p[1]<<8) | ((uint32_t)p[2]<<16) | ((uint32_t)p[3]<<24); }
static uint16_t rd16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1]<<8)); }

/** convert one sample of the given format to 16 bit */
static int32_t userSamples_convert(const uint8_t* p, uint16_t bits, uint16_t format)
{
	switch(bits)
	{
	case 8:	 return ((int32_t)p[0] - 128) << 8;
	case 16: return (int16_t)rd16(p);
	case 24: return ((int32_t)(((uint32_t)p[0]<<8) | ((uint32_t)p[1]<<16) | ((uint32_t)p[2]<<24))) >> 16;
	case 32:
		if(format == 3)
		{
			float f;
			uint32_t u = rd32(p);
			memcpy(&f, &u, 4);
			if(f > 1.f) f = 1.f;
			if(f < -1.f) f = -1.f;
			return (int32_t)(f * 32767.f);
		}
		return ((int32_t)rd32(p)) >> 16;
	default:
		return 0;
	}
}

/** load one WAV file into the pool. returns 1 on success */
static uint8_t userSamples_loadWav(const char* path, UserSample* s)
{
	UINT br;
	uint8_t hdr[12];

	if(f_open(&userSampleFile, path, FA_OPEN_EXISTING | FA_READ) != FR_OK) return 0;

	uint8_t ok = 0;
	uint16_t format = 0, channels = 0, bits = 0;
	uint32_t rate = 0;

	if(f_read(&userSampleFile, hdr, 12, &br) != FR_OK || br != 12) goto done;
	if(memcmp(hdr, "RIFF", 4) || memcmp(&hdr[8], "WAVE", 4)) goto done;

	// walk the chunks
	while(1)
	{
		uint8_t ch[8];
		if(f_read(&userSampleFile, ch, 8, &br) != FR_OK || br != 8) goto done;
		const uint32_t chunkSize = rd32(&ch[4]);

		if(!memcmp(ch, "fmt ", 4))
		{
			uint8_t fmt[40];
			const UINT toRead = chunkSize < sizeof(fmt) ? chunkSize : sizeof(fmt);
			if(f_read(&userSampleFile, fmt, toRead, &br) != FR_OK || br != toRead || toRead < 16) goto done;
			format = rd16(&fmt[0]);
			channels = rd16(&fmt[2]);
			rate = rd32(&fmt[4]);
			bits = rd16(&fmt[14]);
			// WAVE_FORMAT_EXTENSIBLE: the real format is the first 2 bytes of the sub format GUID
			if(format == 0xFFFE && toRead >= 26) format = rd16(&fmt[24]);
			// skip the rest of the chunk (chunks are word aligned)
			if(f_lseek(&userSampleFile, f_tell(&userSampleFile) + (chunkSize - toRead) + (chunkSize & 1)) != FR_OK) goto done;
		}
		else if(!memcmp(ch, "data", 4))
		{
			if((format != 1 && format != 3) || channels == 0 || channels > 8 || rate == 0) goto done;
			if(bits != 8 && bits != 16 && bits != 24 && bits != 32) goto done;
			if(format == 3 && bits != 32) goto done;

			const uint32_t frameBytes = (uint32_t)channels * (bits/8);
			uint32_t frames = chunkSize / frameBytes;
			const uint32_t space = USER_SAMPLE_POOL_FRAMES - userSamplePoolUsed;
			if(frames > space) frames = space;
			if(frames < 2) goto done;

			int16_t* dst = &userSamplePool[userSamplePoolUsed];
			uint8_t buf[512];
			const uint32_t framesPerRead = sizeof(buf) / frameBytes;
			uint32_t got = 0;
			while(got < frames)
			{
				uint32_t n = frames - got;
				if(n > framesPerRead) n = framesPerRead;
				if(f_read(&userSampleFile, buf, n*frameBytes, &br) != FR_OK) goto done;
				n = br / frameBytes;
				if(n == 0) break;
				for(uint32_t f=0; f<n; f++)
				{
					int32_t sum = 0;
					const uint8_t* p = &buf[f*frameBytes];
					for(uint16_t c=0; c<channels; c++)
					{
						sum += userSamples_convert(p, bits, format);
						p += bits/8;
					}
					sum /= channels;
					if(sum > 32767) sum = 32767;
					if(sum < -32768) sum = -32768;
					dst[got+f] = (int16_t)sum;
				}
				got += n;
			}
			if(got < 2) goto done;

			s->data = dst;
			s->length = got;
			s->rateRatio = (float)rate / REAL_FS;
			userSamplePoolUsed += got;
			ok = 1;
			goto done;
		}
		else
		{
			// skip unknown chunk
			if(f_lseek(&userSampleFile, f_tell(&userSampleFile) + chunkSize + (chunkSize & 1)) != FR_OK) goto done;
		}
		if(f_eof(&userSampleFile)) goto done;
	}

done:
	f_close(&userSampleFile);
	return ok;
}

static uint8_t userSamples_isWav(const char* name)
{
	const char* dot = strrchr(name, '.');
	if(!dot) return 0;
	return (dot[1]=='W' || dot[1]=='w') && (dot[2]=='A' || dot[2]=='a') && (dot[3]=='V' || dot[3]=='v') && dot[4]==0;
}

uint8_t userSamples_loadFromSd(void)
{
	static char names[USER_SAMPLE_MAX_FILES][13];
	uint8_t numNames = 0;

	userSampleCount = 0;
	userSamplePoolUsed = 0;

	DIR dir;
	FILINFO fno;
	if(f_opendir(&dir, "/SAMPLES") != FR_OK) return 0;
	while(numNames < USER_SAMPLE_MAX_FILES)
	{
		if(f_readdir(&dir, &fno) != FR_OK || fno.fname[0] == 0) break;
		if(fno.fattrib & (AM_DIR | AM_HID | AM_SYS)) continue;
		if(fno.fname[0] == '.' || fno.fname[0] == '_') continue; // macOS "._" resource files
		if(!userSamples_isWav(fno.fname)) continue;
		memcpy(names[numNames], fno.fname, 13);	// 8.3 name incl. terminator
		names[numNames][12] = 0;
		numNames++;
	}
	f_closedir(&dir);

	// sort by file name (insertion sort, at most 32 entries)
	for(uint8_t i=1; i<numNames; i++)
	{
		char tmp[13];
		memcpy(tmp, names[i], 13);
		int8_t j = (int8_t)(i - 1);
		while(j >= 0 && strcmp(names[j], tmp) > 0)
		{
			memcpy(names[j+1], names[j], 13);
			j--;
		}
		memcpy(names[j+1], tmp, 13);
	}

	char path[24];
	for(uint8_t i=0; i<numNames; i++)
	{
		strcpy(path, "/SAMPLES/");
		strcat(path, names[i]);
		UserSample* s = &userSamples[userSampleCount];
		if(userSamples_loadWav(path, s))
		{
			// display name: file name without extension
			uint8_t k=0;
			for(; k<8 && names[i][k] && names[i][k] != '.'; k++) s->name[k] = names[i][k];
			s->name[k] = 0;
			userSampleCount++;
		}
		if(userSamplePoolUsed >= USER_SAMPLE_POOL_FRAMES) break;
	}
	return userSampleCount;
}
#endif
