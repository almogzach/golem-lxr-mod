/* Host stand-in for FatFs types, GOLEM 2 desktop renderer only. SPDX-License-Identifier: GPL-3.0-only */
#ifndef HOST_FATFS_H
#define HOST_FATFS_H
typedef enum { FR_OK = 0, FR_DISK_ERR, FR_INT_ERR, FR_NOT_READY, FR_NO_FILE, FR_NO_PATH } FRESULT;
typedef struct { int dummy; } FIL;
#endif
