#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#ifndef COPYMASTER_H
#define COPYMASTER_H


#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <stdint.h>
#include <dirent.h>
#include <time.h>
#include <string.h>

#include "options.h"

#define ERR_OTHER "INA CHYBA"
#define ERR_FILE_EXISTS "SUBOR EXISTUJE"
#define ERR_FILE_DOESNT_EXIST "SUBOR NEEXISTUJE"
#define ERR_FLAG_CONFLICT "KONFLIKT PREPINACOV"
#define ERR_BAD_MODE "ZLE PRAVA"
#define ERR_FILE_NOT_DELETED "SUBOR NEBOL ZMAZANY"
#define ERR_BAD_POS_IN "CHYBA POZICIE INFILE"
#define ERR_BAD_POS_OUT "CHYBA POZICIE OUTFILE"
#define ERR_BAD_INODE "ZLY INODE"
#define ERR_FILE_NOT_GENERIC "ZLY TYP VSTUPNEHO SUBORU"
#define ERR_NEGAT_SIZE "ZAPORNA VELKOST"
#define ERR_NOT_A_DIR "VSTUPNY SUBOR NIE JE ADRESAR"
#define ERR_DIR_OUT "VYSTUPNY SUBOR - CHYBA"
#define ERR_BAD_MASK "ZLA MASKA"

#define COPY_SPEED_DEF 256
#define COPY_SPEED_SLOW 1
#define COPY_SPEED_FAST 40960

#define RET_FLAG_COLLISION 42

#define RET_NO_FLAGS 21
#define RET_APPEND 22
#define RET_CREATE 23
#define RET_OVERWRITE 24
#define RET_DELETE 26
#define RET_INODE 27
#define RET_DIR 28
#define RET_LINK 30
#define RET_TRUNC 31
#define RET_UMASK 32
#define RET_SEEK 33
#define RET_CHMOD 34
#define RET_SPARSE 41

#define MAX_FILE_RIGHTS 0777


#define SET_UMASK_BIT(U, R, RIGHT)  if (u == U && r == R) {                                                             \
                                        umask_arg = ((add_bool == 0) ? (RIGHT | umask_arg) : ((~RIGHT) & umask_arg));   \
                                        continue;}



int copy_file(struct CopymasterOptions *cpm_options);


uint16_t set_copy_speed(struct CopymasterOptions *cpm_options);


int open_outfile(struct CopymasterOptions *cmp_options);


int get_open_flags(struct CopymasterOptions *cpm_options);


int print_directory(struct CopymasterOptions* cpm_options);


off_t get_offset(struct CopymasterOptions *cpm_options, int pos);


int set_umask(struct CopymasterOptions *cpm_options);


int copy_sparse(struct CopymasterOptions *options);

void FatalError(char c, const char* msg, int exit_status);
void PrintCopymasterOptions(struct CopymasterOptions* cpm_options);


#endif /* COPYMASTER_H */