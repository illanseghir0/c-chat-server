#ifndef SERVER_TYPES_H
#define SERVER_TYPES_H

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

#include "msg_struct.h"



typedef struct user {
    char login[NICK_LEN];
    char password[NICK_LEN];
    struct user* next;
} user_t;



typedef struct client {
    int fd;
    char nickname[NICK_LEN];
    struct sockaddr_in addr;
    time_t connected_at;
    int logged_in;
    FILE *upload_fp;
    long long upload_remaining;
    char upload_name[NICK_LEN];
    struct client* next;
    int is_admin;
} client_t;



#endif