/* UI test: FatFs disk functions on a 32 MB RAM disk. SPDX-License-Identifier: GPL-3.0-only */
#include <string.h>
#include <stdlib.h>
#include "ff.h"
#include "diskio.h"
#define RD_SECTORS (64*1024)  /* 32 MB */
static unsigned char* rd;
DSTATUS disk_initialize(BYTE pdrv){ if(!rd) rd = calloc(RD_SECTORS, 512); return 0; }
DSTATUS disk_status(BYTE pdrv){ return 0; }
DRESULT disk_read(BYTE pdrv, BYTE* buff, DWORD sector, UINT count){ memcpy(buff, rd+sector*512, count*512); return RES_OK; }
DRESULT disk_write(BYTE pdrv, const BYTE* buff, DWORD sector, UINT count){ memcpy(rd+sector*512, buff, count*512); return RES_OK; }
DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void* buff){
  switch(cmd){ case CTRL_SYNC: return RES_OK; case GET_SECTOR_COUNT: *(DWORD*)buff=RD_SECTORS; return RES_OK;
  case GET_SECTOR_SIZE: *(WORD*)buff=512; return RES_OK; case GET_BLOCK_SIZE: *(DWORD*)buff=1; return RES_OK; }
  return RES_PARERR; }
DWORD get_fattime(void){ return ((DWORD)(2026-1980)<<25)|(12<<21)|(14<<16); }
