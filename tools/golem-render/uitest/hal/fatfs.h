/* UI test: real FatFs on a RAM disk. SPDX-License-Identifier: GPL-3.0-only */
#ifndef MH_FATFS_H
#define MH_FATFS_H
#include "ff.h"
extern char SDPath[4];
extern FATFS SDFatFS;
extern FIL SDFile;
#endif
