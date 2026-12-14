# Multi-client chat server in C (POSIX sockets)

[![Build and test](https://github.com/illanseghir0/c-chat-server/actions/workflows/ci.yml/badge.svg)](https://github.com/illanseghir0/c-chat-server/actions/workflows/ci.yml)
[![Open in GitHub Codespaces](https://github.com/codespaces/badge.svg)](https://codespaces.new/illanseghir0/c-chat-server)

An IRC-style chat over TCP: one server, any number of clients.
It offers accounts, private and public messages, per-user history, file upload and download, and an admin who can ban users.
It is written in C with the POSIX socket API and a single-threaded `poll()` loop, with no external library.

Network programming project, ENSEIRB-MATMECA, Telecommunications, 2nd year (fall 2025). Pair project.

## Demo

`./demo.sh` builds the project, starts a server and three scripted clients, prints the conversation, then checks the results. Real output:

```text
[alice] Login successful: Welcome alice!
[bob] Login successful: Welcome bob!
[alice] [Server] bob has joined the chat
[bob] [alice]: Hello everyone!
[bob] Online users:
[bob]   - alice
[bob]   - bob
[alice] UPLOAD OK
[alice] [bob]: Thanks, I'll read your notes
[bob] notes.txt
[bob] Download OK: notes.txt (25 bytes)
[admin] Admin login successful! Welcome Admin
[bob] You have been banned by the admin
[alice] [Server] User bob has been banned by admin Admin
All checks passed.
```

The same script runs on every push ([CI](.github/workflows/ci.yml)). It compiles with `-Wall -Werror` on Linux and checks four things:
- the broadcast arrives;
- the private message arrives;
- the downloaded file is byte-identical to the uploaded one;
- the ban works.

### Try it yourself

In a browser with no install: click **Open in GitHub Codespaces** above, then open 3 terminals. Locally on Linux or macOS:

```sh
make
./server 7777                  # terminal 1
./client 127.0.0.1 7777        # terminals 2 and 3, then: /login alice pw, /help
```

## Commands

| Command | Effect |
|---|---|
| `/login <user> <password>` | Log in, creating the account on first use. Your history is replayed |
| `/who`, `/whois <user>` | List online users / show when a user connected |
| `/msgall <text>` | Message every logged-in user (not echoed to the sender) |
| `/msg <user> <text>` | Private message, with an error if the user does not exist |
| `/sendfile <path>`, `/listfiles`, `/getfile <name>` | Upload a file to the server, list stored files, download one |
| `/ban <user>` | Admin only: disconnect a user and tell everyone |
| `/help`, `/quit` | Help, disconnect (Ctrl+D also works) |

The admin account is `Admin` with password `Admin123`. This is a demo default, which you can change at compile time: `make CFLAGS='-Wall -Werror -DADMIN_PASS=\"...\"'`.

## How it works

- **Protocol**: every message is a fixed-size header (`struct message`: payload length, sender, message type, extra field) followed by a variable-length payload. `common.c` loops on `read`/`write` until every byte is transferred, because TCP can split or merge sends.
- **Server**: a single `poll()` loop watches the listening socket and every client socket; no threads. Clients and accounts are kept in linked lists.
- **Files**: uploads go to `files/` in 4 KB chunks with the size announced first. Each user's history is appended to `history/<user>`.
- **Client**: `poll()` on the keyboard and the socket at the same time, so incoming messages show up while you type.

| File | Content |
|---|---|
| `server.c` | Socket setup, `poll()` loop, client/user lists, history |
| `server_handler.c/.h` | One handler per command (login, messages, files, ban) |
| `client.c` | Command parsing, upload/download, display |
| `common.c/.h` | Full-length `read`/`write` and message sending helpers |
| `files.c/.h` | Server-side file storage |
| `msg_struct.h`, `server_type.h` | Protocol header and message types; client/user structs |

Code comments and some messages are in French.

## Limitations

- Passwords are stored in plain text, in memory only: accounts disappear when the server stops.
- `/ban` disconnects the user, but the account can log in again.
- No encryption (plain TCP): this is a learning project, not something to expose on the Internet.
- The client waits synchronously for the server's answer during a file transfer.

## Who did what

Pair project with Thomas Ferreira. Each of us implemented about half of the requirements:
- **Illan Seghir**:
  - client `poll()` loop, `/quit` and Ctrl+D;
  - `/who`, `/whois`, `/msgall`, `/msg`;
  - file upload, listing and download;
  - the refactoring into `common.c`, `files.c`, `server_handler.c` and `server_type.h`.
- **Thomas Ferreira**:
  - multi-client server and client list;
  - message header handling and robust `read`/`write`;
  - `/login`, history, admin `/ban`, `/help`;
  - Makefile.

The TCP client/server skeleton and the base of `msg_struct.h` came from the course.

## Changes since the graded version

- Files and history are now stored inside the project folder (they used to go to `../`).
- The client's output is line-buffered, so it can be piped.
- Added `demo.sh` and the CI workflow.
