/*
 * UserSamples.c
 *
 * GOLEM 2: user samples loaded from the SD card into the free flash and RAM.
 *
 * - Folders on the SD card: /SAMPLES/1 ... /SAMPLES/7 hold the samples of voice 1..7,
 *   files directly in /SAMPLES are shared by all voices. *.WAV, 8.3 file names, sorted by name.
 * - The waveform list of a voice shows its own samples first, then the shared ones.
 * - Formats: PCM 8, 16, 24 or 32 bit and 32 bit float, mono or stereo (mixed to mono),
 *   any sample rate (played back at the right speed).
 * - Storage: the samples are copied into the unused flash sectors 6 and 7 (512 KB, about
 *   5.9 s at 44.1 kHz). That only happens when the files on the card changed (a signature of
 *   the file list, sizes and dates is kept in flash); otherwise the samples are used straight
 *   from flash. What does not fit in flash goes into a RAM pool (USER_SAMPLE_POOL_FRAMES,
 *   about 3 s). A file that fits neither is cut short. Up to USER_SAMPLE_MAX_FILES files.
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
	uint8_t n = 0;
	for(uint8_t i=0; i<userSampleCount; i++) n += userSamples[i].length >= 2;
	return n;
}
//-----------------------------------------------------------
uint8_t userSamples_getFileCount(void)
{
	return userSampleCount;
}
//-----------------------------------------------------------
static uint8_t userSamplesStorage = USER_SAMPLES_NONE;
uint8_t userSamples_getStorage(void)
{
	return userSamplesStorage;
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
uint8_t userSamples_isVoiceSampleLoaded(uint8_t voice, uint8_t idx)
{
	if(voice >= USER_SAMPLE_VOICES || idx >= voiceListCount[voice]) return 0;
	return userSamples[voiceList[voice][idx]].length >= 2;
}
//-----------------------------------------------------------
static const UserSample* userSamples_fromOsc(const OscInfo* osc)
{
	if(osc->waveform < NUM_OSC_WAVEFORMS) return 0;
	const uint8_t v = osc->sampleVoice < USER_SAMPLE_VOICES ? osc->sampleVoice : 0;
	const uint8_t idx = (uint8_t)(osc->waveform - NUM_OSC_WAVEFORMS);
	if(idx >= voiceListCount[v]) return 0;
	const UserSample* s = &userSamples[voiceList[v][idx]];
	return s->length >= 2 ? s : 0;	// a file that did not fit in memory keeps its place but is silent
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

//-----------------------------------------------------------
// flash storage (sectors 6 and 7 of the 1 MB single bank flash)
//-----------------------------------------------------------
#define USER_SAMPLE_FLASH_ADDR		0x08080000u
#define USER_SAMPLE_FLASH_SIZE		(512u*1024u)
#define USER_SAMPLE_FLASH_HEADER	4096u		// the table at the start of the area
#define USER_SAMPLE_FLASH_MAGIC		0x504D5347u	// "GSMP"
#define USER_SAMPLE_FLASH_VERSION	1u

typedef struct
{
	char		name[9];
	uint8_t		owner;
	uint8_t		pad[2];
	uint32_t	fileIndex;	// position in the sorted list of all files
	uint32_t	offset;		// byte offset from the start of the flash area
	uint32_t	length;		// frames
	float		rateRatio;
} FlashEntry;

typedef struct
{
	uint32_t	magic;
	uint32_t	version;
	uint32_t	signature;
	uint32_t	count;
	FlashEntry	entry[USER_SAMPLE_MAX_FILES];
	uint32_t	ramFrames[USER_SAMPLE_MAX_FILES];	// frames of each file that go into the RAM pool
	uint32_t	check;		// signature ^ count ^ magic, written last together with the rest
} FlashHeader;

_Static_assert(sizeof(FlashHeader) <= USER_SAMPLE_FLASH_HEADER, "flash sample table too big");

#ifdef USER_SAMPLES_FLASH_EMULATION
// tools/golem-render/sdtest: flash emulated in RAM
uint8_t userSamples_fakeFlash[USER_SAMPLE_FLASH_SIZE];
uint32_t userSamples_flashEraseCount = 0;
uint8_t userSamples_testNoFlash = 0;		// test: chip without usable flash area
uint8_t userSamples_testFlashFails = 0;		// test: erasing fails
static uint8_t flash_available(void) { return !userSamples_testNoFlash; }
static const uint8_t* flash_base(void) { return userSamples_fakeFlash; }
static uint8_t flash_erase(void)
{
	if(userSamples_testFlashFails) return 0;
	memset(userSamples_fakeFlash, 0xff, sizeof(userSamples_fakeFlash));
	userSamples_flashEraseCount++;
	return 1;
}
static uint8_t flash_program(uint32_t offset, const uint32_t* words, uint32_t n)
{
	for(uint32_t i=0;i<n;i++)
	{
		uint32_t old;
		memcpy(&old, &userSamples_fakeFlash[offset + 4*i], 4);
		const uint32_t v = old & words[i];	// flash can only clear bits
		memcpy(&userSamples_fakeFlash[offset + 4*i], &v, 4);
	}
	return 1;
}
static void flash_done(void) {}
const UserSample* userSamples_testGet(uint8_t i) { return i < userSampleCount ? &userSamples[i] : 0; }
const uint8_t* userSamples_testFlashBase(void) { return userSamples_fakeFlash; }
#else
#include "stm32f7xx_hal.h"
// The samples use 512 KB at 0x08080000, just above the 480 KB the firmware may use.
// Which sectors that is depends on the chip's flash size and on its single/dual bank setting
// (option bit nDBANK), so it is worked out at run time:
//   1 MB single bank: sectors 6-7 (256 KB each)    1 MB dual bank: bank 2 = sectors 12-19
//   2 MB single bank: sectors 6-7 (256 KB each)    2 MB dual bank: sectors 8-11 (128 KB each)
static uint8_t flash_sectors(uint32_t* first, uint32_t* count)
{
	const uint16_t sizeKb = *(const uint16_t*)FLASHSIZE_BASE;
	const uint8_t dual = !(FLASH->OPTCR & FLASH_OPTCR_nDBANK);
	if(sizeKb == 1024 && !dual)	{ *first = FLASH_SECTOR_6;  *count = 2; return 1; }
	if(sizeKb == 1024 && dual)	{ *first = FLASH_SECTOR_12; *count = 8; return 1; }
	if(sizeKb == 2048 && !dual)	{ *first = FLASH_SECTOR_6;  *count = 2; return 1; }
	if(sizeKb == 2048 && dual)	{ *first = FLASH_SECTOR_8;  *count = 4; return 1; }
	return 0;
}
static uint8_t flash_available(void)
{
	uint32_t first, count;
	return flash_sectors(&first, &count);
}
static const uint8_t* flash_base(void) { return (const uint8_t*)USER_SAMPLE_FLASH_ADDR; }
static uint8_t flash_erase(void)
{
	FLASH_EraseInitTypeDef e;
	uint32_t err = 0;
	memset(&e, 0, sizeof(e));
	e.TypeErase		= FLASH_TYPEERASE_SECTORS;
	if(!flash_sectors(&e.Sector, &e.NbSectors)) return 0;
	e.VoltageRange	= FLASH_VOLTAGE_RANGE_3;
	HAL_FLASH_Unlock();
	__HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_OPERR | FLASH_FLAG_WRPERR | FLASH_FLAG_PGAERR | FLASH_FLAG_PGPERR | FLASH_FLAG_ERSERR);
	const HAL_StatusTypeDef res = HAL_FLASHEx_Erase(&e, &err);
	if((res != HAL_OK) || (err != 0xFFFFFFFFu)) return 0;
	// check that the area really is erased
	SCB_InvalidateDCache_by_Addr((uint32_t*)USER_SAMPLE_FLASH_ADDR, USER_SAMPLE_FLASH_SIZE);
	const uint32_t* w = (const uint32_t*)USER_SAMPLE_FLASH_ADDR;
	for(uint32_t i=0; i<USER_SAMPLE_FLASH_SIZE/4; i++) if(w[i] != 0xFFFFFFFFu) return 0;
	return 1;
}
static uint8_t flash_program(uint32_t offset, const uint32_t* words, uint32_t n)
{
	for(uint32_t i=0;i<n;i++)
	{
		if(HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, USER_SAMPLE_FLASH_ADDR + offset + 4*i, words[i]) != HAL_OK) return 0;
	}
	return 1;
}
static void flash_done(void)
{
	HAL_FLASH_Lock();
	// the data cache may still hold the erased contents
	SCB_InvalidateDCache_by_Addr((uint32_t*)USER_SAMPLE_FLASH_ADDR, USER_SAMPLE_FLASH_SIZE);
}
#endif

//-----------------------------------------------------------
// WAV files
//-----------------------------------------------------------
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


typedef struct
{
	uint16_t format, channels, bits;
	uint32_t rate;
	uint32_t frames;	// frames in the data chunk
} WavInfo;

/** open a WAV file and stop at the start of its data. returns 1 if the format is supported */
static uint8_t wav_open(const char* path, WavInfo* w)
{
	UINT br;
	uint8_t hdr[12];
	memset(w, 0, sizeof(*w));

	if(f_open(&userSampleFile, path, FA_OPEN_EXISTING | FA_READ) != FR_OK) return 0;
	if(f_read(&userSampleFile, hdr, 12, &br) != FR_OK || br != 12) goto fail;
	if(memcmp(hdr, "RIFF", 4) || memcmp(&hdr[8], "WAVE", 4)) goto fail;

	while(1)
	{
		uint8_t ch[8];
		if(f_read(&userSampleFile, ch, 8, &br) != FR_OK || br != 8) goto fail;
		const uint32_t chunkSize = rd32(&ch[4]);

		if(!memcmp(ch, "fmt ", 4))
		{
			uint8_t fmt[40];
			const UINT toRead = chunkSize < sizeof(fmt) ? chunkSize : sizeof(fmt);
			if(f_read(&userSampleFile, fmt, toRead, &br) != FR_OK || br != toRead || toRead < 16) goto fail;
			w->format = rd16(&fmt[0]);
			w->channels = rd16(&fmt[2]);
			w->rate = rd32(&fmt[4]);
			w->bits = rd16(&fmt[14]);
			// WAVE_FORMAT_EXTENSIBLE: the real format is the first 2 bytes of the sub format GUID
			if(w->format == 0xFFFE && toRead >= 26) w->format = rd16(&fmt[24]);
			// skip the rest of the chunk (chunks are word aligned)
			if(f_lseek(&userSampleFile, f_tell(&userSampleFile) + (chunkSize - toRead) + (chunkSize & 1)) != FR_OK) goto fail;
		}
		else if(!memcmp(ch, "data", 4))
		{
			if((w->format != 1 && w->format != 3) || w->channels == 0 || w->channels > 8 || w->rate == 0) goto fail;
			if(w->bits != 8 && w->bits != 16 && w->bits != 24 && w->bits != 32) goto fail;
			if(w->format == 3 && w->bits != 32) goto fail;
			w->frames = chunkSize / ((uint32_t)w->channels * (w->bits/8));
			if(w->frames < 2) goto fail;
			return 1;
		}
		else
		{
			if(f_lseek(&userSampleFile, f_tell(&userSampleFile) + chunkSize + (chunkSize & 1)) != FR_OK) goto fail;
		}
		if(f_eof(&userSampleFile)) goto fail;
	}
fail:
	f_close(&userSampleFile);
	return 0;
}

