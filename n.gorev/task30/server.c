#ifdef __sun
#define __EXTENSIONS__
#else
#define _POSIX_C_SOURCE 200809L
#endif

#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#define SOCKET_PATH "/tmp/uds_lab30.sock"

static int open_listener(int backlog)
{
    struct sockaddr_un address = {.sun_family = AF_UNIX, .sun_path = SOCKET_PATH};
    int listener = socket(AF_UNIX, SOCK_STREAM, 0);
    if (listener == -1) {
        perror("socket");
        return -1;
    }

    if (bind(listener, (struct sockaddr *)&address, sizeof address) == -1) {
        perror("bind " SOCKET_PATH);
        close(listener);
        return -1;
    }
    if (listen(listener, backlog) == -1) {
        perror("listen");
        close(listener);
        unlink(SOCKET_PATH);
        return -1;
    }

    return listener;
}

static int print_upper(char *buffer, size_t length)
{
    for (size_t i = 0; i < length; ++i) {
        buffer[i] = (char)toupper((unsigned char)buffer[i]);
    }

    while (length > 0) {
        ssize_t count = write(STDOUT_FILENO, buffer, length);
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count <= 0) {
            if (count == 0) {
                errno = EIO;
            }
            perror("write stdout");
            return -1;
        }
        buffer += count;
        length -= (size_t)count;
    }
    return 0;
}

static void stop_server(int signo)
{
    (void)signo;
    unlink(SOCKET_PATH);
    _exit(EXIT_SUCCESS);
}

static int start_server(int backlog)
{
    sigset_t stop_signals, previous;
    struct sigaction action = {.sa_handler = stop_server};
    sigemptyset(&action.sa_mask);
    sigemptyset(&stop_signals);
    sigaddset(&stop_signals, SIGINT);
    sigaddset(&stop_signals, SIGTERM);

    if (sigprocmask(SIG_BLOCK, &stop_signals, &previous) == -1 ||
        sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGTERM, &action, NULL) == -1) {
        perror("configure stop signals");
        return -1;
    }

    action.sa_handler = SIG_IGN;
    if (sigaction(SIGTTOU, &action, NULL) == -1 ||
        sigaction(SIGPIPE, &action, NULL) == -1) {
        perror("sigaction");
        return -1;
    }

    int listener = open_listener(backlog);
    if (listener == -1) {
        return -1;
    }
    if (sigprocmask(SIG_SETMASK, &previous, NULL) == -1) {
        perror("sigprocmask");
        close(listener);
        unlink(SOCKET_PATH);
        return -1;
    }
    return listener;
}

int main(void)
{
    int listener = start_server(1);
    if (listener == -1) {
        return EXIT_FAILURE;
    }
    int client;
    do {
        client = accept(listener, NULL, NULL);
    } while (client == -1 && errno == EINTR);

    if (client == -1) {
        perror("accept");
    }
    close(listener);

    int status = EXIT_FAILURE;
    if (client >= 0) {
        char buffer[1024];
        for (;;) {
            ssize_t count = read(client, buffer, sizeof buffer);
            if (count == 0) {
                status = EXIT_SUCCESS;
                break;
            }
            if (count < 0) {
                if (errno == EINTR) {
                    continue;
                }
                perror("read client");
                break;
            }
            if (print_upper(buffer, (size_t)count) == -1) {
                break;
            }
        }
        close(client);
    }

    unlink(SOCKET_PATH);
    return status;
}

