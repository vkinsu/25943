#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <ctype.h>
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define SOCKET_PATH "/tmp/uds_31_d.tikhonov_upper.sock"
#define MAX_CLIENTS 64
#define BUFFER_SIZE 256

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

int main(void)
{
    struct pollfd descriptors[MAX_CLIENTS + 1];
    struct sockaddr_un address;
    char buffer[BUFFER_SIZE];
    ssize_t count;
    ssize_t i;
    int listen_fd;
    int client_fd;
    int placed;
    int ready;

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

    if (listen(listen_fd, 16) == -1)
    {
        perror("listen");
        close(listen_fd);
        unlink(SOCKET_PATH);
        return EXIT_FAILURE;
    }

    descriptors[0].fd = listen_fd;
    descriptors[0].events = POLLIN;
    for (i = 1; i <= MAX_CLIENTS; i++)
    {
        descriptors[i].fd = -1;
        descriptors[i].events = POLLIN;
    }

    for (;;)
    {
        ready = poll(descriptors, MAX_CLIENTS + 1, -1);
        if (ready == -1)
        {
            if (errno == EINTR)
            {
                continue;
            }
            perror("poll");
            break;
        }

        if (descriptors[0].revents & POLLIN)
        {
            client_fd = accept(listen_fd, NULL, NULL);
            if (client_fd >= 0)
            {
                placed = 0;
                for (i = 1; i <= MAX_CLIENTS; i++)
                {
                    if (descriptors[i].fd == -1)
                    {
                        descriptors[i].fd = client_fd;
                        descriptors[i].events = POLLIN;
                        placed = 1;
                        break;
                    }
                }
                if (placed == 0)
                {
                    fprintf(stderr, "Max clients reached, rejecting connection\n");
                    close(client_fd);
                }
            }
            else if (errno != EINTR)
            {
                perror("accept");
            }
        }

        for (i = 1; i <= MAX_CLIENTS; i++)
        {
            if (descriptors[i].fd == -1)
            {
                continue;
            }
            if (descriptors[i].revents & (POLLIN | POLLHUP | POLLERR))
            {
                count = read(descriptors[i].fd, buffer, sizeof buffer);
                if (count > 0)
                {
                    to_upper_and_print(buffer, count);
                }
                else
                {
                    if (count < 0 && errno == EINTR)
                    {
                        continue;
                    }
                    close(descriptors[i].fd);
                    descriptors[i].fd = -1;
                }
            }
        }
    }

    close(listen_fd);
    unlink(SOCKET_PATH);
    return EXIT_SUCCESS;
}