/** where decoded frames go */
typedef struct
{
	uint8_t		toFlash;
	int16_t*	ram;		// RAM destination
	uint32_t	flashOffset;// flash destination (byte offset in the area, 4 aligned)
	uint32_t	staged[128];// flash: frames are programmed 2 per word
	uint32_t	stagedFrames;
	uint32_t	written;	// frames
	uint8_t		ok;
} Sink;

static void sink_flushFlash(Sink* k, uint8_t final)
{
	uint32_t words = k->stagedFrames / 2;
	if(final && (k->stagedFrames & 1)) words++;	// last odd frame, padded with 0
	if(words == 0) return;
	if(!flash_program(k->flashOffset, k->staged, words)) k->ok = 0;
	k->flashOffset += words*4;
	k->stagedFrames = 0;
	memset(k->staged, 0, sizeof(k->staged));
}

static void sink_put(Sink* k, int16_t v)
{
	if(k->toFlash)
	{
		uint16_t* h = (uint16_t*)k->staged;
		h[k->stagedFrames++] = (uint16_t)v;
		if(k->stagedFrames == 2*128) sink_flushFlash(k, 0);
	}
	else
	{
		k->ram[k->written] = v;
	}
	k->written++;
}

/** decode up to maxFrames frames of the open file into the sink, then close the file */
static uint32_t wav_decode(const WavInfo* w, uint32_t maxFrames, Sink* k)
{
	UINT br;
	const uint32_t frameBytes = (uint32_t)w->channels * (w->bits/8);
	uint32_t frames = w->frames < maxFrames ? w->frames : maxFrames;
	uint8_t buf[512];
	const uint32_t framesPerRead = sizeof(buf) / frameBytes;
	uint32_t got = 0;
	while(got < frames)
	{
		uint32_t n = frames - got;
		if(n > framesPerRead) n = framesPerRead;
		if(f_read(&userSampleFile, buf, n*frameBytes, &br) != FR_OK) break;
		n = br / frameBytes;
		if(n == 0) break;
		for(uint32_t f=0; f<n; f++)
		{
			int32_t sum = 0;
			const uint8_t* p = &buf[f*frameBytes];
			for(uint16_t c=0; c<w->channels; c++)
			{
				sum += userSamples_convert(p, w->bits, w->format);
				p += w->bits/8;
			}
			sum /= w->channels;
			if(sum > 32767) sum = 32767;
			if(sum < -32768) sum = -32768;
			sink_put(k, (int16_t)sum);
		}
		got += n;
	}
	if(k->toFlash) sink_flushFlash(k, 1);
	f_close(&userSampleFile);
	return got;
}

