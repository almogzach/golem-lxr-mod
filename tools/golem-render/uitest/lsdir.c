/* UI test helper: list a host folder. SPDX-License-Identifier: GPL-3.0-only */
#include <dirent.h>
#include <string.h>
#include <stdio.h>
int host_listdir(const char* p, char names[][64], int max){ DIR* d=opendir(p); struct dirent* e; int n=0; if(!d) return 0;
 while((e=readdir(d)) && n<max) if(strstr(e->d_name,".snd")||strstr(e->d_name,".nfo")) { strncpy(names[n++], e->d_name, 63); } closedir(d); return n; }
