/* Stand-in for FatFs: tests/usb_card_test.c keeps the "card" in a PC folder. */
#ifndef FF_STUB_H
#define FF_STUB_H
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned int UINT;
typedef uint32_t DWORD;
typedef enum { FR_OK = 0, FR_DISK_ERR = 1, FR_NO_FILE = 4, FR_NO_PATH = 5, FR_INVALID_NAME = 6, FR_DENIED = 7, FR_EXIST = 8, FR_LOCKED = 16, FR_INVALID_PARAMETER = 19 } FRESULT;
typedef struct { uint64_t fsize; uint16_t fdate, ftime; uint8_t fattrib; char fname[256]; } FILINFO;
typedef struct { FILE *f; } FIL;
typedef struct { void *d; char path[1024]; } DIR_STUB;
#define DIR DIR_STUB
typedef struct { DWORD csize, n_fatent; } FATFS;
#define FF_MAX_SS 512
#define FA_READ 1
#define FA_WRITE 2
#define FA_OPEN_EXISTING 0
#define FA_CREATE_ALWAYS 8
FRESULT f_open (FIL *f, const char *path, int mode);
FRESULT f_close (FIL *f);
FRESULT f_lseek (FIL *f, uint64_t at);
FRESULT f_read (FIL *f, void *data, UINT n, UINT *got);
FRESULT f_write (FIL *f, const void *data, UINT n, UINT *put);
FRESULT f_stat (const char *path, FILINFO *info);
FRESULT f_unlink (const char *path);
FRESULT f_rename (const char *from, const char *to);
FRESULT f_mkdir (const char *path);
FRESULT f_opendir (DIR *d, const char *path);
FRESULT f_readdir (DIR *d, FILINFO *info);
FRESULT f_closedir (DIR *d);
FRESULT f_getfree (const char *path, DWORD *clusters, FATFS **fs);
#endif
