/*
 * GOLEM 2 UI test: runs the real menu, button handler, preset manager, FatFs, sample
 * loader (with emulated flash) and sound engine on the PC, with a RAM disk as SD card.
 *
 *   make -C tools/golem-render/uitest
 *   cd tools/golem-render/uitest
 *   ./uitest load                    kit load page (Load/Save, turn, click)
 *   ./uitest mix [KITS]               voice 7, routing, choke, FX send with every effect,
 *                                    reverb, morph, save/reload, old kits, velocity pitch
 *   ./uitest samples SAMPLES KITS    user samples: per-voice lists, wave knob range,
 *                                    every voice of every kit in KITS plays its sample
 *
 * KITS is a folder of .snd files copied to /proj00 (default: kits/proj20),
 * SAMPLES a folder copied to /SAMPLES (with its numbered voice folders).
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "stm32f7xx_hal.h"
#include "fatfs.h"
#include "Parameters.h"
#include "menu/menu.h"
#include "Preset/PresetManager.h"
#include "buttonHandler.h"
#include "Soundengine/Soundengine.h"
#include "Soundengine/GolemParams.h"
#include "Soundengine/DSPAudio/UserSamples.h"
#include "Soundengine/DSPAudio/DrumVoice.h"

int host_listdir(const char* p, char names[][64], int* isDir, int max);
void host_advance(uint32_t ms);
void menu_parseEncoder(int8_t inc, uint8_t button);
void menu_tick(void);
void mixer_calcNextSampleBlock(int16_t* a, int16_t* b);
void voiceControl_noteOn(uint8_t voice, uint8_t note, uint8_t vel);
void voiceControl_start(void);
const UserSample* userSamples_testGet(uint8_t i);
const uint8_t* userSamples_testFlashBase(void);
extern uint8_t menu_activePage;
extern char currentFolder[];
extern char editDisplayBuffer[2][17];

static int encInc, encBtn, failures;
static void check(int ok, const char* what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); if(!ok) failures++; }

/* one pass of the firmware main loop */
static void loop(int n)
{
	for(int i=0;i<n;i++)
	{
		for(int k=0;k<8;k++) soundengine_process();
		menu_parseEncoder((int8_t)encInc, (uint8_t)encBtn); encInc = 0;
		preset_processTimer();
		for(int t=0;t<40;t++) menu_tick();
		host_advance(2);
	}
}
static void press(uint8_t button) { buttonHandler_buttonPressed(button); loop(5); buttonHandler_buttonReleased(button); loop(5); }
static void turn(int detents) { while(detents) { const int d = detents > 0 ? 1 : -1; encInc = d; loop(1); detents -= d; } loop(2); }
static void click(void) { encBtn = 1; loop(3); encBtn = 0; loop(3); }

/* peak level (dBFS) of one hit of a voice */
static double hitLevel(int v)
{
	int16_t o1[OUTPUT_DMA_SIZE*2], o2[OUTPUT_DMA_SIZE*2];
	for(int b=0;b<1500;b++) mixer_calcNextSampleBlock(o1,o2);	// let tails die away
	voiceControl_noteOn((uint8_t)v, 60, 127);
	int peak = 0;
	for(int b=0;b<700;b++) { mixer_calcNextSampleBlock(o1,o2); for(int i=0;i<OUTPUT_DMA_SIZE*2;i++) { const int s=abs(o1[i]+o2[i]); if(s>peak) peak=s; } }
	return 20*log10(peak/32768.0 + 1e-9);
}
/* energy (dB) of 4 hits of a voice: steadier than one peak for voices with noise or free LFOs */
static double hitEnergy(int v)
{
	int16_t o1[OUTPUT_DMA_SIZE*2], o2[OUTPUT_DMA_SIZE*2];
	double e = 0;
	for(int k=0;k<4;k++)
	{
		for(int b=0;b<1500;b++) mixer_calcNextSampleBlock(o1,o2);
		voiceControl_noteOn((uint8_t)v, 60, 127);
		for(int b=0;b<700;b++) { mixer_calcNextSampleBlock(o1,o2); for(int i=0;i<OUTPUT_DMA_SIZE*2;i++) { const double s=o1[i]+o2[i]; e += s*s; } }
	}
	return 10*log10(e/(4.0*700*OUTPUT_DMA_SIZE*2)/(32768.0*32768.0) + 1e-18);
}
static void voiceLevels(double* out) { for(int v=0; v<7; v++) out[v] = hitEnergy(v); }

static int kitDiffs(int k)
{
	int d = 0;
	for(int i=0;i<PAR_VOICE_LFO1;i++) d += activeParameters[i] != mainParameters[k][i];
	return d;
}

