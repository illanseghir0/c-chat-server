#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "msg_struct.h"
#include "common.h"

#define BUFFER_SIZE 1024

int handle_connect(const char* server_name, const char* server_port) 
{
    struct addrinfo hints, *result, *rp;
    int sfd;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    if(getaddrinfo(server_name, server_port, &hints, &result) != 0) 
    {
        perror("getaddrinfo");
        exit(EXIT_FAILURE);
    }

    for(rp = result; rp != NULL; rp = rp->ai_next) 
    {
        sfd = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if(sfd == -1) continue;
        if(connect(sfd, rp->ai_addr, rp->ai_addrlen) != -1) break;
        close(sfd);
    }

    if(rp == NULL) 
    {
        fprintf(stderr, "Could not connect\n");
        exit(EXIT_FAILURE);
    }

    freeaddrinfo(result);
    return sfd;
}


// Helpers d'envoi clie -> serv

static void client_send_header_only(int fd, enum msg_type type) {
    struct message m;
    memset(&m, 0, sizeof m);
    m.type = type;
    m.pld_len = 0;
    Write_Func(fd, &m, sizeof m);
}

static void client_send_text(int fd, enum msg_type type, const char *txt) {
    struct message m;
    memset(&m, 0, sizeof m);
    m.type = type;
    m.pld_len = (int)strlen(txt);
    Write_Func(fd, &m, sizeof m);
    if (m.pld_len > 0) {
        Write_Func(fd, txt, m.pld_len);
    }
}

static void client_send_infos_and_text(int fd, enum msg_type type, const char *infos, const char *txt) {
    struct message m;
    memset(&m, 0, sizeof m);
    m.type = type;
    strncpy(m.infos, infos, sizeof(m.infos)-1);
    m.pld_len = (int)strlen(txt);
    Write_Func(fd, &m, sizeof m);
    if (m.pld_len > 0) {
        Write_Func(fd, txt, m.pld_len);
    }
}


