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

#include "server_handler.h"
#include "server_type.h"
#include "files.h"
#include "common.h"
#include "msg_struct.h"


#ifndef BUFFER_SIZE
#define BUFFER_SIZE 1024
#endif

#ifndef ADMIN_NAME
#define ADMIN_NAME "Admin"
#endif
#ifndef ADMIN_PASS
#define ADMIN_PASS "Admin123"
#endif



extern client_t* clients;

client_t* find_client(int fd);
client_t* find_client_by_name(const char* nick);
void      remove_client(int fd);

user_t*   find_user(const char* login);
user_t*   add_user(const char* login, const char* password);

void broadcast_message(const char* msg, int exclude_fd);
void send_history(client_t* cli);
void log_message(const char* user, const char* dest, const char* line);



void handle_login(client_t* cli, const char* payload) {
    if (!payload) {
        send_text(cli->fd, ECHO_SEND, "Usage: /login <user> <password>\n");
        return;
    }

    char buf[BUFFER_SIZE + 1];
    strncpy(buf, payload, BUFFER_SIZE);
    buf[BUFFER_SIZE] = '\0';

    char* login = strtok(buf, " ");
    char* password = strtok(NULL, " ");
    if (!login || !password) {
        send_text(cli->fd, ECHO_SEND, "Usage: /login <user> <password>\n");
        return;
    }
    int valid = 1;
    for (char* p = login; *p; p++) {
        if (!isalnum((unsigned char)*p)) {
            valid = 0;
            break;
        }
    }
    if (!valid) {
        send_text(cli->fd, ECHO_SEND, "Login must be alphanumeric only\n");
        return;
    }
    user_t* u = find_user(login);
    client_t* existing_cli = find_client_by_name(login);
    if (existing_cli) {
        send_text(cli->fd, ECHO_SEND, "Login fail: User already connected\n");
        return;
    }

    char reply[256];

    // Admin
    if (strcmp(login, ADMIN_NAME) == 0) {
        if (strcmp(password, ADMIN_PASS) == 0) {
            cli->logged_in = 1;
            cli->is_admin = 1;
            strncpy(cli->nickname, login, NICK_LEN - 1);
            cli->nickname[NICK_LEN - 1] = '\0';
            snprintf(reply, sizeof(reply), "Admin login successful! Welcome %s\n", login);
            send_text(cli->fd, ECHO_SEND, reply);
            send_history(cli);
            printf("Admin connected: %s\n", login);
        } else {
            send_text(cli->fd, ECHO_SEND, "Login fail: Wrong admin password\n");
            cli->logged_in = 0;
        }
        return;
    }

    // Utilisateur standard
    if (!u) {
        u = add_user(login, password);
        cli->logged_in = 1;
        cli->is_admin = 0;
        strncpy(cli->nickname, login, NICK_LEN - 1);
        cli->nickname[NICK_LEN - 1] = '\0';
        snprintf(reply, sizeof(reply), "Login successful: Welcome %s!\n", login);
        send_text(cli->fd, ECHO_SEND, reply);
        send_history(cli);
        snprintf(reply, sizeof(reply), "[Server] %s has joined the chat\n", login);
        broadcast_message(reply, cli->fd);
        printf("New user '%s' logged in\n", login);
    } else {
        if (strcmp(u->password, password) == 0) {
            cli->logged_in = 1;
            cli->is_admin = 0;
            strncpy(cli->nickname, login, NICK_LEN - 1);
            cli->nickname[NICK_LEN - 1] = '\0';
            snprintf(reply, sizeof(reply), "Login successful: Welcome back %s!\n", login);
            send_text(cli->fd, ECHO_SEND, reply);
            send_history(cli);
            printf("User '%s' logged in\n", login);
        } else {
            send_text(cli->fd, ECHO_SEND, "Login fail: Wrong password\n");
            cli->logged_in = 0;
        }
    }
}




void handle_echo(client_t* cli, const char* payload) {
    if (!payload) return;

    if (payload[0] == '/') {
        send_error_msg(cli->fd, "Unknown command. Try /help\n");
        return;
    }

    char outbuf[BUFFER_SIZE + NICK_LEN + 16];
    snprintf(outbuf, sizeof outbuf, "[echo %s]: %s\n", cli->nickname, payload);
    send_text(cli->fd, ECHO_SEND, outbuf);
    log_message(cli->nickname, "all", outbuf);
}