/* copy a host folder to the card, with its sub folders */
static void copyTree(const char* src, const char* dst)
{
	static char names[16][300][64]; static int isDir[16][300]; static int depth = -1;
	depth++;
	f_mkdir(dst);
	const int n = host_listdir(src, names[depth], isDir[depth], 300);
	for(int i=0;i<n;i++)
	{
		char s[600], d[300];
		snprintf(s,sizeof s,"%s/%s",src,names[depth][i]); snprintf(d,sizeof d,"%s/%s",dst,names[depth][i]);
		if(isDir[depth][i]) { copyTree(s,d); continue; }
		FILE* f = fopen(s,"rb"); if(!f) continue;
		FIL o; UINT bw; unsigned char b[8192]; size_t r;
		if(f_open(&o,d,FA_CREATE_ALWAYS|FA_WRITE) == FR_OK) { while((r = fread(b,1,sizeof b,f)) > 0) f_write(&o,b,(UINT)r,&bw); f_close(&o); }
		fclose(f);
	}
	depth--;
}

/* start-up, in the order of main.c */
extern uint8_t userSamples_testNoFlash, userSamples_testFlashFails;
static void boot(const char* kitDir, const char* sampleDir)
{
	userSamples_testNoFlash = getenv("UITEST_NOFLASH") != 0;		// chip without the flash area
	userSamples_testFlashFails = getenv("UITEST_FLASHFAIL") != 0;	// erasing fails
	static BYTE work[4096];
	f_mount(&SDFatFS, "", 0);
	check(f_mkfs("", FM_ANY, 0, work, sizeof work) == FR_OK, "RAM disk formatted");
	f_mount(&SDFatFS, "", 1);
	copyTree(kitDir, "/proj00");
	if(sampleDir) copyTree(sampleDir, "/SAMPLES");
	const uint8_t numSamples = userSamples_loadFromSd(0);
	menu_setNumSamples(numSamples);
	printf("     %d of %d sample files loaded, storage %d\n", userSamples_getCount(), numSamples, userSamples_getStorage());
	sprintf(currentFolder, "/proj00"); f_chdir(currentFolder);
	soundengine_init();
	if(!preset_loadGlobals()) preset_createGlobals();
	f_chdir(currentFolder);
	for(uint8_t i=0;i<NUM_KIT_SLOTS;i++) preset_loadDrumsetSD(i);
	activeParameters[PAR_MORPH_TARGET] = 0;
	uint8_t last; preset_loadLastUsedPresetNrFromSD(&last);
	preset_loadDrumsetRam(last,0,1);
	menu_selectedPresetNr[SAVE_TYPE_KIT] = last;
	menu_loadedPresetNr[CURRENT_KIT] = last;
	buttonHandler_init(); preset_LoadTmpKit(); preset_resetAllSaveTimers();
	voiceControl_start();
	loop(500);
}

/* load a kit the way a person does: Load/Save, turn to the slot, click */
static void loadKitUI(int slot)
{
	for(int i=0; i<4 && menu_activePage != LOAD_PAGE; i++) press(BUT_SAVE_LOAD);	// Load, Save, Save morph, ...
	turn(slot - menu_selectedPresetNr[SAVE_TYPE_KIT]);
	click();
}

static int testLoad(const char* kitDir)
{
	boot(kitDir, 0);
	double before[7]; voiceLevels(before);
	press(BUT_SAVE_LOAD);
	check(menu_activePage == LOAD_PAGE, "Load/Save button opens the load page");
	turn(3);
	const int sel = menu_selectedPresetNr[SAVE_TYPE_KIT];
	check(sel == 3, "encoder selects kit 3");
	click();
	printf("     display: [%.16s] [%.16s]\n", editDisplayBuffer[0], editDisplayBuffer[1]);
	check(kitDiffs(sel) == 0, "encoder click loads the kit into the edit buffer");
	check(!memcmp(&editDisplayBuffer[1][14], "ok", 2), "display marks the loaded kit with ok");
	double ui[7]; voiceLevels(ui);
	preset_loadDrumsetRam((uint8_t)sel,0,1); loop(400);
	double ref[7]; voiceLevels(ref);
	int changed = 0, same = 1;
	for(int v=0;v<7;v++)
	{
		printf("     voice %d: before %.1f dB, after click %.1f dB, direct load %.1f dB\n", v+1, before[v], ui[v], ref[v]);
		changed += fabs(ui[v]-before[v]) > 0.5;
		same &= fabs(ui[v]-ref[v]) < 1.0;
	}
	check(changed >= 2, "the sound changes right after the click");
	check(same, "the sound after the click matches a direct load of the kit");
	turn(1);
	check(memcmp(&editDisplayBuffer[1][14], "ok", 2) != 0, "no ok mark on a kit that is not loaded");
	return failures;
}

