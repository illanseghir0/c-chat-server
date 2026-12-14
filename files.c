#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <poll.h>
#include <ctype.h>
#include <time.h>
#include <sys/stat.h>
#include <dirent.h>

#include "files.h"


void ensure_files_dir(void) {
    struct stat st;
    if (stat(FILES_DIR, &st) == -1) {
        mkdir(FILES_DIR, 0700);
    }
}



int build_filepath(char *dst, size_t dstsz, const char *filename) {
    if (!filename || !*filename) return -1;
    int n = snprintf(dst, dstsz, FILES_DIR "%s", filename);
    return (n > 0 && (size_t)n < dstsz) ? 0 : -1;
}



int send_file_list(int fd) {
    ensure_files_dir();
    DIR *d = opendir(FILES_DIR);
    if (!d) {
        send_text(fd, FILE_LIST, "END");
        return -1;
    }

    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        const char *name = ent->d_name;
        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0)
            continue;
        send_text(fd, FILE_LIST, name);
    }
    closedir(d);
    send_text(fd, FILE_LIST, "END");
    return 0;
}



int send_file_download(int fd, FILE *fp, long long total) {
    char buf[FILE_CHUNK];
    long long sent = 0;
    while (sent < total) {
        size_t to_read = (size_t)((total - sent) < (long long)FILE_CHUNK ? (total - sent) : (long long)FILE_CHUNK);
        size_t r = fread(buf, 1, to_read, fp);
        if (r == 0) {
            return -1;
        }

        struct message data;
        memset(&data, 0, sizeof data);
        data.type = FILE_DOWNLOAD;
        data.pld_len = (int)r;

        Write_Func(fd, &data, sizeof data);
        Write_Func(fd, buf, data.pld_len);

        sent += (long long)r;
    }
    return 0;
}