void handle_unicast(client_t* cli, const char* dest, const char* payload) {
    if (!dest || !*dest) {
        send_text(cli->fd, ECHO_SEND, "Usage: /msg <nick> <text>\n");
        return;
    }
    client_t* to = find_client_by_name(dest);
    if (!to) {
        send_text(cli->fd, ECHO_SEND, "User not found\n");
        return;
    }

    char outbuf[BUFFER_SIZE + NICK_LEN + 8];
    snprintf(outbuf, sizeof outbuf, "[%s]: %s\n", cli->nickname, payload ? payload : "");
    send_text(to->fd, ECHO_SEND, outbuf);

    if (payload && *payload) {
        log_message(cli->nickname, to->nickname, payload);
        log_message(to->nickname, cli->nickname, payload);
    }
}




void handle_broadcast(client_t* cli, const char* payload) {
    if (!payload) return;

    char outbuf[BUFFER_SIZE + NICK_LEN + 8];
    snprintf(outbuf, sizeof outbuf, "[%s]: %s\n", cli->nickname, payload);
    broadcast_message(outbuf, cli->fd);
    log_message(cli->nickname, "all", payload);

    for (client_t* c = clients; c; c = c->next) {
        if (c->logged_in && c->fd != cli->fd) {
            log_message(c->nickname, "all", payload);
        }
    }
}



void handle_nick_list(client_t* cli) {
    if (!cli) return;

    char listbuf[4096];
    int n = snprintf(listbuf, sizeof listbuf, "Online users:\n");
    for (client_t* c = clients; c && n < (int)sizeof(listbuf); c = c->next) {
        if (c->logged_in) {
            n += snprintf(listbuf + n, sizeof(listbuf) - n, "  - %s\n", c->nickname);
        }
    }
    send_text(cli->fd, ECHO_SEND, listbuf);
}

void handle_help(client_t* cli) {
    if (!cli) return;

    const char *help_msg =
        "Commandes disponibles :\n"
        "/login <user> <password> - Se connecter\n"
        "/who                     - Liste les utilisateurs connectés\n"
        "/whois <user>            - Donne des infos sur un utilisateur\n"
        "/msg <user> <msg>        - Envoie un message privé\n"
        "/msgall <msg>            - Envoie un message à tous les utilisateurs\n"
        "/sendfile <pathfile>     - Envoie un fichier au serveur\n"
        "/listfiles               - Affiche les fichiers disponibles\n"
        "/getfile <filename>      - Télécharge un fichier disponible\n"
        "/ban <user>              - Bannir un utilisateur (admin)\n"
        "/quit                    - Quitter le serveur\n"
        "/help                    - Affiche cette aide\n";

    send_text(cli->fd, ECHO_SEND, help_msg);
}





void handle_nick_infos(client_t* cli, const char* target) {
    if (!target || !*target) {
        send_text(cli->fd, ECHO_SEND, "Usage: /whois <nickname>\n");
        return;
    }

    client_t* t = find_client_by_name(target);
    if (!t) {
        send_text(cli->fd, ECHO_SEND, "User not found\n");
        return;
    }

    char when[32] = "unknown";
    struct tm* tmv = localtime(&t->connected_at);
    if (tmv) strftime(when, sizeof when, "%Y/%m/%d@%H:%M", tmv);

    char reply[256];
    snprintf(reply, sizeof reply, "%s connected since %s, IP %s port %d\n", t->nickname, when, inet_ntoa(t->addr.sin_addr), ntohs(t->addr.sin_port));
    send_text(cli->fd, ECHO_SEND, reply);
}




void handle_file_upload(client_t* cli, struct message* msg) {
    if (!cli->logged_in) {
        send_error_msg(cli->fd, "Login required. Please /login <user> <password>");
        return;
    }

    char sizebuf[64] = {0};

    // lecture taille (ASCII) dans payload
    if (msg->pld_len <= 0 || msg->pld_len >= (int)sizeof(sizebuf)) {
        send_error_msg(cli->fd, "Invalid size header");
        return;
    }

    int n = read_full(cli->fd, sizebuf, msg->pld_len);
    if (n <= 0) {
        remove_client(cli->fd);
        return;
    }
    sizebuf[n] = '\0';
    long long total = atoll(sizebuf);
    if (total <= 0) {
        send_error_msg(cli->fd, "Size must be > 0");
        return;
    }

    ensure_files_dir();

    char path[512];
    if (build_filepath(path, sizeof path, msg->infos) < 0) {
        send_error_msg(cli->fd, "Invalid filename");
        return;
    }

    FILE* fp = fopen(path, "wb");
    if (!fp) {
        send_error_msg(cli->fd, "Cannot open destination");
        return;
    }

    cli->upload_fp = fp;
    cli->upload_remaining = total;
    strncpy(cli->upload_name, msg->infos, sizeof(cli->upload_name) - 1);
    cli->upload_name[sizeof(cli->upload_name) - 1] = '\0';

    send_text(cli->fd, FILE_ACCEPT, "READY");
}