static uint8_t userSamples_isWav(const char* name)
{
	const char* dot = strrchr(name, '.');
	if(!dot) return 0;
	return (dot[1]=='W' || dot[1]=='w') && (dot[2]=='A' || dot[2]=='a') && (dot[3]=='V' || dot[3]=='v') && dot[4]==0;
}



//-----------------------------------------------------------
// the list of files on the card
//-----------------------------------------------------------
typedef struct
{
	char		name[13];	// 8.3 file name
	uint8_t		owner;		// 0 = /SAMPLES, 1..7 = /SAMPLES/1..7
	uint32_t	size;
	uint16_t	date, time;
} SampleFile;

static SampleFile sampleFiles[USER_SAMPLE_MAX_FILES];
static uint8_t numSampleFiles;

static void userSamples_folderName(uint8_t owner, char* folder)
{
	strcpy(folder, "/SAMPLES");
	if(owner)
	{
		folder[8] = '/';
		folder[9] = (char)('0' + owner);
		folder[10] = 0;
	}
}

/** add the sorted WAV files of one folder to sampleFiles */
static void userSamples_scanFolder(uint8_t owner)
{
	char folder[16];
	userSamples_folderName(owner, folder);
	const uint8_t first = numSampleFiles;
	DIR dir;
	FILINFO fno;
	if(f_opendir(&dir, folder) != FR_OK) return;
	while(numSampleFiles < USER_SAMPLE_MAX_FILES)
	{
		if(f_readdir(&dir, &fno) != FR_OK || fno.fname[0] == 0) break;
		if(fno.fattrib & (AM_DIR | AM_HID | AM_SYS)) continue;
		if(fno.fname[0] == '.' || fno.fname[0] == '_') continue; // macOS "._" resource files
		if(!userSamples_isWav(fno.fname)) continue;
		SampleFile* f = &sampleFiles[numSampleFiles++];
		memcpy(f->name, fno.fname, 13);	// 8.3 name incl. terminator
		f->name[12] = 0;
		f->owner = owner;
		f->size = (uint32_t)fno.fsize;
		f->date = fno.fdate;
		f->time = fno.ftime;
	}
	f_closedir(&dir);

	// sort this folder by file name (insertion sort)
	for(uint8_t i=first+1; i<numSampleFiles; i++)
	{
		SampleFile tmp = sampleFiles[i];
		int16_t j = (int16_t)i - 1;
		while(j >= first && strcmp(sampleFiles[j].name, tmp.name) > 0)
		{
			sampleFiles[j+1] = sampleFiles[j];
			j--;
		}
		sampleFiles[j+1] = tmp;
	}
}

