CC = gcc
CFLAGS = -Wall -Werror -g

# Fichiers sources
CLIENT_SRC = client.c
SERVER_SRC = server.c
COMMON_SRC = common.c
FILES_SRC  = files.c
HANDLER_SRC = server_handler.c

# Fichiers objets
CLIENT_OBJ = $(CLIENT_SRC:.c=.o) common.o
SERVER_OBJ = $(SERVER_SRC:.c=.o) common.o files.o server_handler.o

# Exécutables
CLIENT = client
SERVER = server

all: $(CLIENT) $(SERVER)

$(CLIENT): $(CLIENT_OBJ)
	$(CC) $(CFLAGS) -o $@ $^

$(SERVER): $(SERVER_OBJ)
	$(CC) $(CFLAGS) -o $@ $^

%.o: %.c
	$(CC) $(CFLAGS) -c $<

clean:
	rm -f *.o $(CLIENT) $(SERVER)
