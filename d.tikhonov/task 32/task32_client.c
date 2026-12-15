#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define SOCKET_PATH "/tmp/uds_32_d.tikhonov_upper.sock"
#define LINE_COUNT 25
#define LINE_DELAY 100000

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
    char line[64];
    int letters;
    int sock_fd;
    int i;

    if (argc != 2 ||
        (strcmp(argv[1], "letters") != 0 && strcmp(argv[1], "digits") != 0))
    {
        fprintf(stderr, "Usage: %s letters|digits\n", argv[0]);
        return EXIT_FAILURE;
    }

    letters = strcmp(argv[1], "letters") == 0;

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

    for (i = 1; i <= LINE_COUNT; i++)
    {
        if (letters != 0)
        {
            snprintf(line, sizeof line, "abcdefgh ijklmnop %d\n", i);
        }
        else
        {
            snprintf(line, sizeof line, "01234567 89012345 %d\n", i);
        }

        if (send_text(sock_fd, line, strlen(line)) == -1)
        {
            perror("write");
            close(sock_fd);
            return EXIT_FAILURE;
        }
        usleep(LINE_DELAY);
    }

    close(sock_fd);
    return EXIT_SUCCESS;
}