static uint32_t fnv(uint32_t h, const void* data, uint32_t n)
{
	const uint8_t* p = (const uint8_t*)data;
	for(uint32_t i=0;i<n;i++) { h ^= p[i]; h *= 16777619u; }
	return h;
}

/** changes when any file is added, removed, renamed, moved or rewritten */
static uint32_t userSamples_signature(void)
{
	uint32_t h = 2166136261u;
	const uint32_t version = USER_SAMPLE_FLASH_VERSION;
	h = fnv(h, &version, 4);
	for(uint8_t i=0;i<numSampleFiles;i++)
	{
		const SampleFile* f = &sampleFiles[i];
		h = fnv(h, f->name, strlen(f->name));
		h = fnv(h, &f->owner, 1);
		h = fnv(h, &f->size, 4);
		h = fnv(h, &f->date, 2);
		h = fnv(h, &f->time, 2);
	}
	return h ? h : 1;
}

static void userSamples_setName(UserSample* s, const char* fileName)
{
	uint8_t c=0;
	for(; c<8 && fileName[c] && fileName[c] != '.'; c++) s->name[c] = fileName[c];
	s->name[c] = 0;
}

/** load a file into the RAM pool. returns 1 on success */
static uint8_t userSamples_loadToRam(uint8_t fileIdx, UserSample* s, uint32_t maxFrames)
{
	const SampleFile* f = &sampleFiles[fileIdx];
	char path[32];
	userSamples_folderName(f->owner, path);
	strcat(path, "/");
	strcat(path, f->name);
	WavInfo w;
	if(!wav_open(path, &w)) return 0;
	uint32_t space = USER_SAMPLE_POOL_FRAMES - userSamplePoolUsed;
	if(space > maxFrames) space = maxFrames;
	if(space < 2) { f_close(&userSampleFile); return 0; }
	Sink k;
	memset(&k, 0, sizeof(k));
	k.ram = &userSamplePool[userSamplePoolUsed];
	k.ok = 1;
	const uint32_t got = wav_decode(&w, space, &k);
	if(got < 2) return 0;
	s->data = k.ram;
	s->length = got;
	s->rateRatio = (float)w.rate / REAL_FS;
	s->owner = f->owner;
	userSamples_setName(s, f->name);
	userSamplePoolUsed += got;
	return 1;
}

