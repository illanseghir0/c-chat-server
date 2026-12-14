#ifndef FILES_H
#define FILES_H

#include <stdio.h>
#include "msg_struct.h"
#include "common.h"


#ifndef FILES_DIR
#define FILES_DIR "files/"
#endif

#ifndef FILE_CHUNK
#define FILE_CHUNK 4096
#endif


void ensure_files_dir(void);


int build_filepath(char *dst, size_t dstsz, const char *filename);


int send_file_list(int fd);


int send_file_download(int fd, FILE *fp, long long total);

#endif
