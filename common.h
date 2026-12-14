#ifndef COMMON_H
#define COMMON_H

#include <sys/types.h>

#define MSG_LEN 1024
#define SERV_PORT "8080"
#define SERV_ADDR "127.0.0.1"


ssize_t Write_Func(int fd, const void *buf, size_t len);
ssize_t Read_Func(int fd, void *buf, size_t len);

void die(int status, char* syscall);

void send_text(int fd, enum msg_type type, const char *txt);
void send_error_msg(int fd, const char *txt);

int read_full(int fd, void* buf, int len);


struct info{
    short s;
    long l;
};

#endif