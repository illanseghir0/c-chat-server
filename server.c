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
#include "common.h"
#include "files.h"
#include "server_type.h"
#include "server_handler.h"

#define MAX_CLIENTS 100
#define BUFFER_SIZE 1024
#define HISTORY_DIR "history/"


client_t* clients = NULL;
user_t* users = NULL;

// Gestion des clients
void add_client(int fd, struct sockaddr_in addr) 
{
    client_t* c = malloc(sizeof(client_t));
    if (!c) { perror("malloc"); exit(EXIT_FAILURE); }
    c->fd = fd;
    c->nickname[0] = '\0';
    c->addr = addr;
    c->connected_at = time(NULL);
    c->logged_in = 0;
    c->upload_fp = NULL;
    c->upload_remaining = 0;
    c->upload_name[0] = '\0';
    c->next = clients;
    clients = c;
}



void remove_client(int fd) 
{
    client_t** curr = &clients;
    while (*curr) {
        if ((*curr)->fd == fd) {
            client_t* tmp = *curr;
            *curr = tmp->next;
            close(tmp->fd);
            free(tmp);
            return;
        }
        curr = &(*curr)->next;
    }
}



client_t* find_client(int fd)
{
    client_t* c = clients;
    while (c) { if (c->fd == fd) return c; c = c->next; }
    return NULL;
}



client_t* find_client_by_name(const char* nick) 
{
    client_t* c = clients;
    while (c) { if (c->logged_in && strcmp(c->nickname, nick) == 0) return c; c = c->next; }
    return NULL;
}



// Gestion des utilisateurs
user_t* find_user(const char* login) 
{
    user_t* u = users;
    while (u) { if (strcmp(u->login, login) == 0) return u; u = u->next; }
    return NULL;
}



user_t* add_user(const char* login, const char* password) 
{
    user_t* u = malloc(sizeof(user_t));
    if (!u) { perror("malloc"); exit(EXIT_FAILURE); }
    strncpy(u->login, login, NICK_LEN-1); u->login[NICK_LEN-1] = 0;
    strncpy(u->password, password, NICK_LEN-1); u->password[NICK_LEN-1] = 0;
    u->next = users;
    users = u;
    return u;
}



// Communication 
void broadcast_message(const char* msg, int exclude_fd) 
{
    for (client_t* c = clients; c; c = c->next) {
        if (c->fd != exclude_fd && c->logged_in) {
            send_text(c->fd, ECHO_SEND, msg);
        }
    }
}



// Historique
void ensure_history_dir() 
{
    struct stat st = {0};
    if (stat(HISTORY_DIR, &st) == -1) mkdir(HISTORY_DIR, 0700);
}



void log_message(const char* user, const char* dest, const char* line) 
{
    ensure_history_dir();
    char path[256];
    snprintf(path, sizeof(path), "%s%s.log", HISTORY_DIR, user);
    FILE* f = fopen(path, "a");
    if (f) {
        if (dest)
            fprintf(f, "[%s -> %s]: %s\n", user, dest, line);
        else
            fprintf(f, "[%s -> all]: %s\n", user, line);
        fclose(f);
    }
}



void send_history(client_t* cli) 
{
    ensure_history_dir();
    char path[256];
    snprintf(path, sizeof(path), "%s%s.log", HISTORY_DIR, cli->nickname);
    FILE* f = fopen(path, "r");
    if (!f) return;

    char line[BUFFER_SIZE];
    send_text(cli->fd, HISTORY_SEND, "==============================\nHere is your chat history:\n==============================\n");

    while (fgets(line, sizeof(line), f)) 
    {
        line[strcspn(line, "\n")] = '\0';
        send_text(cli->fd, HISTORY_SEND, line);
    }

    send_text(cli->fd, HISTORY_SEND, "==============================\n");

    fclose(f);
}



