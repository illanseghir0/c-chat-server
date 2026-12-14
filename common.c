#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <poll.h>
#include <ctype.h>

#include "msg_struct.h"



ssize_t Write_Func(int fd, const void *buf, size_t len) 
{
    size_t sent = 0;
    const char *p = buf;
    while (sent < len) 
    {
        ssize_t n = write(fd, p + sent, len - sent);
        if (n <= 0)
        { 
            return n;
        }
        sent += n;
    }
    return sent;
}



ssize_t Read_Func(int fd, void *buf, size_t len) 
{
    size_t received = 0;
    char *p = buf;
    while (received < len) 
    {
        ssize_t n = read(fd, p + received, len - received);
        if (n <= 0) 
        {
            return n;
        }
        received += n;
    }
    return received;
}



void die(int status, char* syscall) 
{
    if (status == -1) 
    {
        perror(syscall);
        exit(EXIT_FAILURE);
    }
}



void send_text(int fd, enum msg_type type, const char *txt) {
    struct message m;
    m.type = type;
    m.pld_len = (int)strlen(txt);
    m.nick_sender[0] = '\0';
    m.infos[0] = '\0';
    Write_Func(fd, &m, sizeof m);
    if (m.pld_len > 0) {
        Write_Func(fd, txt, m.pld_len);
    }
}

void send_error_msg(int fd, const char *txt) {
    send_text(fd, FILE_REJECT, txt);
}



int read_full(int fd, void* buf, int len) 
{
    int total = 0;
    while (total < len)
    {
        int n = Read_Func(fd, (char*)buf + total, len - total);
        if (n <= 0) return n;
        total += n;
    }
    return total;
}