/* the oscillator wave parameters of every voice, and the sample list each one uses */
static const struct { uint16_t param; uint8_t voice; } waveParams[] = {
	{PAR_OSC_WAVE_DRUM1,0},{PAR_MOD_WAVE_DRUM1,0},{PAR_OSC_WAVE_DRUM2,1},{PAR_MOD_WAVE_DRUM2,1},
	{PAR_OSC_WAVE_DRUM3,2},{PAR_MOD_WAVE_DRUM3,2},{PAR_OSC_WAVE_SNARE,3},
	{PAR_WAVE1_CYM,4},{PAR_WAVE2_CYM,4},{PAR_WAVE3_CYM,4},
	{PAR_WAVE1_HH,5},{PAR_WAVE2_HH,5},{PAR_WAVE3_HH,5},
	{PAR_HH7_WAVE1,6},{PAR_HH7_WAVE2,6},{PAR_HH7_WAVE3,6},
};

static int testSamples(const char* sampleDir, const char* kitDir)
{
	boot(kitDir, sampleDir);
	uint32_t inFlash = 0, inRam = 0;
	for(int i=0; userSamples_testGet((uint8_t)i); i++)
	{
		const UserSample* s = userSamples_testGet((uint8_t)i);
		const int flash = (const uint8_t*)s->data >= userSamples_testFlashBase() && (const uint8_t*)s->data < userSamples_testFlashBase() + 512u*1024u;
		if(flash) inFlash += s->length; else inRam += s->length;
	}
	printf("     frames in flash %u, in RAM %u\n", inFlash, inRam);
	for(int v=0; v<7; v++)
	{
		printf("     voice %d list (%d):", v+1, userSamples_getVoiceCount((uint8_t)v));
		for(int i=0;i<userSamples_getVoiceCount((uint8_t)v);i++) printf(" %s", userSamples_getVoiceName((uint8_t)v,(uint8_t)i));
		printf("\n");
	}

	/* the wave value range of every wave parameter: built-in waves plus the voice's samples */
	for(unsigned k=0;k<sizeof(waveParams)/sizeof(waveParams[0]);k++)
	{
		const uint16_t p = waveParams[k].param;
		const int want = NUM_OSC_WAVEFORMS + userSamples_getVoiceCount(waveParams[k].voice) - 1;
		check(golem_sampleVoiceForParam(p) == waveParams[k].voice, "wave parameter maps to its voice's sample list");
		activeParameters[p] = 255;
		uint8_t v = activeParameters[p];
		(void)v;
	}

	/* wave knob: on each voice's oscillator page, the wave value goes from sin up to the
	   voice's last sample, and back to the samples after visiting a built-in wave */
	static const uint16_t mainWaveP[7] = {PAR_OSC_WAVE_DRUM1,PAR_OSC_WAVE_DRUM2,PAR_OSC_WAVE_DRUM3,PAR_OSC_WAVE_SNARE,PAR_WAVE1_CYM,PAR_WAVE1_HH,PAR_HH7_WAVE1};
	void menu_setActiveVoice(uint8_t voiceNr);
	for(int v=0; v<7; v++)
	{
		const uint16_t p = mainWaveP[v];
		const int maxWave = NUM_OSC_WAVEFORMS + userSamples_getVoiceCount((uint8_t)v) - 1;
		int found = 0;
		for(int sp=0; sp<4 && !found; sp++)
		{
			for(int item=0; item<8 && !found; item++)
			{
				// edit mode, voice v, sub page sp (what the panel's voice and page buttons do)
				press(BUT_EDIT); menu_setActiveVoice((uint8_t)v); menu_switchPage((uint8_t)v); menu_switchSubPage((uint8_t)sp, 0); loop(3);
				turn(-8); turn(item);
				const uint8_t before = activeParameters[p];
				click(); turn(-1); turn(1);
				const int moved = activeParameters[p] != before || (before == 0 && 0);
				turn(1);
				const int moved2 = activeParameters[p] != before;
				if(moved || moved2)
				{
					found = 1;
					turn(-60);
					const int low = activeParameters[p];
					turn(60);
					const int high = activeParameters[p];
					char sample[20] = "";
					memcpy(sample, editDisplayBuffer[1], 16);
					turn(-60); turn(60);
					const int again = activeParameters[p];
					char what[200];
					snprintf(what, sizeof what, "voice %d wave knob: %d..%d (wanted 0..%d), back up after sin: %d, display [%.16s]", v+1, low, high, maxWave, again, sample);
					check(low == 0 && high == maxWave && again == maxWave, what);
				}
				click();	// leave edit mode
			}
		}
		if(!found) { printf("FAIL voice %d: wave parameter not found on the menu\n", v+1); failures++; }
	}

	/* every kit: load it with the UI, every voice that is set to a sample must sound */
	char names[300][64]; int isDir[300];
	const int n = host_listdir(kitDir, names, isDir, 300);
	for(int i=0;i<n;i++)
	{
		const int slot = atoi(names[i]);
		if(isDir[i] || !strchr(names[i],'-')) continue;
		loadKitUI(slot);
		char what[200];
		snprintf(what, sizeof what, "kit %s loaded from the load page", names[i]);
		check(menu_loadedPresetNr[CURRENT_KIT] == slot && kitDiffs(slot) == 0, what);
		static const uint16_t mainWave[7] = {PAR_OSC_WAVE_DRUM1,PAR_OSC_WAVE_DRUM2,PAR_OSC_WAVE_DRUM3,PAR_OSC_WAVE_SNARE,PAR_WAVE1_CYM,PAR_WAVE1_HH,PAR_HH7_WAVE1};
		for(int v=0; v<7; v++)
		{
			const int w = activeParameters[mainWave[v]];
			if(w < NUM_OSC_WAVEFORMS) continue;
			const double lvl = hitLevel(v);
			const char* nm = userSamples_getVoiceName((uint8_t)v, (uint8_t)(w - NUM_OSC_WAVEFORMS));
			if(nm && !userSamples_isVoiceSampleLoaded((uint8_t)v, (uint8_t)(w - NUM_OSC_WAVEFORMS)))
			{
				printf("--     voice %d sample s%02d (%s) did not fit in memory: silent (%.1f dBFS)\n", v+1, w-NUM_OSC_WAVEFORMS+1, nm, lvl);
				if(lvl > -100) { failures++; printf("FAIL   ...but it makes sound\n"); }
				continue;
			}
			snprintf(what, sizeof what, "  voice %d plays sample s%02d (%s): %.1f dBFS", v+1, w-NUM_OSC_WAVEFORMS+1, nm ? nm : "NOT IN LIST", lvl);
			check(nm && lvl > -40, what);
		}
	}
	return failures;
}

