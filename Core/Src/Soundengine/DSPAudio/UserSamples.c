/*
 * UserSamples.c
 *
 * GOLEM 2: user samples loaded from the SD card into RAM.
 *
 * - Folders on the SD card: /SAMPLES/1 ... /SAMPLES/7 hold the samples of voice 1..7,
 *   files directly in /SAMPLES are shared by all voices. *.WAV, 8.3 file names, sorted by name.
 * - The waveform list of a voice shows its own samples first, then the shared ones.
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

// per voice list of sample indices: the voice's own samples first, then the shared ones
static uint8_t voiceList[USER_SAMPLE_VOICES][USER_SAMPLE_MAX_FILES];
static uint8_t voiceListCount[USER_SAMPLE_VOICES];

// per voice start and length (0..1)
static float voiceStart[USER_SAMPLE_VOICES]		= {0,0,0,0,0,0,0};
static float voiceLength[USER_SAMPLE_VOICES]	= {1,1,1,1,1,1,1};

//-----------------------------------------------------------
static void userSamples_buildLists(void)
{
	for(uint8_t v=0; v<USER_SAMPLE_VOICES; v++)
	{
		uint8_t n = 0;
		// own folder first, then shared (samples are already sorted by name within a folder)
		for(uint8_t i=0; i<userSampleCount; i++)
			if(userSamples[i].owner == v+1) voiceList[v][n++] = i;
		for(uint8_t i=0; i<userSampleCount; i++)
			if(userSamples[i].owner == 0) voiceList[v][n++] = i;
		voiceListCount[v] = n;
	}
}
//-----------------------------------------------------------
uint8_t userSamples_getCount(void)
{
	return userSampleCount;
}
//-----------------------------------------------------------
uint8_t userSamples_getVoiceCount(uint8_t voice)
{
	if(voice >= USER_SAMPLE_VOICES) return 0;
	return voiceListCount[voice];
}
//-----------------------------------------------------------
const char* userSamples_getVoiceName(uint8_t voice, uint8_t idx)
{
	if(voice >= USER_SAMPLE_VOICES || idx >= voiceListCount[voice]) return 0;
	return userSamples[voiceList[voice][idx]].name;
}
//-----------------------------------------------------------
static const UserSample* userSamples_fromOsc(const OscInfo* osc)
{
	if(osc->waveform < NUM_OSC_WAVEFORMS) return 0;
	const uint8_t v = osc->sampleVoice < USER_SAMPLE_VOICES ? osc->sampleVoice : 0;
	const uint8_t idx = (uint8_t)(osc->waveform - NUM_OSC_WAVEFORMS);
	if(idx >= voiceListCount[v]) return 0;
	return &userSamples[voiceList[v][idx]];
}
//-----------------------------------------------------------
void userSamples_setStart(uint8_t voice, float start)
{
	if(voice < USER_SAMPLE_VOICES) voiceStart[voice] = start < 0.f ? 0.f : (start > 1.f ? 1.f : start);
}
//-----------------------------------------------------------
void userSamples_setLength(uint8_t voice, float length)
{
	if(voice < USER_SAMPLE_VOICES) voiceLength[voice] = length < 0.f ? 0.f : (length > 1.f ? 1.f : length);
}
//-----------------------------------------------------------
// first and end frame of the part of the sample that plays
static void userSamples_range(const OscInfo* osc, const UserSample* s, uint32_t* first, uint32_t* end)
{
	const uint8_t v = osc->sampleVoice < USER_SAMPLE_VOICES ? osc->sampleVoice : 0;
	const uint32_t last = s->length - 1;	// last frame we may interpolate from
	uint32_t f = (uint32_t)(voiceStart[v] * (float)last);
	if(f >= last) f = last - 1;
	// length is a fraction of what is left after the start point
	uint32_t e = f + 1 + (uint32_t)(voiceLength[v] * (float)(last - f - 1));
	if(e > last) e = last;
	*first = f;
	*end = e;
}
//-----------------------------------------------------------
void userSamples_retrigger(OscInfo* osc)
{
	const UserSample* s = userSamples_fromOsc(osc);
	if(!s) return;
	uint32_t first, end;
	userSamples_range(osc, s, &first, &end);
	osc->phase = first << USER_SAMPLE_FRAC_BITS;
}
//-----------------------------------------------------------
void userSamples_setFreq(OscInfo* osc, float currentFreq)
{
	const UserSample* s = userSamples_fromOsc(osc);
	if(!s)
	{
		osc->phaseInc = 0;
		return;
	}
	float speed = (currentFreq / MidiNoteFrequencies[USER_SAMPLE_ROOT_NOTE]) * s->rateRatio;
	if(speed < 0.f) speed = 0.f;
	if(speed > 32.f) speed = 32.f;
	osc->phaseInc = (uint32_t)(speed * (float)(1u<<USER_SAMPLE_FRAC_BITS));
}
//-----------------------------------------------------------
void userSamples_calcBlock(OscInfo* osc, int16_t* buf, const uint8_t size, const float gain)
{
	const UserSample* s = userSamples_fromOsc(osc);
	if(!s)
	{
		memset(buf, 0, size*sizeof(int16_t));
		osc->output = 0;
		return;
	}

	const int16_t* data = s->data;
	uint32_t first, end;
	userSamples_range(osc, s, &first, &end);
	const uint32_t fracMask = (1u<<USER_SAMPLE_FRAC_BITS) - 1;
	const float fracScale = 1.f / (float)(1u<<USER_SAMPLE_FRAC_BITS);
	// fade the last 2 ms so a shortened sample does not click when it stops
	const float fadeFrames = 0.002f * REAL_FS * s->rateRatio;

	uint32_t phase = osc->phase;
	for(uint8_t i=0; i<size; i++)
	{
		const uint32_t pos = phase >> USER_SAMPLE_FRAC_BITS;
		int16_t out;
		if(pos >= end)
		{
			// one shot finished: stay silent until the next trigger resets the phase
			out = 0;
		}
		else
		{
			const float frac = (float)(phase & fracMask) * fracScale;
			const float a = data[pos];
			const float b = data[pos+1];
			float y = a + (b - a) * frac;
			const float left = (float)(end - pos);
			if(left < fadeFrames) y *= left / fadeFrames;
			out = (int16_t)y;
			phase += osc->phaseInc;
		}
		osc->output = out;
		buf[i] = (int16_t)(out * gain);
	}
	osc->phase = phase;
}

//-----------------------------------------------------------
// loading
//-----------------------------------------------------------
#ifdef USER_SAMPLES_HOST_BUILD
// desktop renderer (tools/golem-render): add a sample that was already decoded.
// owner 0 = shared, 1..7 = voice folder
uint8_t userSamples_hostAdd(const int16_t* frames, uint32_t length, uint32_t rate, const char* name, uint8_t owner)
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
	s->owner = owner;
	strncpy(s->name, name, 8);
	s->name[8] = 0;
	userSamplePoolUsed += length;
	userSamples_buildLists();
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


/** read the sorted WAV file names of one folder. returns the number of names */
static uint8_t userSamples_scanFolder(const char* folder, char names[][13], uint8_t maxNames)
{
	uint8_t numNames = 0;
	DIR dir;
	FILINFO fno;
	if(f_opendir(&dir, folder) != FR_OK) return 0;
	while(numNames < maxNames)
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

	// sort by file name (insertion sort)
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
	return numNames;
}

