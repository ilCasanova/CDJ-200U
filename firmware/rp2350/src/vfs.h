/* vfs.h - da includere dopo ff.h: stesse chiamate di FatFs, con riserva NTFS e HFS+ (sola lettura). */
#ifndef VFS_H
#define VFS_H
#include "ff.h"
FRESULT vf_mount(FATFS *fs);
extern uint8_t vf_gen;                       /* cambia a ogni chiavetta montata */
void    vf_unmount(void);
const char *vf_fsname(void);                 /* "FAT/exFAT", "NTFS", "HFS+" */
FRESULT vf_open(FIL *fp, const TCHAR *path, BYTE mode);
FRESULT vf_close(FIL *fp);
FRESULT vf_read(FIL *fp, void *buff, UINT btr, UINT *br);
FRESULT vf_write(FIL *fp, const void *buff, UINT btw, UINT *bw);
FRESULT vf_lseek(FIL *fp, FSIZE_t ofs);
FRESULT vf_opendir(DIR *dp, const TCHAR *path);
FRESULT vf_closedir(DIR *dp);
FRESULT vf_readdir(DIR *dp, FILINFO *fno);
FRESULT vf_rewinddir(DIR *dp);
FRESULT vf_stat(const TCHAR *path, FILINFO *fno);
FRESULT vf_mkdir(const TCHAR *path);
#define f_open vf_open
#define f_close vf_close
#define f_read vf_read
#define f_write vf_write
#define f_lseek vf_lseek
#define f_opendir vf_opendir
#define f_closedir vf_closedir
#define f_readdir vf_readdir
#undef f_rewinddir
#define f_rewinddir vf_rewinddir
#define f_stat vf_stat
#define f_mkdir vf_mkdir
#endif