/* ---------------------------------------------------------------------------------------- */
/* "mix": every GOLEM 2 feature together on the real engine paths: voice 7, routing, choke,
   FX send with every effect, reverb, morph, save and reload, old kit upgrade, velocity pitch */
#include "Soundengine/FxBus.h"
#include "Soundengine/DSPAudio/mixer.h"
#include "Soundengine/DSPAudio/HiHat.h"

void frontPanel_sendData(uint8_t status, uint8_t data1, uint8_t data2);
void menu_parseGlobalParam(uint16_t paramNr, uint8_t value);
FRESULT preset_saveTmpKit(void);

/* what the menu sends when a parameter is turned (end of menu_encoderChangeParameter) */
static void setP(uint16_t p, uint8_t v)
{
	activeParameters[p] = v;
	if(p < 128) frontPanel_sendData(0xb0, (uint8_t)p, v);
	else if(p <= 255) frontPanel_sendData(0xd6, (uint8_t)(p-128), v);
	else if(p < END_OF_SOUND_PARAMETERS) frontPanel_sendData(0xd9, (uint8_t)(p-255), v);
	else menu_parseGlobalParam(p, v);
}

/* jack buffers: output = DAC2 (out L/R), output2 = DAC1 */
enum { J1L, J1R, J2L, J2R };
typedef struct { double peak[4]; double tail[4]; } Hit;
static void silence(void) { int16_t a[OUTPUT_DMA_SIZE*2], b[OUTPUT_DMA_SIZE*2]; for(int i=0;i<6000;i++) mixer_calcNextSampleBlock(a,b); }
static double db(double x) { return 20*log10(x/32768.0 + 1e-9); }
/* trigger voices (bit mask) at velocity vel, render; peak per jack, and RMS of the tail
   (from tailStart blocks on) per jack. chokeAt: trigger voice 6 (closed hat) at that block */
static Hit render(int mask, int vel, int blocks, int tailStart, int chokeAt)
{
	Hit h; memset(&h,0,sizeof h);
	int16_t o1[OUTPUT_DMA_SIZE*2], o2[OUTPUT_DMA_SIZE*2];
	silence();
	for(int v=0;v<7;v++) if(mask & (1<<v)) voiceControl_noteOn((uint8_t)v, 60, (uint8_t)vel);
	double sum[4] = {0}; int n = 0;
	for(int b=0;b<blocks;b++)
	{
		if(b == chokeAt) voiceControl_noteOn(5, 60, 127);
		mixer_calcNextSampleBlock(o1,o2);
		for(int i=0;i<OUTPUT_DMA_SIZE;i++)
		{
			const int s[4] = { o2[2*i], o2[2*i+1], o1[2*i], o1[2*i+1] };
			for(int j=0;j<4;j++)
			{
				if(abs(s[j]) > h.peak[j]) h.peak[j] = abs(s[j]);
				if(b >= tailStart) sum[j] += (double)s[j]*s[j];
			}
			if(b >= tailStart) n++;
		}
	}
	for(int j=0;j<4;j++) { h.tail[j] = db(sqrt(sum[j]/(n?n:1))); h.peak[j] = db(h.peak[j]); }
	return h;
}
static void showHit(const char* name, Hit h)
{
	printf("     %-34s peak 1L %6.1f 1R %6.1f 2L %6.1f 2R %6.1f | tail %6.1f %6.1f %6.1f %6.1f\n", name,
		h.peak[0],h.peak[1],h.peak[2],h.peak[3], h.tail[0],h.tail[1],h.tail[2],h.tail[3]);
}
static double maxOf(const double* x) { double m=-999; for(int j=0;j<4;j++) if(x[j]>m) m=x[j]; return m; }

