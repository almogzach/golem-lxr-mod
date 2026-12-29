/*
 * GOLEM 2 desktop renderer
 *
 * Runs the real LXR sound engine (voices, mixer, FX bus, kit parameter handling) on a PC
 * and writes what a kit sounds like to a WAV file. Used to design and check kits and to
 * test engine changes without the module.
 *
 *   render <kit.snd> <score.txt> <out.wav> [options]
 *
 * score.txt: one hit per line, "<time in seconds> <voice 1-7> <velocity 0-127>"
 *            (lines starting with # are ignored)
 * options:   -t <seconds>          length of the render (default: last hit + 2 s)
 *            -p <param>=<value>    override a kit parameter (repeatable)
 *            -g <dB>               output level (0..12, as the global "out" setting)
 *            -s <file.wav>         add a user sample (16 bit PCM WAV, repeatable, s01, s02, ...)
 *
 * The kit is applied the way the module applies a loaded kit: every sound parameter is
 * sent through midiParser_ccHandler() (CC / CC2 / CC3), kits from other firmware are
 * upgraded first. Mod matrix, LFO and velocity targets are not routed here.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */

#include <stdio.h>
#include "Soundengine/FxBus.h"
#include <stdlib.h>
#include <string.h>
#include "stm32f7xx_hal.h"
#include "Parameters.h"
#include "Soundengine/config.h"
#include "Soundengine/DSPAudio/mixer.h"
#include "Soundengine/DSPAudio/DrumVoice.h"
#include "Soundengine/DSPAudio/Snare.h"
#include "Soundengine/DSPAudio/HiHat.h"
#include "Soundengine/DSPAudio/CymbalVoice.h"
#include "Soundengine/MIDI/MidiParser.h"
#include "Soundengine/MIDI/MidiMessages.h"
#include "Soundengine/MIDI/MidiVoiceControl.h"
#include "Soundengine/MIDI/ParameterArray.h"
#include "Soundengine/GolemParams.h"

extern uint8_t activeParameters[NUM_PARAMS];
uint8_t userSamples_hostAdd(const int16_t* frames, uint32_t length, uint32_t rate, const char* name, uint8_t owner);
void voiceControl_start();

#define FS 44100

typedef struct { double t; int voice; int vel; } Hit;

static int cmpHit(const void* a, const void* b)
{
	const double d = ((const Hit*)a)->t - ((const Hit*)b)->t;
	return d < 0 ? -1 : (d > 0 ? 1 : 0);
}

static void sendParam(uint16_t p, uint8_t val)
{
	MidiMsg msg = {0,0,0,{0,0,0}};
	if(p < 128)
	{
		msg.status = MIDI_CC;
		msg.data1 = (uint8_t)(p + 1);
		msg.data2 = val;
	}
	else if(p <= 255)
	{
		msg.status = MIDI_CC2;
		msg.data1 = (uint8_t)(p - 128);
		msg.data2 = val;
	}
	else if(golem_isGolemParam(p))
	{
		msg.status = MIDI_CC3;
		msg.data1 = (uint8_t)(p - 255);
		msg.data2 = val;
	}
	else return;
	midiParser_ccHandler(msg, 1, 0, 0.f);
}

