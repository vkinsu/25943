#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define SOCKET_PATH "/tmp/uds_30_d.tikhonov_upper.sock"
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

int main(void)
{
    struct sockaddr_un address;
    char buffer[BUFFER_SIZE];
    ssize_t count;
    ssize_t i;
    int listen_fd;
    int client_fd;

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

    if (listen(listen_fd, 1) == -1)
    {
        perror("listen");
        close(listen_fd);
        unlink(SOCKET_PATH);
        return EXIT_FAILURE;
    }

    client_fd = accept(listen_fd, NULL, NULL);
    if (client_fd == -1)
    {
        perror("accept");
        close(listen_fd);
        unlink(SOCKET_PATH);
        return EXIT_FAILURE;
    }

    close(listen_fd);

    for (;;)
    {
        count = read(client_fd, buffer, sizeof buffer);
        if (count == 0)
        {
            break;
        }
        if (count == -1)
        {
            if (errno == EINTR)
            {
                continue;
            }
            perror("read");
            close(client_fd);
            unlink(SOCKET_PATH);
            return EXIT_FAILURE;
        }

        for (i = 0; i < count; i++)
        {
            buffer[i] = (char)toupper((unsigned char)buffer[i]);
        }

        if (write_all(STDOUT_FILENO, buffer, (size_t)count) == -1)
        {
            perror("write");
            close(client_fd);
            unlink(SOCKET_PATH);
            return EXIT_FAILURE;
        }
    }

    close(client_fd);
    unlink(SOCKET_PATH);
    return EXIT_SUCCESS;
}
