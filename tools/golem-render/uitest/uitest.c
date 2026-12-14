/*
 * GOLEM 2 UI test: runs the real menu, button handler, preset manager, FatFs and
 * sound engine on the PC, with a RAM disk as SD card, and checks the kit load page:
 * Load/Save button -> turn the encoder -> click it -> the kit must be playing.
 *   make -C tools/golem-render/uitest && tools/golem-render/uitest/uitest [kit folder]
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "stm32f7xx_hal.h"
#include "fatfs.h"
#include "Parameters.h"
#include "menu/menu.h"
#include "Preset/PresetManager.h"
#include "buttonHandler.h"
#include "Soundengine/Soundengine.h"
#include "Soundengine/DSPAudio/UserSamples.h"

int host_listdir(const char* p, char names[][64], int max);
void host_advance(uint32_t ms);
void menu_parseEncoder(int8_t inc, uint8_t button);
void menu_tick(void);
void mixer_calcNextSampleBlock(int16_t* a, int16_t* b);
void voiceControl_noteOn(uint8_t voice, uint8_t note, uint8_t vel);
void voiceControl_start(void);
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

/* level (dB) of each voice hit on its own */
static void voiceLevels(double* out)
{
	int16_t o1[OUTPUT_DMA_SIZE*2], o2[OUTPUT_DMA_SIZE*2];
	for(int v=0; v<7; v++)
	{
		double e = 0;
		for(int b=0;b<800;b++) mixer_calcNextSampleBlock(o1,o2);	// let tails die away
		voiceControl_noteOn((uint8_t)v, 60, 127);
		for(int b=0;b<350;b++) { mixer_calcNextSampleBlock(o1,o2); for(int i=0;i<OUTPUT_DMA_SIZE*2;i++) { const int s=o1[i]+o2[i]; e += (double)s*s; } }
		out[v] = 10*log10(e+1);
	}
}

static int kitDiffs(int k)
{
	int d = 0;
	for(int i=0;i<PAR_VOICE_LFO1;i++) d += activeParameters[i] != mainParameters[k][i];
	return d;
}

static void putFile(const char* dst, const char* src)
{
	FILE* f = fopen(src,"rb"); if(!f) return;
	static unsigned char b[65536]; const size_t n = fread(b,1,sizeof b,f); fclose(f);
	FIL o; UINT bw;
	if(f_open(&o,dst,FA_CREATE_ALWAYS|FA_WRITE) != FR_OK) return;
	f_write(&o,b,(UINT)n,&bw); f_close(&o);
}

int main(int argc, char** argv)
{
	static BYTE work[4096];
	f_mount(&SDFatFS, "", 0);
	check(f_mkfs("", FM_ANY, 0, work, sizeof work) == FR_OK, "RAM disk formatted");
	f_mount(&SDFatFS, "", 1);
	f_mkdir("/proj00"); f_mkdir("/SAMPLES");
	const char* kitDir = argc > 1 ? argv[1] : "../../../kits/proj20";
	static char names[200][64]; char src[600], dst[100];
	const int n = host_listdir(kitDir, names, 200);
	for(int i=0;i<n;i++) { snprintf(src,sizeof src,"%s/%s",kitDir,names[i]); snprintf(dst,sizeof dst,"/proj00/%s",names[i]); putFile(dst,src); }
	check(n >= 4, "kit files copied to the card");

	/* start-up, in the order of main.c */
	userSamples_loadFromSd(0);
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
	double before[7]; voiceLevels(before);

	/* Load/Save button, three detents, encoder click */
	buttonHandler_buttonPressed(BUT_SAVE_LOAD); loop(5); buttonHandler_buttonReleased(BUT_SAVE_LOAD); loop(5);
	check(menu_activePage == LOAD_PAGE, "Load/Save button opens the load page");
	encInc = 3; loop(5);
	const int sel = menu_selectedPresetNr[SAVE_TYPE_KIT];
	check(sel == 3, "encoder selects kit 3");
	encBtn = 1; loop(3); encBtn = 0; loop(3);
	printf("     display: [%.16s] [%.16s]\n", editDisplayBuffer[0], editDisplayBuffer[1]);
	check(kitDiffs(sel) == 0, "encoder click loads the kit into the edit buffer");
	check(!memcmp(&editDisplayBuffer[1][14], "ok", 2), "display marks the loaded kit with ok");
	double ui[7]; voiceLevels(ui);

	/* reference: the same kit loaded directly */
	preset_loadDrumsetRam((uint8_t)sel,0,1); loop(400);
	double ref[7]; voiceLevels(ref);
	int changed = 0, same = 1;
	for(int v=0;v<7;v++)
	{
		printf("     voice %d: before %.1f dB, after click %.1f dB, direct load %.1f dB\n", v+1, before[v], ui[v], ref[v]);
		changed += fabs(ui[v]-before[v]) > 1.0;
		same &= fabs(ui[v]-ref[v]) < 2.0;	// noise voices differ a little from hit to hit
	}
	check(changed >= 2, "the sound changes right after the click");
	check(same, "the sound after the click matches a direct load of the kit");

	encInc = 1; loop(5);
	check(memcmp(&editDisplayBuffer[1][14], "ok", 2) != 0, "no ok mark on a kit that is not loaded");

	printf(failures ? "%d failed\n" : "all passed\n", failures);
	return failures ? 1 : 0;
}
