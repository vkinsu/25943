#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define SOCKET_PATH "/tmp/uds_30_d.tikhonov_upper.sock"

static int send_text(int descriptor, const char *text, size_t length)
{
    ssize_t written;

    while (length != 0)
    {
        written = write(descriptor, text, length);
        if (written == -1)
        {
            if (errno == EINTR)
            {
                continue;
            }
            return -1;
        }
        text += written;
        length -= (size_t)written;
    }
    return 0;
}

int main(int argc, char **argv)
{
    struct sockaddr_un address;
    const char *text;
    int sock_fd;

    if (argc != 2)
    {
        fprintf(stderr, "Usage: %s text\n", argv[0]);
        return EXIT_FAILURE;
    }

    text = argv[1];

    sock_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (sock_fd == -1)
    {
        perror("socket");
        return EXIT_FAILURE;
    }

    memset(&address, 0, sizeof address);
    address.sun_family = AF_UNIX;
    strncpy(address.sun_path, SOCKET_PATH, sizeof address.sun_path - 1);

    if (connect(sock_fd, (struct sockaddr *)&address, sizeof address) == -1)
    {
        perror("connect");
        close(sock_fd);
        return EXIT_FAILURE;
    }

    if (send_text(sock_fd, text, strlen(text)) == -1 ||
        send_text(sock_fd, "\n", 1) == -1)
    {
        perror("write");
        close(sock_fd);
        return EXIT_FAILURE;
    }

    close(sock_fd);
    return EXIT_SUCCESS;
}