static int loadWav16(const char* path, int16_t** frames, uint32_t* n, uint32_t* rate)
{
	FILE* f = fopen(path, "rb");
	if(!f) return 0;
	fseek(f, 0, SEEK_END);
	long sz = ftell(f);
	fseek(f, 0, SEEK_SET);
	uint8_t* b = malloc(sz);
	if(fread(b, 1, sz, f) != (size_t)sz) { fclose(f); free(b); return 0; }
	fclose(f);
	if(sz < 12 || memcmp(b, "RIFF", 4) || memcmp(b+8, "WAVE", 4)) { free(b); return 0; }
	long pos = 12;
	int ch = 1, bits = 16;
	while(pos + 8 <= sz)
	{
		uint32_t csz = b[pos+4] | (b[pos+5]<<8) | (b[pos+6]<<16) | ((uint32_t)b[pos+7]<<24);
		if(!memcmp(b+pos, "fmt ", 4))
		{
			ch = b[pos+10] | (b[pos+11]<<8);
			*rate = b[pos+12] | (b[pos+13]<<8) | (b[pos+14]<<16) | ((uint32_t)b[pos+15]<<24);
			bits = b[pos+22] | (b[pos+23]<<8);
		}
		else if(!memcmp(b+pos, "data", 4))
		{
			if(bits != 16) { free(b); return 0; }
			uint32_t frm = csz / (2*ch);
			*frames = malloc(frm * sizeof(int16_t));
			for(uint32_t i=0;i<frm;i++)
			{
				int32_t s = 0;
				for(int c=0;c<ch;c++) s += (int16_t)(b[pos+8+(i*ch+c)*2] | (b[pos+9+(i*ch+c)*2]<<8));
				(*frames)[i] = (int16_t)(s / ch);
			}
			*n = frm;
			free(b);
			return 1;
		}
		pos += 8 + csz + (csz & 1);
	}
	free(b);
	return 0;
}

static void writeWav(const char* path, const int16_t* data, uint32_t frames)
{
	FILE* f = fopen(path, "wb");
	if(!f) { perror(path); exit(1); }
	uint32_t dataBytes = frames * 4;
	uint8_t h[44];
	memcpy(h, "RIFF", 4);
	uint32_t v = 36 + dataBytes; memcpy(h+4, &v, 4);
	memcpy(h+8, "WAVEfmt ", 8);
	v = 16; memcpy(h+16, &v, 4);
	uint16_t s = 1; memcpy(h+20, &s, 2);
	s = 2; memcpy(h+22, &s, 2);
	v = FS; memcpy(h+24, &v, 4);
	v = FS*4; memcpy(h+28, &v, 4);
	s = 4; memcpy(h+32, &s, 2);
	s = 16; memcpy(h+34, &s, 2);
	memcpy(h+36, "data", 4);
	memcpy(h+40, &dataBytes, 4);
	fwrite(h, 1, 44, f);
	fwrite(data, 4, frames, f);
	fclose(f);
}

