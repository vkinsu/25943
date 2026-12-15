#include "common.h"

int main(int argc, char *argv[])
{
    struct sockaddr_un address;
    char buffer[4096];
    ssize_t length;
    int fd;
    int result = EXIT_SUCCESS;

    if (argc != 2) {
        fprintf(stderr, "Usage: %s socket_path\n", argv[0]);
        return EXIT_FAILURE;
    }

    make_address(&address, argv[1]);

    if (signal(SIGPIPE, SIG_IGN) == SIG_ERR) {
        fail("signal");
    }

    fd = socket(AF_UNIX, SOCK_STREAM, 0);

    if (fd == -1) {
        fail("socket");
    }

    if (connect(fd, (struct sockaddr *)&address, sizeof(address)) == -1) {
        fail("connect");
    }

    for (;;) {
        length = read(STDIN_FILENO, buffer, sizeof(buffer));

        if (length == -1) {
            if (errno == EINTR) {
                continue;
            }

            perror("read");
            result = EXIT_FAILURE;
            break;
        }

        if (length == 0) {
            break;
        }

        if (write_all(fd, buffer, (size_t)length) == -1) {
            perror("write");
            result = EXIT_FAILURE;
            break;
        }
    }

    if (close(fd) == -1) {
        perror("close");
        result = EXIT_FAILURE;
    }

    return result;
}
