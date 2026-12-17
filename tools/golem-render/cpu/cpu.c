/*
 * GOLEM 2 CPU load test. Builds the real sound engine for the Cortex-M7 with the firmware's
 * compiler flags and runs it in QEMU (mps2-an500, a Cortex-M7 board) with -icount, so the
 * SysTick counter counts executed instructions. Prints the instructions per audio block
 * for the heaviest cases (all 7 voices, FX sends, delay, reverb, samples).
 *
 * Instructions are not cycles: the M7 can issue two instructions per cycle, but loads,
 * FPU latency and divisions stall it. Treat about one cycle per instruction as a rough
 * guide and compare the cases with each other and with "6 voices, FX off" (the stock load).
 * The budget is one block: OUTPUT_DMA_SIZE samples at 44.1 kHz with the core at 216 MHz.
 *
 *   make -C tools/golem-render/cpu run
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include "stm32f7xx_hal.h"
#include "Parameters.h"
#include "Soundengine/config.h"
#include "Soundengine/FxBus.h"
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
#include "kit.h"

extern uint8_t activeParameters[NUM_PARAMS];
uint8_t userSamples_hostAdd(const int16_t* frames, uint32_t length, uint32_t rate, const char* name, uint8_t owner);
void voiceControl_start(void);
extern volatile uint32_t cpu_tickOverflows;

#define SYST_CSR (*(volatile uint32_t*)0xE000E010)
#define SYST_RVR (*(volatile uint32_t*)0xE000E014)
#define SYST_CVR (*(volatile uint32_t*)0xE000E018)
static uint64_t ticks(void)
{
	uint32_t o, v;
	do { o = cpu_tickOverflows; v = SYST_CVR; } while(o != cpu_tickOverflows);
	return (uint64_t)o * 0x1000000u + (0xFFFFFFu - v);
}

static void sendParam(uint16_t p, uint8_t val)
{
	MidiMsg msg = {0,0,0,{0,0,0}};
	if(p < 128) { msg.status = MIDI_CC; msg.data1 = (uint8_t)(p + 1); }
	else if(p <= 255) { msg.status = MIDI_CC2; msg.data1 = (uint8_t)(p - 128); }
	else if(golem_isGolemParam(p)) { msg.status = MIDI_CC3; msg.data1 = (uint8_t)(p - 255); }
	else return;
	msg.data2 = val;
	midiParser_ccHandler(msg, 1, 0, 0.f);
}
static void setP(uint16_t p, uint8_t v) { activeParameters[p] = v; sendParam(p, v); }

static double insnPerTick;
static void calibrate(void)
{
	const uint64_t t0 = ticks();
	uint32_t n = 4000000;
	__asm volatile("1: subs %0, %0, #1\n bne 1b\n" : "+r"(n) :: "cc");
	insnPerTick = 8000000.0 / (double)(ticks() - t0);
}

static int16_t smp[3][44100];
static void run(const char* name, int voices)
{
	int16_t o1[OUTPUT_DMA_SIZE*2], o2[OUTPUT_DMA_SIZE*2];
	for(int b=0;b<300;b++) mixer_calcNextSampleBlock(o1,o2);
	double sum = 0, worst = 0;
	const int blocks = 1400;	/* about 1 s */
	for(int b=0;b<blocks;b++)
	{
		if(b % 70 == 0) for(int v=0; v<voices; v++) voiceControl_noteOn((uint8_t)v, 60, 127);
		const uint64_t t0 = ticks();
		mixer_calcNextSampleBlock(o1,o2);
		const double n = (double)(ticks() - t0) * insnPerTick;
		sum += n; if(n > worst) worst = n;
	}
	const double budget = 216e6 * OUTPUT_DMA_SIZE / 44100.0;
	printf("%-48s avg %7.0f  worst %7.0f instr/block = %3.0f%% / %3.0f%% of the block time\n",
		name, sum/blocks, worst, 100*sum/blocks/budget, 100*worst/budget);
}

int main(void)
{
	SYST_RVR = 0xFFFFFF; SYST_CVR = 0; SYST_CSR = 7;
	// the counter loads the reload value on its first tick (no interrupt): wait for that before reading it
	while(SYST_CVR == 0) {}
	calibrate();
	printf("calibration: %.2f instructions per SysTick tick, block = %d samples = %.0f cycles at 216 MHz\n",
		insnPerTick, OUTPUT_DMA_SIZE, 216e6 * OUTPUT_DMA_SIZE / 44100.0);

	mixer_init(); parameterArray_init(); initDrumVoice(); Snare_init(); HiHat_init(); Cymbal_init();
	voiceControl_start();
	for(int k=0;k<3;k++) for(int i=0;i<44100;i++) smp[k][i] = (int16_t)(12000.0f*sinf(i*0.05f*(k+1)) * (1.f - i/44100.f));
	userSamples_hostAdd(smp[0], 44100, 44100, "S1.WAV", 0);
	userSamples_hostAdd(smp[1], 44100, 22050, "S2.WAV", 0);
	userSamples_hostAdd(smp[2], 44100, 48000, "S3.WAV", 0);

	memcpy(activeParameters, kit_studio + 8, END_OF_SOUND_PARAMETERS);
	golem_upgradeKit(activeParameters);
	for(uint16_t p=0;p<END_OF_SOUND_PARAMETERS;p++) sendParam(p, activeParameters[p]);
	setP(PAR_FX_TYPE, FX_OFF);
	for(int v=0;v<7;v++) setP(PAR_FX_SEND1+v, 0);

	run("6 voices, FX off (stock load)", 6);
	run("7 voices, FX off", 7);
	setP(PAR_FX_TYPE, FX_DELAY); setP(PAR_FX_DRY_WET, 50);
	run("7 voices, delay, no sends", 7);
	for(int v=0;v<7;v++) setP(PAR_FX_SEND1+v, 100);
	run("7 voices, delay, all 7 sends", 7);
	setP(PAR_FX_TYPE, FX_DISTORTION); run("7 voices, distortion, all 7 sends", 7);
	setP(PAR_FX_TYPE, FX_COMPRESSOR); run("7 voices, compressor, all 7 sends", 7);
	setP(PAR_FX_TYPE, FX_REVERB); setP(PAR_FX_P1, 100); setP(PAR_FX_P2, 100);
	run("7 voices, reverb, all 7 sends", 7);
	static const uint16_t waves[] = {PAR_OSC_WAVE_DRUM1,PAR_OSC_WAVE_DRUM2,PAR_OSC_WAVE_DRUM3,PAR_OSC_WAVE_SNARE,PAR_WAVE1_CYM,PAR_WAVE1_HH,PAR_HH7_WAVE1,
		PAR_MOD_WAVE_DRUM1,PAR_MOD_WAVE_DRUM2,PAR_MOD_WAVE_DRUM3,PAR_WAVE2_CYM,PAR_WAVE3_CYM,PAR_WAVE2_HH,PAR_WAVE3_HH,PAR_HH7_WAVE2,PAR_HH7_WAVE3};
	for(unsigned i=0;i<sizeof waves/sizeof waves[0];i++) setP(waves[i], (uint8_t)(NUM_OSC_WAVEFORMS + i%3));
	run("7 voices on samples (all oscs), reverb, sends", 7);
	setP(PAR_FX_TYPE, FX_DELAY);
	run("7 voices on samples (all oscs), delay, sends", 7);
	return 0;
}