int main(int argc, char** argv)
{
	if(argc < 4)
	{
		fprintf(stderr, "usage: %s <kit.snd> <score.txt> <out.wav> [-t seconds] [-p param=value] [-s sample.wav[@voice]]\n", argv[0]);
		return 1;
	}

	// --- engine init (soundengine_init without the codec) ---
	mixer_init();
	parameterArray_init();
	initDrumVoice();
	Snare_init();
	HiHat_init();
	Cymbal_init();
	voiceControl_start();

	double length = -1;
	// user samples first, kits refer to them by number
	for(int i=4;i<argc;i++)
	{
		if(!strcmp(argv[i], "-s") && i+1 < argc)
		{
			// -s file.wav       shared sample (like a file in /SAMPLES)
			// -s file.wav@3     sample of voice 3 (like a file in /SAMPLES/3)
			char path[512];
			strncpy(path, argv[i+1], sizeof(path)-1);
			path[sizeof(path)-1] = 0;
			uint8_t owner = 0;
			char* at = strrchr(path, '@');
			if(at) { owner = (uint8_t)atoi(at+1); *at = 0; if(owner > 7) owner = 0; }
			int16_t* fr; uint32_t n, rate = 44100;
			if(!loadWav16(path, &fr, &n, &rate)) { fprintf(stderr, "cannot read %s (16 bit PCM WAV only)\n", path); return 1; }
			const char* base = strrchr(path, '/');
			userSamples_hostAdd(fr, n, rate, base ? base+1 : path, owner);
			free(fr);
			i++;
		}
	}

	// --- kit ---
	FILE* kf = fopen(argv[1], "rb");
	if(!kf) { perror(argv[1]); return 1; }
	char name[9] = {0};
	if(fread(name, 1, 8, kf) != 8) { fprintf(stderr, "kit too short\n"); return 1; }
	memset(activeParameters, 0, sizeof(activeParameters));
	size_t got = fread(activeParameters, 1, END_OF_SOUND_PARAMETERS, kf);
	fclose(kf);
	(void)got;

	// kits from other firmware are upgraded on load, before any override
	golem_upgradeKit(activeParameters);

	for(int i=4;i<argc;i++)
	{
		if(!strcmp(argv[i], "-p") && i+1 < argc)
		{
			int p, v;
			if(sscanf(argv[i+1], "%d=%d", &p, &v) == 2 && p >= 0 && p < END_OF_SOUND_PARAMETERS) activeParameters[p] = (uint8_t)v;
			i++;
		}
		else if(!strcmp(argv[i], "-t") && i+1 < argc)
		{
			length = atof(argv[i+1]);
			i++;
		}
		else if(!strcmp(argv[i], "-g") && i+1 < argc)
		{
			mixer_setOutputGainDb((uint8_t)atoi(argv[i+1]));	// GOLEM 2: output level in dB
			i++;
		}
		else if(!strcmp(argv[i], "-s")) i++;
	}

	for(uint16_t p=0; p<END_OF_SOUND_PARAMETERS; p++)
	{
		sendParam(p, activeParameters[p]);
	}
	// render a little so smoothed values settle
	{
		int16_t o1[OUTPUT_DMA_SIZE*2], o2[OUTPUT_DMA_SIZE*2];
		for(int i=0;i<200;i++) mixer_calcNextSampleBlock(o1, o2);
	}
	if(getenv("GOLEM_DEBUG")) fprintf(stderr,"fx type %d dw %.2f p %.3f %.3f %.3f %.3f send4 %.2f routing %d\n", fxBus.fxType, fxBus.dryWet, fxBus.parameter[0], fxBus.parameter[1], fxBus.parameter[2], fxBus.parameter[3], mixer_fxSend[3], fxBus.audioRouting);

	// --- score ---
	FILE* sf = fopen(argv[2], "r");
	if(!sf) { perror(argv[2]); return 1; }
	Hit* hits = NULL; int numHits = 0, cap = 0;
	char line[256];
	while(fgets(line, sizeof(line), sf))
	{
		if(line[0] == '#') continue;
		Hit h;
		if(sscanf(line, "%lf %d %d", &h.t, &h.voice, &h.vel) != 3) continue;
		if(h.voice < 1 || h.voice > 7) continue;
		if(numHits == cap) { cap = cap ? cap*2 : 64; hits = realloc(hits, cap*sizeof(Hit)); }
		hits[numHits++] = h;
	}
	fclose(sf);
	qsort(hits, numHits, sizeof(Hit), cmpHit);
	if(length < 0) length = (numHits ? hits[numHits-1].t : 0) + 2.0;

	const uint32_t blocks = (uint32_t)(length * FS / OUTPUT_DMA_SIZE) + 1;
	int16_t* out = calloc((size_t)blocks * OUTPUT_DMA_SIZE * 2, sizeof(int16_t));
	int next = 0;
	for(uint32_t b=0; b<blocks; b++)
	{
		const double t = (double)b * OUTPUT_DMA_SIZE / FS;
		while(next < numHits && hits[next].t <= t)
		{
			voiceControl_noteOn((uint8_t)(hits[next].voice-1), 60 /*SEQ_DEFAULT_NOTE*/, (uint8_t)hits[next].vel);
			next++;
		}
		int16_t o1[OUTPUT_DMA_SIZE*2], o2[OUTPUT_DMA_SIZE*2];
		mixer_calcNextSampleBlock(o1, o2);
		for(int i=0;i<OUTPUT_DMA_SIZE*2;i++)
		{
			int32_t s = (int32_t)o1[i] + o2[i];
			out[(size_t)b*OUTPUT_DMA_SIZE*2 + i] = (int16_t)(s > 32767 ? 32767 : (s < -32768 ? -32768 : s));
		}
	}
	writeWav(argv[3], out, blocks * OUTPUT_DMA_SIZE);
	free(out);
	free(hits);
	return 0;
}
