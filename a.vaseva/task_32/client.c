#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <time.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/types.h>

#define SOCK_PATH "/tmp/text_socket_32"

int main(int argc, char *argv[])
{
    int fd;
    struct sockaddr_un addr;
    struct timespec start_time, end_time;

    signal(SIGPIPE, SIG_IGN);

    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd == -1) {
        perror("socket");
        exit(1);
    }

    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCK_PATH, sizeof(addr.sun_path) - 1);

    for (int attempt = 0; ; attempt++) {
        if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) == 0)
            break;

        if (errno == ENOENT || errno == ECONNREFUSED) {
            if (attempt >= 100) {
                perror("connect");
                close(fd);
                exit(1);
            }
            usleep(50000);
            continue;
        }

        perror("connect");
        close(fd);
        exit(1);
    }

    clock_gettime(CLOCK_MONOTONIC, &start_time);

    if (argc > 1) {
        for (int i = 1; i < argc; i++) {
            if (i > 1)
                write(fd, " ", 1);
            write(fd, argv[i], strlen(argv[i]));
        }
        write(fd, "\n", 1);
    } else {
        const char *text =
            "sixsixsixsixsixsixsixsixsixsixsixsixsixsix "
            "sevensevensevensevensevensevensevensevensevenseven "
            "haaaaaaaaaaaaaaaaaaaaaaaaaaaaaamburger "
            "frametanerykrotitelkamerframetamerykrotitelkamer\n";

        size_t len = strlen(text);
        size_t off = 0;

        while (off < len) {
            ssize_t w = write(fd, text + off, len - off);
            if (w == -1) {
                if (errno == EINTR)
                    continue;
                perror("write");
                close(fd);
                exit(1);
            }
            off += w;
        }
    }

    clock_gettime(CLOCK_MONOTONIC, &end_time);

    double elapsed =
        (end_time.tv_sec - start_time.tv_sec) * 1000.0 +
        (end_time.tv_nsec - start_time.tv_nsec) / 1000000.0;

    printf("Client execution time: %.2f ms\n", elapsed);
    close(fd);
    return 0;
}