int main(int argc, char* argv[]) 
{
    if(argc != 3) 
    {
        printf("Usage: %s <server_name> <server_port>\n", argv[0]);
        return EXIT_FAILURE;
    }
    setvbuf(stdout, NULL, _IOLBF, 0);  // line-buffered even when output is piped (demo.sh, CI)

    int sockfd = handle_connect(argv[1], argv[2]);
    printf("Connected to server %s:%s\n", argv[1], argv[2]);

    struct pollfd pfds[2];
    pfds[0].fd = STDIN_FILENO; pfds[0].events = POLLIN;
    pfds[1].fd = sockfd; pfds[1].events = POLLIN;

    while(1) 
    {
        if(poll(pfds, 2, -1) < 0) { perror("poll"); break; }

        // Entrée clavier
        if(pfds[0].revents & POLLIN) 
        {
            char buffer[BUFFER_SIZE];
            if(!fgets(buffer, sizeof buffer, stdin)) break;
            buffer[strcspn(buffer, "\n")] = 0;

            if (strcmp(buffer, "/quit") == 0) 
            {
                printf("Disconnecting...\n");
                close(sockfd); 
                exit(EXIT_SUCCESS);
            }

            if(strncmp(buffer, "/login ", 7) == 0) 
            {
                client_send_text(sockfd, LOGIN, buffer + 7);
            } 
            else if (strcmp(buffer, "/who") == 0) 
            {
                client_send_header_only(sockfd, NICKNAME_LIST);
            }
            else if (strncmp(buffer, "/whois ", 7) == 0)
            {
                client_send_infos_and_text(sockfd, NICKNAME_INFOS, buffer + 7, buffer + 7);
            }
            else if(strncmp(buffer, "/msgall ", 8) == 0) 
            {
                client_send_text(sockfd, BROADCAST_SEND, buffer + 8);
            } 
            else if(strncmp(buffer, "/msg ", 5) == 0) 
            {
                char* space = strchr(buffer + 5, ' ');
                if(!space) { 
                    printf("Usage: /msg <user> <text>\n"); 
                    continue; 
                }
                *space = 0;
                client_send_infos_and_text(sockfd, UNICAST_SEND, buffer + 5, space + 1);
            }
            else if (strncmp(buffer, "/help", 5) == 0)  
            {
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

            printf("%s\n", help_msg);
            }
            else if (strncmp(buffer, "/sendfile ", 10) == 0)
            {
                const char *path = buffer + 10;
                if (!*path) { 
                    printf("Usage: /sendfile <path>\n");
                    continue;
                }

                FILE *fp = fopen(path, "rb"); // ouverture fichier local
                if (!fp) {
                    perror("fopen");
                    continue;
                }
            
                const char *base = strrchr(path, '/');
                base = base ? base + 1 : path;

            
                fseeko(fp, 0, SEEK_END);
                long long total = (long long)ftello(fp);
                fseeko(fp, 0, SEEK_SET);


                if (total <= 0) { 
                    printf("Empty or invalid file\n"); 
                    fclose(fp); 
                    continue; 
                }

                char sizebuf[64];
                snprintf(sizebuf, sizeof sizebuf, "%lld", total);
                client_send_infos_and_text(sockfd, FILE_UPLOAD, base, sizebuf);
            
                struct message resp;
                int n = Read_Func(sockfd, &resp, sizeof resp);

                if (n <= 0) { 
                    printf("Disconnected\n"); 
                    fclose(fp); 
                    break; 
                }
            
                char reply[256] = {0};
                if (resp.pld_len > 0) {
                    Read_Func(sockfd, reply, resp.pld_len);
                    reply[resp.pld_len] = '\0';
                }
                if (resp.type != FILE_ACCEPT) {
                    printf("Upload rejected: %s\n", reply[0]?reply:"");
                    fclose(fp);
                    continue;
                }

                const size_t CHUNK = 4096; // envoi chunks (4ko ~ 4096 car 2^12)
                char buf[4096];
                long long sent = 0;
                while (sent < total) {
                    size_t to_read = (size_t)((total - sent) < (long long)CHUNK ? (total - sent) : (long long)CHUNK);
                    size_t r = fread(buf, 1, to_read, fp);
                    if (r == 0) { perror("fread"); break; }
            
                    struct message cm;
                    memset(&cm, 0, sizeof cm);
                    cm.type = FILE_SEND;
                    cm.pld_len = (int)r;
            
                    Write_Func(sockfd, &cm, sizeof cm);
                    Write_Func(sockfd, buf, cm.pld_len); // payload binaire

                    sent += (long long)r;
                }

                fclose(fp);

                if (sent != total) { 
                    printf("Upload aborted\n"); 
                    continue; 
                }

                n = Read_Func(sockfd, &resp, sizeof resp); // ACK
                if (n <= 0) { 
                    printf("Disconnected before ACK\n"); 
                    break;
                }
            
                memset(reply, 0, sizeof reply);

                if (resp.pld_len > 0) {
                    Read_Func(sockfd, reply, resp.pld_len);
                    reply[resp.pld_len] = '\0';
                }
                if (resp.type == FILE_ACK) {
                    printf("%s\n", reply[0]?reply:"UPLOAD OK");
                } else {
                    printf("Unexpected end (type=%d)\n", resp.type);
                }
            }
            else if (strncmp(buffer, "/listfiles", 10) == 0) 
            {
                client_send_header_only(sockfd, FILE_LIST);
    
                while (1) {
                    struct message resp;
                    int r = Read_Func(sockfd, &resp, sizeof resp);
                    if (r <= 0) {
                        fprintf(stderr, "Disconnected\n");
                        break;
                    }
            
                    if (resp.type != FILE_LIST) {
                        fprintf(stderr, "Unexpected message type=%d\n", resp.type);
                        break;
                    }
            
                    if (resp.pld_len > 0) {
                        char buf[BUFFER_SIZE];
                        r = Read_Func(sockfd, buf, resp.pld_len);
                        if (r <= 0) {
                            break;
                        }
                        buf[r] = '\0';
            
                        if (strcmp(buf, "END") == 0) {
                            break;
                        }
                        
                        printf("%s\n", buf);
                    }
                }
            }
            else if (strncmp(buffer, "/getfile ", 9) == 0)
            {
                const char *path = buffer + 9;
                if (!*path) { 
                    printf("Usage: /getfile <filename>\n"); 
                    continue; 
                }
            
                const char *base = strrchr(path, '/');
                base = base ? base + 1 : path;

                client_send_infos_and_text(sockfd, FILE_DOWNLOAD, base, "");
            
                struct message resp;
                int n = Read_Func(sockfd, &resp, sizeof resp);
                if (n <= 0) { 
                    printf("Disconnected\n"); 
                    break; 
                }
            
                char reply[256] = {0};
                if (resp.pld_len > 0) {
                    int r = Read_Func(sockfd, reply, resp.pld_len);
                    if (r <= 0) { 
                        printf("Disconnected\n"); 
                        break; 
                    }
                    reply[r] = '\0';
                }
            
                if (resp.type == FILE_REJECT) {
                    printf("Download refused: %s\n", reply[0]?reply:"");
                    continue;
                }
                if (resp.type != FILE_ACCEPT) {
                    printf("Unexpected response (type=%d)\n", resp.type);
                    continue;
                }
            
                long long total = atoll(reply);
                if (total <= 0) { 
                    printf("Invalid file size\n"); 
                    continue; 
                }
            
                FILE *out = fopen(base, "wb"); //open file en local
                if (!out) { 
                    perror("fopen"); 
                    continue; 
                }

                long long received = 0; // réception chunks
                while (received < total) {
                    struct message chunk;
                    n = Read_Func(sockfd, &chunk, sizeof chunk);
                    if (n <= 0) { printf("Disconnected during data\n"); break; }
            
                    if (chunk.type != FILE_DOWNLOAD) {
                        printf("Unexpected message type=%d during data\n", chunk.type);
                        break;
                    }
            
                    if (chunk.pld_len > 0) {
                        char buf[4096];
                        int left = chunk.pld_len;
                        while (left > 0) {
                            int to_read = left > (int)sizeof(buf) ? (int)sizeof(buf) : left;
                            int r = Read_Func(sockfd, buf, to_read);
                            if (r <= 0) { 
                                printf("Disconnected during payload\n"); 
                                left = -1; 
                                break; 
                            }
                            fwrite(buf, 1, (size_t)r, out);
                            left -= r;
                            received += r;
                        }
                        if (left < 0) break;
                    }
                }

                fclose(out);
                
                if (received != total) {
                    printf("Download aborted (%lld/%lld)\n", (long long)received, (long long)total);
                    continue;
                }
            
                n = Read_Func(sockfd, &resp, sizeof resp); // ACK
                if (n <= 0) { 
                    printf("Disconnected before ACK\n"); 
                    break; 
                }
            
                memset(reply, 0, sizeof reply);
                if (resp.pld_len > 0) {
                    int r = Read_Func(sockfd, reply, resp.pld_len);
                    if (r > 0) reply[r] = '\0';
                }
            
                if (resp.type == FILE_ACK) {
                    printf("Download OK: %s (%lld bytes)\n", base, (long long)total);
                } else {
                    printf("Unexpected end (type=%d)\n", resp.type);
                }
            }
            else
            {
                client_send_text(sockfd, ECHO_SEND, buffer); // echo défaut
            }

            pfds[0].revents = 0;
        }

        // Messages serveur
        if (pfds[1].revents & POLLIN) 
        {
            struct message msg;
            int n = Read_Func(sockfd, &msg, sizeof(msg));
            if (n <= 0) break;

            char buffer[BUFFER_SIZE] = {0};

            if (msg.pld_len > 0) 
            {
                Read_Func(sockfd, buffer, msg.pld_len);
                buffer[msg.pld_len] = '\0';
            }

            if (msg.type == HISTORY_SEND) 
            {
                // Affichage de l’historique ligne par ligne
                printf("%s\n", buffer);
            } 
            else 
            {
                // Messages classiques (echo, broadcast, etc.)
                printf("%s\n", buffer);
            }
            if (msg.type == BAN_USER)
            {
                printf("%s\n", buffer[0] ? buffer : "[Server] : You have been banned by the administrator.");
                close(sockfd);
                exit(EXIT_SUCCESS);
            }

            pfds[1].revents = 0;
        }
    }

    close(sockfd);
    return 0;
}