//-----------------------------------------------------------
// where each file goes: frames in flash and frames in RAM (0 = not there)
static uint32_t planFlash[USER_SAMPLE_MAX_FILES];
static uint32_t planRam[USER_SAMPLE_MAX_FILES];

static void userSamples_path(uint8_t fileIdx, char* path)
{
	userSamples_folderName(sampleFiles[fileIdx].owner, path);
	strcat(path, "/");
	strcat(path, sampleFiles[fileIdx].name);
}

/** Decide where the files go. Whole files first (flash, then RAM), in load order; files that fit
 *  nowhere completely are then cut to the bigger space that is left. */
static void userSamples_plan(uint32_t flashFrames)
{
	uint32_t frames[USER_SAMPLE_MAX_FILES];
	for(uint8_t i=0; i<numSampleFiles; i++)
	{
		char path[32];
		WavInfo w;
		userSamples_path(i, path);
		frames[i] = 0;
		if(wav_open(path, &w)) { frames[i] = w.frames; f_close(&userSampleFile); }
		planFlash[i] = planRam[i] = 0;
	}
	// placement order: the shared files first (every voice can use them), then the voice folders
	// taking turns (first file of each voice, then the second of each ...), so when memory runs
	// out no voice loses all of its samples
	uint8_t order[USER_SAMPLE_MAX_FILES];
	uint8_t n = 0;
	for(uint8_t i=0; i<numSampleFiles; i++) if(sampleFiles[i].owner == 0) order[n++] = i;
	for(uint8_t round=0; n<numSampleFiles; round++)
	{
		for(uint8_t v=1; v<=USER_SAMPLE_VOICES; v++)
		{
			uint8_t k = 0;
			for(uint8_t i=0; i<numSampleFiles; i++)
			{
				if(sampleFiles[i].owner != v) continue;
				if(k++ == round) { order[n++] = i; break; }
			}
		}
	}

	uint32_t flashFree = flashFrames;
	uint32_t ramFree = USER_SAMPLE_POOL_FRAMES;
	uint8_t leftover[USER_SAMPLE_MAX_FILES];
	for(uint8_t j=0; j<numSampleFiles; j++)
	{
		const uint8_t i = order[j];
		leftover[i] = 0;
		// flash data is programmed 2 frames per word: an odd length uses one more frame
		const uint32_t inFlash = (frames[i] + 1) & ~1u;
		if(frames[i] < 2) continue;
		if(inFlash <= flashFree)		{ planFlash[i] = frames[i]; flashFree -= inFlash; }
		else if(frames[i] <= ramFree)	{ planRam[i] = frames[i]; ramFree -= frames[i]; }
		else leftover[i] = 1;
	}
	for(uint8_t j=0; j<numSampleFiles; j++)
	{
		const uint8_t i = order[j];
		if(!leftover[i]) continue;
		if(flashFree >= ramFree && flashFree >= 2)	{ planFlash[i] = flashFree & ~1u; flashFree = 0; }
		else if(ramFree >= 2)						{ planRam[i] = ramFree; ramFree = 0; }
	}
}

