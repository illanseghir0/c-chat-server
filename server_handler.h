#ifndef SERVER_HANDLER_H
#define SERVER_HANDLER_H

#include "server_type.h"
#include "msg_struct.h"
#include "common.h"
#include "files.h"



void handle_login(client_t* cli, const char* payload);

void handle_echo(client_t* cli, const char* payload);

void handle_unicast(client_t* cli, const char* dest, const char* payload);

void handle_broadcast(client_t* cli, const char* payload);

void handle_nick_list(client_t* cli);

void handle_nick_infos(client_t* cli, const char* target);

void handle_file_upload(client_t* cli, struct message* msg);

void handle_file_send(client_t* cli, struct message* msg);

void handle_file_list(client_t* cli);

void handle_file_download(client_t* cli, struct message* msg);

void handle_ban(client_t* cli, const char* target);

void handle_help(client_t* cli);

#endif