uint8_t userSamples_loadFromSd(void)
{
	static char names[USER_SAMPLE_MAX_FILES][13];

	userSampleCount = 0;
	userSamplePoolUsed = 0;

	// voice folders 1..7 first, then the shared files in /SAMPLES
	const uint8_t order[USER_SAMPLE_VOICES+1] = {1,2,3,4,5,6,7,0};
	for(uint8_t k=0; k<sizeof(order); k++)
	{
		const uint8_t owner = order[k];
		char folder[16];
		strcpy(folder, "/SAMPLES");
		if(owner)
		{
			folder[8] = '/';
			folder[9] = (char)('0' + owner);
			folder[10] = 0;
		}
		const uint8_t numNames = userSamples_scanFolder(folder, names, (uint8_t)(USER_SAMPLE_MAX_FILES - userSampleCount));

		char path[32];
		for(uint8_t i=0; i<numNames; i++)
		{
			if(userSamplePoolUsed >= USER_SAMPLE_POOL_FRAMES) break;
			strcpy(path, folder);
			strcat(path, "/");
			strcat(path, names[i]);
			UserSample* s = &userSamples[userSampleCount];
			if(userSamples_loadWav(path, s))
			{
				// display name: file name without extension
				uint8_t c=0;
				for(; c<8 && names[i][c] && names[i][c] != '.'; c++) s->name[c] = names[i][c];
				s->name[c] = 0;
				s->owner = owner;
				userSampleCount++;
			}
		}
	}
	userSamples_buildLists();
	return userSampleCount;
}
#endif
