#ifndef COMMON_H
#define COMMON_H

#define __EXTENSIONS__ 1
#define _POSIX_C_SOURCE 200112L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include <unistd.h>
#include <errno.h>
#include <ctype.h>
#include <signal.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>

static const char *socket_path = NULL;
static volatile sig_atomic_t stopped = 0;

static void fail(const char *message)
{
    perror(message);
    exit(EXIT_FAILURE);
}

static void cleanup_socket(void)
{
    if (socket_path != NULL) {
        unlink(socket_path);
    }
}

static void handle_stop(int signo)
{
    (void)signo;
    stopped = 1;
}

static void install_stop_handlers(void)
{
    struct sigaction action;

    memset(&action, 0, sizeof(action));
    action.sa_handler = handle_stop;
    sigemptyset(&action.sa_mask);

    if (sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGTERM, &action, NULL) == -1) {
        fail("sigaction");
    }
}

static void make_address(struct sockaddr_un *address, const char *path)
{
    if (path[0] == '\0' || strlen(path) >= sizeof(address->sun_path)) {
        fprintf(stderr, "Invalid socket path\n");
        exit(EXIT_FAILURE);
    }

    memset(address, 0, sizeof(*address));
    address->sun_family = AF_UNIX;
    strcpy(address->sun_path, path);
}

static int create_server(const char *path)
{
    struct sockaddr_un address;
    int fd;

    make_address(&address, path);

    fd = socket(AF_UNIX, SOCK_STREAM, 0);

    if (fd == -1) {
        fail("socket");
    }

    if (bind(fd, (struct sockaddr *)&address, sizeof(address)) == -1) {
        fail("bind");
    }

    socket_path = path;

    if (atexit(cleanup_socket) != 0) {
        unlink(path);
        fprintf(stderr, "Cannot register socket cleanup\n");
        exit(EXIT_FAILURE);
    }

    if (listen(fd, SOMAXCONN) == -1) {
        fail("listen");
    }

    return fd;
}

static void make_nonblocking(int fd)
{
    int flags = fcntl(fd, F_GETFL, 0);

    if (flags == -1 ||
        fcntl(fd, F_SETFL, flags | O_NONBLOCK) == -1) {
        fail("fcntl");
    }
}

static int write_all(int fd, const char *buffer, size_t length)
{
    while (length > 0) {
        ssize_t written = write(fd, buffer, length);

        if (written == -1) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }

        if (written == 0) {
            errno = EIO;
            return -1;
        }

        buffer += written;
        length -= (size_t)written;
    }

    return 0;
}

static int receive_text(int fd)
{
    char buffer[4096];
    ssize_t length;
    size_t i;

    do {
        length = read(fd, buffer, sizeof(buffer));
    } while (length == -1 && errno == EINTR && !stopped);

    if (length == -1) {
        if (errno == EAGAIN || errno == EWOULDBLOCK ||
            errno == EINTR) {
            return 0;
        }

        perror("read");
        return -2;
    }

    if (length == 0) {
        return -1;
    }

    for (i = 0; i < (size_t)length; i++) {
        buffer[i] = (char)toupper((unsigned char)buffer[i]);
    }

    if (write_all(STDOUT_FILENO, buffer, (size_t)length) == -1) {
        fail("write");
    }

    return 1;
}

#endif
