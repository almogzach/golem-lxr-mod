/*
 * Test of the user sample loader (UserSamples.c) on a PC: a folder stands in for the SD card
 * and the flash is emulated in RAM. Used by run_test.py.
 *
 *   sdtest <sd root> <flash image file> -> prints one line per loaded sample
 *
 * The flash image file keeps the emulated flash between runs (like the real flash keeps it
 * between power cycles). SPDX-License-Identifier: GPL-3.0-only
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "fatfs.h"
#include "Soundengine/DSPAudio/UserSamples.h"

static const char* sdRoot;
extern uint8_t userSamples_fakeFlash[512*1024];
extern uint32_t userSamples_flashEraseCount;
const UserSample* userSamples_testGet(uint8_t i);
const uint8_t* userSamples_testFlashBase(void);

static void hostPath(char* out, const char* path) { snprintf(out, 600, "%s%s", sdRoot, path); }

FRESULT f_open(FIL* fp, const char* path, uint8_t mode)
{
	(void)mode;
	char p[600]; hostPath(p, path);
	fp->h = fopen(p, "rb");
	if(!fp->h) return FR_NO_FILE;
	fseek(fp->h, 0, SEEK_END); fp->size = ftell(fp->h); fseek(fp->h, 0, SEEK_SET);
	return FR_OK;
}
FRESULT f_read(FIL* fp, void* buff, UINT btr, UINT* br) { *br = (UINT)fread(buff, 1, btr, fp->h); return FR_OK; }
FRESULT f_lseek(FIL* fp, FSIZE_t ofs) { return fseek(fp->h, (long)ofs, SEEK_SET) ? FR_DISK_ERR : FR_OK; }
FRESULT f_close(FIL* fp) { if(fp->h) fclose(fp->h); fp->h = 0; return FR_OK; }
FRESULT f_opendir(DIR* dp, const char* path)
{
	hostPath(dp->path, path);
	dp->d = opendir(dp->path);
	return dp->d ? FR_OK : FR_NO_PATH;
}
FRESULT f_readdir(DIR* dp, FILINFO* fno)
{
	memset(fno, 0, sizeof(*fno));
	struct dirent* e;
	while((e = readdir(dp->d)))
	{
		if(!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
		if(strlen(e->d_name) > 12) continue;	// no long file names on the module
		char p[1200]; snprintf(p, sizeof(p), "%s/%s", dp->path, e->d_name);
		struct stat st; stat(p, &st);
		strcpy(fno->fname, e->d_name);
		fno->fsize = (FSIZE_t)st.st_size;
		struct tm* t = gmtime(&st.st_mtime);
		fno->fdate = (uint16_t)(((t->tm_year-80)<<9) | ((t->tm_mon+1)<<5) | t->tm_mday);
		fno->ftime = (uint16_t)((t->tm_hour<<11) | (t->tm_min<<5) | (t->tm_sec/2));
		fno->fattrib = S_ISDIR(st.st_mode) ? AM_DIR : 0;
		return FR_OK;
	}
	return FR_OK;	// fname[0] == 0: end of folder
}
FRESULT f_closedir(DIR* dp) { closedir(dp->d); return FR_OK; }

static void progress(uint8_t p) { fprintf(stderr, "copy %d%%\n", p); }

int main(int argc, char** argv)
{
	if(argc < 3) { fprintf(stderr, "usage: sdtest <sd root> <flash image>\n"); return 1; }
	sdRoot = argv[1];
	memset(userSamples_fakeFlash, 0xff, sizeof(userSamples_fakeFlash));	// erased flash
	FILE* f = fopen(argv[2], "rb");
	if(f) { if(fread(userSamples_fakeFlash, 1, sizeof(userSamples_fakeFlash), f)) {} fclose(f); }

	const uint8_t n = userSamples_loadFromSd(progress);
	printf("count %d erases %u\n", n, userSamples_flashEraseCount);
	const uint8_t* fb = userSamples_testFlashBase();
	for(uint8_t i=0;i<n;i++)
	{
		const UserSample* s = userSamples_testGet(i);
		const int inFlash = ((const uint8_t*)s->data >= fb) && ((const uint8_t*)s->data < fb + sizeof(userSamples_fakeFlash));
		uint64_t sum = 0;
		for(uint32_t k=0;k<s->length;k++) sum = sum*31 + (uint16_t)s->data[k];
		printf("sample %s owner %d %s length %u rate %.4f sum %llu\n", s->name, s->owner, inFlash ? "flash" : "ram",
				s->length, s->rateRatio, (unsigned long long)sum);
	}
	for(uint8_t v=0; v<7; v++)
	{
		printf("voice %d:", v+1);
		for(uint8_t k=0;k<userSamples_getVoiceCount(v);k++) printf(" %s", userSamples_getVoiceName(v,k));
		printf("\n");
	}
	f = fopen(argv[2], "wb");
	fwrite(userSamples_fakeFlash, 1, sizeof(userSamples_fakeFlash), f);
	fclose(f);
	return 0;
}
