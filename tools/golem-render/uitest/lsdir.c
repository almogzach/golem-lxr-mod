/* UI test helper: list a host folder. SPDX-License-Identifier: GPL-3.0-only */
#include <dirent.h>
#include <string.h>
#include <stdio.h>
/* names of the entries of a folder (no . and ..); isDir[i] set for folders */
int host_listdir(const char* p, char names[][64], int* isDir, int max)
{
	DIR* d = opendir(p); struct dirent* e; int n = 0;
	if(!d) return 0;
	while((e = readdir(d)) && n < max)
	{
		if(!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
		strncpy(names[n], e->d_name, 63); names[n][63] = 0;
		isDir[n] = e->d_type == DT_DIR;
		n++;
	}
	closedir(d);
	return n;
}
