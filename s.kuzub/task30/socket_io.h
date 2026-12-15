#ifndef SOCKET_IO_H
#define SOCKET_IO_H

#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>

#define DEFAULT_SOCKET_PATH "task30.sock"

enum { BUFFER_SIZE = 256, MAX_CLIENTS = 32 };

int open_socket(const char *path, struct sockaddr_un *addr, socklen_t *len);
int start_server(const char *path, int backlog);
int accept_client(int listener);
int add_socket_flags(int fd, int flags);

ssize_t read_chunk(int fd, char *buf, size_t size);
int write_all(int fd, const char *buf, size_t size);
int print_uppercase(char *buf, size_t size);

#endif
