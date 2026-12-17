/*
 * Minimal FatFs API on top of a normal folder, for the sample loader test
 * (tools/golem-render/sdtest). The SD card root is the folder in $SDROOT.
 * SPDX-License-Identifier: GPL-3.0-only
 */
#ifndef SDTEST_FATFS_H_
#define SDTEST_FATFS_H_
#include <stdio.h>
#include <stdint.h>
#include <dirent.h>

typedef unsigned int UINT;
typedef unsigned long FSIZE_t;
typedef enum { FR_OK = 0, FR_DISK_ERR, FR_NO_FILE = 4, FR_NO_PATH = 5 } FRESULT;
typedef struct { FILE* h; long size; } FIL;
typedef struct { DIR* d; char path[512]; } FF_DIR;
#define DIR FF_DIR
typedef struct { FSIZE_t fsize; uint16_t fdate, ftime; uint8_t fattrib; char fname[13]; } FILINFO;

#define FA_READ				0x01
#define FA_OPEN_EXISTING	0x00
#define AM_HID	0x02
#define AM_SYS	0x04
#define AM_DIR	0x10

FRESULT f_open(FIL* fp, const char* path, uint8_t mode);
FRESULT f_read(FIL* fp, void* buff, UINT btr, UINT* br);
FRESULT f_lseek(FIL* fp, FSIZE_t ofs);
FRESULT f_close(FIL* fp);
FRESULT f_opendir(DIR* dp, const char* path);
FRESULT f_readdir(DIR* dp, FILINFO* fno);
FRESULT f_closedir(DIR* dp);
#define f_tell(f) ((FSIZE_t)ftell((f)->h))
#define f_eof(f) (ftell((f)->h) >= (f)->size)
#endif