void handle_file_send(client_t* cli, struct message* msg) {
    if (!cli->upload_fp) {
        // discard payload if any
        int to_discard = msg->pld_len;
        char sink[4096];
        while (to_discard > 0) {
            int chunk = to_discard > (int)sizeof(sink) ? (int)sizeof(sink) : to_discard;
            int n = read_full(cli->fd, sink, chunk);
            if (n <= 0) break;
            to_discard -= n;
        }
        send_error_msg(cli->fd, "No upload in progress");
        return;
    }

    int rlen = msg->pld_len;
    if (rlen <= 0) {
        send_error_msg(cli->fd, "Empty chunk");
        return;
    }

    char* buf = (char*)malloc((size_t)rlen);
    if (!buf) { remove_client(cli->fd); return; }

    int n = read_full(cli->fd, buf, rlen);
    if (n <= 0) { free(buf); remove_client(cli->fd); return; }

    size_t wn = fwrite(buf, 1, (size_t)rlen, cli->upload_fp);
    free(buf);

    if (wn != (size_t)rlen) {
        fclose(cli->upload_fp);
        cli->upload_fp = NULL;
        cli->upload_remaining = 0;
        send_error_msg(cli->fd, "Write error");
        return;
    }

    cli->upload_remaining -= rlen;

    if (cli->upload_remaining == 0) {
        fclose(cli->upload_fp);
        cli->upload_fp = NULL;
        send_text(cli->fd, FILE_ACK, "UPLOAD OK");
        cli->upload_name[0] = '\0';
    }
}



void handle_file_list(client_t* cli) {
    if (!cli->logged_in) {
        send_error_msg(cli->fd, "Login required. Please /login <user> <password>");
        return;
    }
    send_file_list(cli->fd);
}




void handle_file_download(client_t* cli, struct message* msg) {
    if (!cli->logged_in) {
        send_error_msg(cli->fd, "Login required. Please /login <user> <password>");
        return;
    }

    ensure_files_dir();

    char path[512];
    if (build_filepath(path, sizeof path, msg->infos) < 0) {
        send_error_msg(cli->fd, "Invalid filename");
        return;
    }

    FILE* fp = fopen(path, "rb");
    if (!fp) {
        send_error_msg(cli->fd, "Not found");
        return;
    }

    // calcul taille
    fseeko(fp, 0, SEEK_END);
    long long total = (long long)ftello(fp);
    fseeko(fp, 0, SEEK_SET);


    char sizebuf[64];
    snprintf(sizebuf, sizeof sizebuf, "%lld", total);
    send_text(cli->fd, FILE_ACCEPT, sizebuf);

    if (send_file_download(cli->fd, fp, total) < 0) {
        fclose(fp);
        return;
    }

    fclose(fp);
    send_text(cli->fd, FILE_ACK, "DONE");
}


void handle_ban(client_t* cli, const char* target) {
    if (!cli->is_admin) {
        send_text(cli->fd, ECHO_SEND, "Error: Only admins can use /ban\n");
        return;
    }

    // trim
    while (target && isspace((unsigned char)*target)) target++;
    if (!target || !*target) {
        send_text(cli->fd, ECHO_SEND, "Usage: /ban <nickname>\n");
        return;
    }

    client_t* t = find_client_by_name(target);
    if (!t) {
        send_text(cli->fd, ECHO_SEND, "User not found\n");
        return;
    }

    send_text(t->fd, ECHO_SEND, "You have been banned by the admin\n");
    remove_client(t->fd);

    char outbuf[256];
    snprintf(outbuf, sizeof outbuf, "[Server] User %s has been banned by admin %s\n", target, cli->nickname);
    broadcast_message(outbuf, -1);
}
