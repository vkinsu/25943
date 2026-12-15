#ifdef __sun
#define __EXTENSIONS__
#else
#define _GNU_SOURCE
#endif

#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/un.h>
#include <unistd.h>

#include "client_output.h"

#define MAX_CLIENTS 64
#define BUF_SIZE 1024

static volatile sig_atomic_t running = 1;
static struct client_output outputs[MAX_CLIENTS + 1];

static void handle_sigint(int sig) {
    (void)sig;
    running = 0;
}

static void close_client(struct pollfd *p, int idx) {
    finish_client_output(&outputs[idx]);
    close(p->fd);
    p->fd = -1;
}

static void read_client(struct pollfd *client, int index) {
    char buffer[BUF_SIZE];
    ssize_t count = read(client->fd, buffer, sizeof(buffer));

    if (count < 0 && errno == EINTR) {
        return;
    }
    if (count <= 0) {
        if (count < 0) {
            perror("read socket");
        }
        close_client(client, index);
        return;
    }
    append_client_data(&outputs[index], buffer, (size_t)count);
}

int main(void) {
    signal(SIGTTOU, SIG_IGN);

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = handle_sigint;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    int listen_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (listen_fd == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    unlink(SOCKET_PATH);

    struct sockaddr_un addr;
    init_socket_address(&addr);

    if (bind(listen_fd, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        perror("bind");
        close(listen_fd);
        return EXIT_FAILURE;
    }

    if (listen(listen_fd, 16) == -1) {
        perror("listen");
        close(listen_fd);
        unlink(SOCKET_PATH);
        return EXIT_FAILURE;
    }

    struct pollfd fds[MAX_CLIENTS + 1];
    fds[0].fd = listen_fd;
    fds[0].events = POLLIN;
    for (int i = 1; i <= MAX_CLIENTS; i++) {
        fds[i].fd = -1;
        fds[i].events = POLLIN;
    }

    fprintf(stderr, "Waiting for clients on %s\n", SOCKET_PATH);
    int status = EXIT_SUCCESS;
    unsigned long connection_count = 0;

    while (running) {
        /* Bound the wait if a stop signal arrives just before poll. */
        int ready = poll(fds, MAX_CLIENTS + 1, 250);
        if (ready < 0) {
            if (errno == EINTR) {
                continue;
            }
            perror("poll");
            status = EXIT_FAILURE;
            break;
        }
        if (ready == 0 || !running) {
            continue;
        }

        if (fds[0].revents & POLLIN) {
            int client_fd = accept(listen_fd, NULL, NULL);
            if (client_fd >= 0) {
                bool placed = false;
                for (int i = 1; i <= MAX_CLIENTS; i++) {
                    if (fds[i].fd == -1) {
                        fds[i].fd = client_fd;
                        fds[i].events = POLLIN;
                        outputs[i].number = ++connection_count;
                        placed = true;
                        break;
                    }
                }
                if (!placed) {
                    fprintf(stderr, "Max clients reached, rejecting connection\n");
                    close(client_fd);
                }
            } else if (errno != EINTR) {
                perror("accept");
            }
        }

        for (int i = 1; i <= MAX_CLIENTS; i++) {
            if (fds[i].fd == -1) {
                continue;
            }
            if (fds[i].revents & (POLLIN | POLLHUP | POLLERR)) {
                read_client(&fds[i], i);
            }
        }
    }

    for (int i = 1; i <= MAX_CLIENTS; i++) {
        if (fds[i].fd != -1) {
            close_client(&fds[i], i);
        }
    }
    close(listen_fd);
    unlink(SOCKET_PATH);
    return status;
}