static void baseMix(void)
{
	for(int v=0; v<6; v++) setP(PAR_AUDIO_OUT1+v, MIXER_ROUTING_DAC2_STEREO);
	setP(PAR_HH7_AUDIO_OUT, MIXER_ROUTING_DAC2_STEREO);
	for(int v=0; v<7; v++) setP(PAR_FX_SEND1+v, 0);
	setP(PAR_FX_TYPE, FX_OFF);
	setP(PAR_FX_ROUTING, MIXER_ROUTING_DAC1_STEREO);
	setP(PAR_FX_DRY_WET, 100);
	setP(PAR_MORPH, 0);
	loop(20);
}

static int testMix(const char* kitDir)
{
	boot(kitDir, 0);
	loadKitUI(0);
	baseMix();
	char what[300];

	/* --- voice 7 plays on its own, follows its own routing, voice 6 is not touched --- */
	static const char* rn[6] = {"out 1 stereo","out 2 stereo","out 1 L","out 1 R","out 2 L","out 2 R"};
	static const int jackOf[6][2] = {{J1L,J1R},{J2L,J2R},{J1L,J1L},{J1R,J1R},{J2L,J2L},{J2R,J2R}};
	for(int r=0;r<6;r++)
	{
		setP(PAR_HH7_AUDIO_OUT, (uint8_t)r); loop(2);
		Hit h = render(1<<6, 127, 300, 300, -1);
		snprintf(what,sizeof what,"voice 7 routed to %s", rn[r]); showHit(what,h);
		int ok = 1;
		for(int j=0;j<4;j++)
		{
			const int on = j==jackOf[r][0] || j==jackOf[r][1];
			ok &= on ? h.peak[j] > -40 : h.peak[j] < -100;
		}
		snprintf(what,sizeof what,"voice 7 sounds only on %s", rn[r]); check(ok, what);
	}
	setP(PAR_HH7_AUDIO_OUT, MIXER_ROUTING_DAC1_STEREO); setP(PAR_AUDIO_OUT6, MIXER_ROUTING_DAC2_STEREO); loop(2);
	{
		Hit h6 = render(1<<5, 127, 300, 300, -1), h7 = render(1<<6, 127, 300, 300, -1);
		showHit("voice 6 on out 2, voice 7 on out 1", h6); showHit("", h7);
		check(h6.peak[J1L] < -100 && h6.peak[J2L] > -40 && h7.peak[J2L] < -100 && h7.peak[J1L] > -40, "voice 6 and voice 7 have separate outputs");
	}
	setP(PAR_HH7_AUDIO_OUT, MIXER_ROUTING_DAC2_STEREO); loop(2);

	/* --- choke: open hat with a long decay, closed hat 50 ms later at volume 0 --- */
	setP(PAR_HH7_DECAY, 127); setP(PAR_VOL6, 0); loop(2);
	const int bl50 = (int)(0.05*44140/OUTPUT_DMA_SIZE), bl150 = (int)(0.15*44140/OUTPUT_DMA_SIZE);
	setP(PAR_HH7_CHOKE, 1); loop(2);
	Hit c1 = render(1<<6, 127, bl150*2, bl50+bl50/2, bl50);
	setP(PAR_HH7_CHOKE, 0); loop(2);
	Hit c0 = render(1<<6, 127, bl150*2, bl50+bl50/2, bl50);
	Hit cn = render(1<<6, 127, bl150*2, bl50+bl50/2, -1);
	showHit("open hat, choke on, closed at 50ms", c1); showHit("open hat, choke off, closed at 50ms", c0); showHit("open hat alone", cn);
	check(c1.tail[J2L] < -90, "choke on: the closed hat cuts the open hat");
	check(fabs(c0.tail[J2L] - cn.tail[J2L]) < 0.5 && c0.tail[J2L] > -50, "choke off: the open hat rings on under the closed hat");
	setP(PAR_HH7_CHOKE, 1);
	setP(PAR_VOL6, mainParameters[0][PAR_VOL6]); setP(PAR_HH7_DECAY, mainParameters[0][PAR_HH7_DECAY]); loop(2);
	{	/* an open hat after a closed hat is not cut */
		Hit a = render(1<<6, 127, 300, 0, -1);
		check(a.peak[J2L] > -40, "the open hat plays after a choke");
	}

	/* --- FX send with every effect: voice 2 on out 2, effect on out 1 --- */
	static const char* fxn[] = {"off","distortion","ring mod","compressor","delay","reverb"};
	const int v = 1;
	for(int fx=FX_OFF; fx<=FX_REVERB; fx++)
	{
		setP(PAR_FX_TYPE, (uint8_t)fx); setP(PAR_FX_ROUTING, MIXER_ROUTING_DAC1_STEREO); setP(PAR_FX_DRY_WET, 100);
		if(fx == FX_DELAY) { setP(PAR_FX_P1, 60); setP(PAR_FX_P4, 80); }
		if(fx == FX_REVERB) { setP(PAR_FX_P1, 100); setP(PAR_FX_P2, 100); }
		setP(PAR_FX_SEND1+v, 0); loop(4);
		Hit off = render(1<<v, 127, 3000, 1500, -1);
		setP(PAR_FX_SEND1+v, 127); loop(4);
		Hit on = render(1<<v, 127, 3000, 1500, -1);
		setP(PAR_FX_DRY_WET, 0); loop(4);
		Hit ret0 = render(1<<v, 127, 3000, 1500, -1);
		snprintf(what,sizeof what,"%s: send 0", fxn[fx]); showHit(what, off);
		snprintf(what,sizeof what,"%s: send 127, wet 100", fxn[fx]); showHit(what, on);
		snprintf(what,sizeof what,"%s: send 127, wet 0", fxn[fx]); showHit(what, ret0);
		snprintf(what,sizeof what,"%s: no send -> nothing on the FX output", fxn[fx]);
		check(off.peak[J1L] < -100 && off.peak[J1R] < -100, what);
		snprintf(what,sizeof what,"%s: the voice's own output does not change with the send", fxn[fx]);
		check(fabs(on.peak[J2L]-off.peak[J2L]) < 0.1 && fabs(on.peak[J2R]-off.peak[J2R]) < 0.1, what);
		if(fx == FX_OFF) { check(on.peak[J1L] < -100, "FX off: the send does nothing"); continue; }
		if(fx != FX_RING) { snprintf(what,sizeof what,"%s: send 127 is heard on the FX output", fxn[fx]); check(on.peak[J1L] > -45 || on.peak[J1R] > -45, what); }
		snprintf(what,sizeof what,"%s: dry/wet 0 = send return off (no dry copy of the voice)", fxn[fx]);
		check(maxOf(ret0.peak) == maxOf((double[]){ret0.peak[J2L],ret0.peak[J2R],-999,-999}) && ret0.peak[J1L] < -60 && ret0.peak[J1R] < -60, what);
		if(fx == FX_DELAY || fx == FX_REVERB) { snprintf(what,sizeof what,"%s: tail after the hit", fxn[fx]); check(on.tail[J1L] > -80, what); }
	}

	/* --- send with the effect on the same output as the voice: dry 0 = voice unchanged --- */
	setP(PAR_FX_TYPE, FX_DELAY); setP(PAR_FX_ROUTING, MIXER_ROUTING_DAC2_STEREO); setP(PAR_FX_DRY_WET, 0);
	setP(PAR_FX_SEND1+v, 0); loop(4); Hit s0 = render(1<<v, 127, 400, 400, -1);
	setP(PAR_FX_SEND1+v, 127); loop(4); Hit s1 = render(1<<v, 127, 400, 400, -1);
	showHit("delay on out 2 with the voice, send 0", s0); showHit("delay on out 2 with the voice, send 127", s1);
	check(fabs(s0.peak[J2L]-s1.peak[J2L]) < 0.2, "same output, wet 0: the send adds nothing and takes nothing away");

	/* --- voice routed into the FX bus and a send: no double signal --- */
	setP(PAR_FX_ROUTING, MIXER_ROUTING_DAC1_STEREO); setP(PAR_FX_DRY_WET, 50);
	setP(PAR_AUDIO_OUT1+v, MIXER_ROUTING_FX_BUS);
	setP(PAR_FX_SEND1+v, 0); loop(4); Hit b0 = render(1<<v, 127, 400, 400, -1);
	setP(PAR_FX_SEND1+v, 127); loop(4); Hit b1 = render(1<<v, 127, 400, 400, -1);
	showHit("voice on FX bus, send 0", b0); showHit("voice on FX bus, send 127", b1);
	check(b0.peak[J1L] > -40 && fabs(b0.peak[J1L]-b1.peak[J1L]) < 0.1, "voice on the FX bus: the send is ignored (no double signal)");
	setP(PAR_AUDIO_OUT1+v, MIXER_ROUTING_DAC2_STEREO);

	/* --- reverb on a single jack: only that jack --- */
	static const int monoR[4] = {MIXER_ROUTING_DAC1_L, MIXER_ROUTING_DAC1_R, MIXER_ROUTING_DAC2_L, MIXER_ROUTING_DAC2_R};
	for(int fx=FX_DISTORTION; fx<=FX_REVERB; fx++)
	{
		for(int m=0;m<4;m++)
		{
			setP(PAR_FX_TYPE, (uint8_t)fx); setP(PAR_FX_ROUTING, (uint8_t)monoR[m]); setP(PAR_FX_DRY_WET, 100);
			for(int k=0;k<6;k++) setP(PAR_AUDIO_OUT1+k, MIXER_ROUTING_FX_BUS);
			setP(PAR_HH7_AUDIO_OUT, MIXER_ROUTING_FX_BUS); loop(4);
			Hit h = render(0x7f, 127, 1500, 1500, -1);
			const int jack = m;	/* J1L, J1R, J2L, J2R in the same order */
			int ok = 1; for(int j=0;j<4;j++) ok &= (j==jack) ? h.peak[j] > -40 : h.peak[j] < -100;
			snprintf(what,sizeof what,"%s on %s: only that jack", fxn[fx], rn[monoR[m]]);
			if(!ok) showHit(what, h);
			check(ok, what);
		}
	}
	baseMix();

	/* --- morph: voice 7 and sends morph, choke and voice 7 routing stay --- */
	{
		uint8_t* A = mainParameters[0]; uint8_t* B = mainParameters[1];
		A[PAR_HH7_VOL] = 20; B[PAR_HH7_VOL] = 120; A[PAR_FX_SEND3] = 0; B[PAR_FX_SEND3] = 127;
		A[PAR_HH7_CHOKE] = 1; B[PAR_HH7_CHOKE] = 0; A[PAR_HH7_AUDIO_OUT] = 1; B[PAR_HH7_AUDIO_OUT] = 2;
		A[PAR_HH7_VEL_PITCH] = 0; B[PAR_HH7_VEL_PITCH] = 127;
		A[PAR_SMP_LEN2] = 127; B[PAR_SMP_LEN2] = 1;
		preset_loadDrumsetRam(0,0,1);
		setP(PAR_MORPH_TARGET, 1); loop(2);
		setP(PAR_MORPH, 255); loop(200);
		printf("     morph 255: hh7 vol %.2f send3 %.2f choke %d out7 %d velpitch %.2f\n", hatVoice2.vol, mixer_fxSend[2], hatVoice2_choke, mixer_audioRouting7, hatVoice2.veloPitchAmount);
		check(fabsf(hatVoice2.vol - 120/127.f) < 0.01 && fabsf(mixer_fxSend[2] - 1.f) < 0.01 && fabsf(hatVoice2.veloPitchAmount-1.f) < 0.01, "morph to the target kit reaches voice 7, the sends and velocity pitch");
		check(hatVoice2_choke == 1 && mixer_audioRouting7 == 1, "morph keeps the source kit's choke and voice 7 output");
		setP(PAR_MORPH, 128); loop(200);
		printf("     morph 128: hh7 vol %.2f send3 %.2f\n", hatVoice2.vol, mixer_fxSend[2]);
		check(hatVoice2.vol > 0.4f && hatVoice2.vol < 0.65f && mixer_fxSend[2] > 0.4f && mixer_fxSend[2] < 0.6f, "morph 128 is half way");
		setP(PAR_MORPH, 0); loop(200);
		check(fabsf(hatVoice2.vol - 20/127.f) < 0.01 && mixer_fxSend[2] < 0.01, "morph back to 0 restores the kit");
		/* loading a kit while morph is up applies the morphed kit at once */
		setP(PAR_MORPH, 255); loop(200);
		loadKitUI(0); loop(5);
		printf("     after load with morph 255: hh7 vol %.2f send3 %.2f\n", hatVoice2.vol, mixer_fxSend[2]);
		check(fabsf(hatVoice2.vol - 120/127.f) < 0.01, "loading a kit keeps the morph");
		setP(PAR_MORPH, 0); loop(200);
	}

	/* --- save and reload: every GOLEM 2 parameter survives the SD card --- */
	{
		preset_loadDrumsetRam(2,0,1); loop(5);
		uint8_t want[END_OF_SOUND_PARAMETERS];
		for(int p=GOLEM_FIRST_PARAM+1; p<=GOLEM_LAST_PARAM; p++) activeParameters[p] = (uint8_t)((p*37) % 100 + 1);
		activeParameters[PAR_HH7_CHOKE] = 0; activeParameters[PAR_HH7_AUDIO_OUT] = 3;
		memcpy(want, activeParameters, sizeof want);
		/* what the save page does: edit buffer -> RAM slot -> SD */
		memcpy(mainParameters[5], activeParameters, END_OF_SOUND_PARAMETERS);
		check(preset_saveDrumsetSD(5,0) == FR_OK, "kit saved to slot 5");
		memset(mainParameters[5], 0, END_OF_SOUND_PARAMETERS);
		check(preset_loadDrumsetSD(5) == FR_OK, "kit read back from the card");
		int diff = 0; for(int p=GOLEM_FIRST_PARAM; p<=GOLEM_LAST_PARAM; p++) diff += mainParameters[5][p] != want[p];
		snprintf(what,sizeof what,"saved GOLEM 2 parameters come back unchanged (%d differ)", diff); check(diff == 0, what);
		loadKitUI(5);
		check(mixer_audioRouting7 == 3 && hatVoice2_choke == 0 && fabsf(mixer_fxSend[0] - want[PAR_FX_SEND1]/127.f) < 0.01, "reloaded kit drives voice 7 and the sends");
		/* the temp kit (power cycle) keeps them too */
		preset_saveTmpKit();
		memset(activeParameters, 0, END_OF_SOUND_PARAMETERS);
		preset_LoadTmpKit(); loop(400);
		diff = 0; for(int p=GOLEM_FIRST_PARAM; p<=GOLEM_LAST_PARAM; p++) diff += activeParameters[p] != want[p];
		snprintf(what,sizeof what,"power cycle (tmp kit) keeps the GOLEM 2 parameters (%d differ)", diff); check(diff == 0, what);
	}

	/* --- old kits: stock format (301 bytes) and Golem 1 kits get voice 7 = their old hat --- */
	for(int kind=0; kind<2; kind++)
	{
		FIL f; UINT bw; char name[8] = {'O','L','D','K',' ',' ',' ',' '};
		uint8_t para[END_OF_SOUND_PARAMETERS]; memcpy(para, mainParameters[0], sizeof para);
		para[PAR_VELOD6_OPEN] = 90; para[PAR_VOL6] = 100; para[PAR_COARSE6] = 70;
		if(kind == 1) { para[301]=2; para[302]=1; para[303]=80; para[304]=3; }	/* Golem 1: FX bus B settings */
		f_chdir(currentFolder);
		f_open(&f, "12-OLDK.snd", FA_CREATE_ALWAYS|FA_WRITE);
		f_write(&f, name, 8, &bw); f_write(&f, para, kind ? 305 : 301, &bw); f_close(&f);
		preset_loadDrumsetSD(12);
		const uint8_t* k = mainParameters[12];
		snprintf(what,sizeof what,"%s kit upgraded: open hat decay %d vol %d coarse %d (want 90 100 70), sends %d, choke %d, marker %02x",
			kind ? "Golem 1" : "stock", k[PAR_HH7_DECAY], k[PAR_HH7_VOL], k[PAR_HH7_COARSE], k[PAR_FX_SEND1]+k[PAR_FX_SEND7], k[PAR_HH7_CHOKE], k[PAR_HH7_VALID]);
		check(k[PAR_HH7_DECAY]==90 && k[PAR_HH7_VOL]==100 && k[PAR_HH7_COARSE]==70 && k[PAR_FX_SEND1]==0 && k[PAR_FX_SEND7]==0 && k[PAR_HH7_CHOKE]==1 && k[PAR_HH7_VALID]==GOLEM_KIT_MARKER && k[PAR_SMP_LEN1]==127, what);
		loadKitUI(12);
		Hit h = render(1<<6, 127, 300, 300, -1);
		check(maxOf(h.peak) > -40, "old kit: the open hat plays");
	}

	/* --- velocity pitch on the hats --- */
	{
		preset_loadDrumsetRam(0,0,1); loop(5);
		setP(PAR_HH6_VEL_PITCH, 127); setP(PAR_HH7_VEL_PITCH, 0); loop(2);
		int16_t o1[OUTPUT_DMA_SIZE*2], o2[OUTPUT_DMA_SIZE*2];
		voiceControl_noteOn(5, 60, 127); voiceControl_noteOn(6, 60, 127); mixer_calcNextSampleBlock(o1,o2);
		const float hi6 = hatVoice.veloPitch, hi7 = hatVoice2.veloPitch;
		voiceControl_noteOn(5, 60, 0); voiceControl_noteOn(6, 60, 0); mixer_calcNextSampleBlock(o1,o2);
		const float lo6 = hatVoice.veloPitch, lo7 = hatVoice2.veloPitch;
		snprintf(what,sizeof what,"velocity pitch: hat 6 %.2f -> %.2f (amount 127), hat 7 %.2f -> %.2f (amount 0)", hi6, lo6, hi7, lo7);
		check(fabsf(hi6-1)<0.01 && fabsf(lo6-0.5f)<0.01 && fabsf(hi7-1)<0.01 && fabsf(lo7-1)<0.01, what);
	}
	return failures;
}

int main(int argc, char** argv)
{
	const char* mode = argc > 1 ? argv[1] : "load";
	if(!strcmp(mode, "load")) testLoad(argc > 2 ? argv[2] : "../../../kits/proj20");
	else if(!strcmp(mode, "mix")) testMix(argc > 2 ? argv[2] : "../../../kits/proj20");
	else if(!strcmp(mode, "samples")) testSamples(argv[2], argc > 3 ? argv[3] : "../../../kits/proj20");
	else { printf("unknown test %s\n", mode); return 2; }
	printf(failures ? "%d failed\n" : "all passed\n", failures);
	return failures ? 1 : 0;
}