static uint8_t userSamples_flashValid(const FlashHeader* h, uint32_t sig)
{
	return (h->magic == USER_SAMPLE_FLASH_MAGIC) && (h->version == USER_SAMPLE_FLASH_VERSION)
			&& (h->signature == sig) && (h->count <= USER_SAMPLE_MAX_FILES)
			&& (h->check == (h->signature ^ h->count ^ h->magic));
}

//-----------------------------------------------------------
uint8_t userSamples_loadFromSd(void (*progress)(uint8_t percent))
{
	userSampleCount = 0;
	userSamplePoolUsed = 0;
	numSampleFiles = 0;

	// voice folders 1..7 first, then the shared files in /SAMPLES
	for(uint8_t owner=1; owner<=USER_SAMPLE_VOICES; owner++) userSamples_scanFolder(owner);
	userSamples_scanFolder(0);

	uint8_t inFlash[USER_SAMPLE_MAX_FILES];
	memset(inFlash, 0, sizeof(inFlash));
	const FlashHeader* stored = (const FlashHeader*)flash_base();
	uint8_t useFlash = 0;

	if(flash_available() && numSampleFiles)
	{
		const uint32_t sig = userSamples_signature();
		if(!userSamples_flashValid(stored, sig))
		{
			// the card changed: copy the samples into flash
			static FlashHeader hdr;	// too big for the stack
			memset(&hdr, 0, sizeof(hdr));
			userSamples_plan((USER_SAMPLE_FLASH_SIZE - USER_SAMPLE_FLASH_HEADER) / 2);
			uint8_t ok = flash_erase();
			uint32_t offset = USER_SAMPLE_FLASH_HEADER;
			for(uint8_t i=0; ok && i<numSampleFiles; i++)
			{
				hdr.ramFrames[i] = planRam[i];
				if(!planFlash[i]) continue;
				if(progress) progress((uint8_t)(i*100/numSampleFiles));
				char path[32];
				WavInfo w;
				userSamples_path(i, path);
				if(!wav_open(path, &w)) continue;
				Sink k;
				memset(&k, 0, sizeof(k));
				k.toFlash = 1;
				k.flashOffset = offset;
				k.ok = 1;
				const uint32_t got = wav_decode(&w, planFlash[i], &k);
				if(!k.ok) { ok = 0; break; }
				if(got < 2) continue;
				FlashEntry* e = &hdr.entry[hdr.count++];
				memset(e->name, 0, sizeof(e->name));
				for(uint8_t c=0; c<8 && sampleFiles[i].name[c] && sampleFiles[i].name[c] != '.'; c++) e->name[c] = sampleFiles[i].name[c];
				e->owner = sampleFiles[i].owner;
				e->fileIndex = i;
				e->offset = offset;
				e->length = got;
				e->rateRatio = (float)w.rate / REAL_FS;
				offset = k.flashOffset;
			}
			if(ok)
			{
				// the table goes in last, so a copy that was cut short (power off) is never used
				hdr.magic = USER_SAMPLE_FLASH_MAGIC;
				hdr.version = USER_SAMPLE_FLASH_VERSION;
				hdr.signature = sig;
				hdr.check = hdr.signature ^ hdr.count ^ hdr.magic;
				flash_program(0, (const uint32_t*)&hdr, (sizeof(hdr)+3)/4);
			}
			flash_done();
			if(progress) progress(100);
		}
		if(userSamples_flashValid(stored, sig))
		{
			useFlash = 1;
			for(uint32_t i=0; i<stored->count; i++)
			{
				if(stored->entry[i].fileIndex < numSampleFiles) inFlash[stored->entry[i].fileIndex] = (uint8_t)(i+1);
			}
			for(uint8_t i=0; i<numSampleFiles; i++) planRam[i] = stored->ramFrames[i];
		}
	}
	if(!useFlash)
	{
		// no flash (other chip layout, or writing failed): RAM only
		userSamples_plan(0);
		userSamplesStorage = numSampleFiles ? (flash_available() ? USER_SAMPLES_RAM_FLASH_ERROR : USER_SAMPLES_RAM_ONLY) : USER_SAMPLES_NONE;
	}
	else
	{
		userSamplesStorage = USER_SAMPLES_FLASH;
	}

	// sample table, one entry per file in list order, so the s01, s02 ... numbers of a voice
	// never depend on what fitted in memory: a file that did not fit is a silent entry
	for(uint8_t i=0; i<numSampleFiles; i++)
	{
		UserSample* s = &userSamples[userSampleCount];
		memset(s, 0, sizeof(*s));
		s->owner = sampleFiles[i].owner;
		userSamples_setName(s, sampleFiles[i].name);
		if(inFlash[i])
		{
			const FlashEntry* e = &stored->entry[inFlash[i]-1];
			s->data = (const int16_t*)(flash_base() + e->offset);
			s->length = e->length;
			s->rateRatio = e->rateRatio;
			s->owner = e->owner;
			memcpy(s->name, e->name, 9);
			s->name[8] = 0;
			userSampleCount++;
		}
		else
		{
			if(planRam[i] && !userSamples_loadToRam(i, s, planRam[i])) s->length = 0;
			userSampleCount++;
		}
	}
	userSamples_buildLists();
	return userSampleCount;
}
#endif