int main(int argc, char* argv[]) 
{
    if (argc != 2) { 
        fprintf(stderr, "Usage: %s <port>\n", argv[0]); exit(EXIT_FAILURE); 
    }

    int port = atoi(argv[1]);
    int server_fd;
    struct sockaddr_in addr;
    struct pollfd fds[MAX_CLIENTS];
    int nfds = 1;

    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) { perror("socket"); exit(EXIT_FAILURE); }

    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(port);

    if (bind(server_fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) { perror("bind"); close(server_fd); exit(EXIT_FAILURE); }
    if (listen(server_fd, 5) < 0) { perror("listen"); close(server_fd); exit(EXIT_FAILURE); }

    fds[0].fd = server_fd;
    fds[0].events = POLLIN;

    printf("Server listening on port %d...\n", port);

    while (1) {
        int ret = poll(fds, nfds, -1);
        if (ret < 0) { perror("poll"); break; }

        // Nouvelle connexion
        if (fds[0].revents & POLLIN) {
            struct sockaddr_in cli_addr;
            socklen_t addrlen = sizeof(cli_addr);
            int new_fd = accept(server_fd, (struct sockaddr*)&cli_addr, &addrlen);
            if (new_fd < 0) { perror("accept"); continue; }

            if (nfds < MAX_CLIENTS) {
                fds[nfds].fd = new_fd; fds[nfds].events = POLLIN;
                nfds++;
                add_client(new_fd, cli_addr);
                printf("New client connected: fd=%d, ip=%s, port=%d\n", new_fd, inet_ntoa(cli_addr.sin_addr), ntohs(cli_addr.sin_port));
                send_text(new_fd, ECHO_SEND, "Welcome, if you need help type /help ! Please login with /login <user> <password>\n");
            } else {
                printf("Too many clients, rejecting connection.\n");
                close(new_fd);
            }
        }

        // Messages clients
        for (int i = 1; i < nfds; i++) {
            if (!(fds[i].revents & POLLIN)) continue;

            struct message msg;
            int nbytes = read_full(fds[i].fd, &msg, sizeof(msg));
        
            if (nbytes <= 0) {
                printf("Client fd=%d disconnected\n", fds[i].fd);
                remove_client(fds[i].fd);
                fds[i] = fds[nfds-1]; nfds--; i--;
                continue;
            }

            client_t* cli = find_client(fds[i].fd);
            if (!cli) continue;

            char payload[BUFFER_SIZE] = {0};
            if (msg.type != FILE_UPLOAD && msg.type != FILE_SEND) {
                if (msg.pld_len > 0) {
                    nbytes = read_full(fds[i].fd, payload, msg.pld_len);
                    if (nbytes <= 0) {
                        printf("Client fd=%d disconnected during payload\n", fds[i].fd);
                        remove_client(fds[i].fd);
                        fds[i] = fds[nfds-1]; nfds--; i--;
                        continue;
                    }
                    payload[nbytes] = '\0';
                }
            }

            // Login
            if (msg.type == LOGIN) {
                handle_login(cli, payload);
                continue;
            }

            // Vérification login
            if (!cli->logged_in) {
                send_error_msg(cli->fd, "Login required. Please /login <user> <password>");
                continue;
            }

            // Commandes
            if (msg.type == NICKNAME_LIST) 
            {
                handle_nick_list(cli);
            } 
            else if(msg.type == NICKNAME_INFOS) 
            {
                handle_nick_infos(cli, payload);
            }
            if (msg.type == ECHO_SEND && strncmp(payload, "/ban ", 5) == 0) {
                handle_ban(cli, payload + 5);
                continue;
            }
            if (msg.type == BROADCAST_SEND) 
            {
                handle_broadcast(cli, payload);
            }
            else if (msg.type == UNICAST_SEND) 
            {
                handle_unicast(cli, msg.infos, payload);
            }
            else if (msg.type == ECHO_SEND) 
            {
                handle_echo(cli, payload);
            }
            else if (msg.type == FILE_UPLOAD)
            {
                handle_file_upload(cli, &msg);
            }
            else if (msg.type == FILE_SEND)
            {
                handle_file_send(cli, &msg);
            }
            else if (msg.type == FILE_LIST) 
            {
                handle_file_list(cli);
            }
            else if (msg.type == FILE_DOWNLOAD)
            {
                handle_file_download(cli, &msg);
            }
            else if (msg.type == ECHO_SEND && strncmp(payload, "/help", 5) == 0) 
            {
                handle_help(cli);
            }
        }
    }

    close(server_fd);
    return 0;
}