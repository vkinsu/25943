#ifdef __sun
#define __EXTENSIONS__
#else
#define _GNU_SOURCE
#endif

#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifdef __sun
#include <stropts.h>
#endif

#ifndef SIGPOLL
#define SIGPOLL SIGIO
#endif

#define SOCKET_PATH "/tmp/uds_32_d.tikhonov_upper.sock"
#define MAX_CLIENTS 64
#define BUFFER_SIZE 256

static int client_fds[MAX_CLIENTS];
static volatile sig_atomic_t got_sigpoll;

static void handle_sigpoll(int signal_number)
{
    (void)signal_number;
    got_sigpoll = 1;
}

static int write_all(int descriptor, const char *data, size_t length)
{
    ssize_t written;

    while (length != 0)
    {
        written = write(descriptor, data, length);
        if (written == -1)
        {
            if (errno == EINTR)
            {
                continue;
            }
            return -1;
        }
        data += written;
        length -= (size_t)written;
    }
    return 0;
}

static void to_upper_and_print(char *buffer, ssize_t count)
{
    ssize_t i;

    for (i = 0; i < count; i++)
    {
        buffer[i] = (char)toupper((unsigned char)buffer[i]);
    }

    if (write_all(STDOUT_FILENO, buffer, (size_t)count) == -1)
    {
        perror("write");
    }
}

static int enable_async_io(int descriptor)
{
    int flags;

    flags = fcntl(descriptor, F_GETFL, 0);
    if (flags == -1)
    {
        perror("fcntl");
        return -1;
    }

#ifdef __sun
    if (fcntl(descriptor, F_SETFL, flags | O_NONBLOCK) == -1)
    {
        perror("fcntl");
        return -1;
    }
    if (ioctl(descriptor, I_SETSIG, S_INPUT | S_RDNORM | S_HANGUP) == -1)
    {
        perror("ioctl");
        return -1;
    }
#else
    if (fcntl(descriptor, F_SETOWN, getpid()) == -1)
    {
        perror("fcntl");
        return -1;
    }
    if (fcntl(descriptor, F_SETFL, flags | O_NONBLOCK | O_ASYNC) == -1)
    {
        perror("fcntl");
        return -1;
    }
#endif
    return 0;
}

static void drain_client(int index)
{
    char buffer[BUFFER_SIZE];
    ssize_t count;

    for (;;)
    {
        count = read(client_fds[index], buffer, sizeof buffer);
        if (count > 0)
        {
            to_upper_and_print(buffer, count);
        }
        else if (count == 0)
        {
            close(client_fds[index]);
            client_fds[index] = -1;
            break;
        }
        else
        {
            if (errno == EINTR)
            {
                continue;
            }
            if (errno == EAGAIN || errno == EWOULDBLOCK)
            {
                break;
            }
            perror("read");
            close(client_fds[index]);
            client_fds[index] = -1;
            break;
        }
    }
}

static void handle_events(int listen_fd)
{
    int client_fd;
    int index;
    int i;

    for (;;)
    {
        client_fd = accept(listen_fd, NULL, NULL);
        if (client_fd < 0)
        {
            if (errno == EINTR)
            {
                continue;
            }
            if (errno == EAGAIN || errno == EWOULDBLOCK)
            {
                break;
            }
            perror("accept");
            break;
        }

        index = -1;
        for (i = 0; i < MAX_CLIENTS; i++)
        {
            if (client_fds[i] == -1)
            {
                index = i;
                break;
            }
        }

        if (index == -1)
        {
            fprintf(stderr, "Max clients reached, rejecting connection\n");
            close(client_fd);
            continue;
        }

        if (enable_async_io(client_fd) == -1)
        {
            close(client_fd);
            continue;
        }

        client_fds[index] = client_fd;
        drain_client(index);
    }

    for (i = 0; i < MAX_CLIENTS; i++)
    {
        if (client_fds[i] != -1)
        {
            drain_client(i);
        }
    }
}

int main(void)
{
    struct sigaction action;
    struct sockaddr_un address;
    sigset_t blocked_signals;
    sigset_t old_mask;
    int listen_fd;
    int i;

    for (i = 0; i < MAX_CLIENTS; i++)
    {
        client_fds[i] = -1;
    }

    sigemptyset(&blocked_signals);
    sigaddset(&blocked_signals, SIGPOLL);
    if (sigprocmask(SIG_BLOCK, &blocked_signals, &old_mask) == -1)
    {
        perror("sigprocmask");
        return EXIT_FAILURE;
    }

    sigemptyset(&action.sa_mask);
    action.sa_flags = 0;
    action.sa_handler = handle_sigpoll;
    sigaction(SIGPOLL, &action, NULL);

    listen_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (listen_fd == -1)
    {
        perror("socket");
        return EXIT_FAILURE;
    }

    unlink(SOCKET_PATH);

    memset(&address, 0, sizeof address);
    address.sun_family = AF_UNIX;
    strncpy(address.sun_path, SOCKET_PATH, sizeof address.sun_path - 1);

    if (bind(listen_fd, (struct sockaddr *)&address, sizeof address) == -1)
    {
        perror("bind");
        close(listen_fd);
        return EXIT_FAILURE;
    }

    if (enable_async_io(listen_fd) == -1)
    {
        close(listen_fd);
        unlink(SOCKET_PATH);
        return EXIT_FAILURE;
    }

    if (listen(listen_fd, 16) == -1)
    {
        perror("listen");
        close(listen_fd);
        unlink(SOCKET_PATH);
        return EXIT_FAILURE;
    }

    handle_events(listen_fd);

    for (;;)
    {
        sigsuspend(&old_mask);
        if (got_sigpoll)
        {
            got_sigpoll = 0;
            handle_events(listen_fd);
        }
    }
}
