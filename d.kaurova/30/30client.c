#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/types.h>

#define SOCK_PATH "/tmp/text_socket"
#define BUF_SIZE  4096

int main(int argc, char *argv[])
{
    int fd;
    struct sockaddr_un addr;
    char buf[BUF_SIZE];
    ssize_t n;

    signal(SIGPIPE, SIG_IGN);

    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd == -1) {
        perror("socket");
        exit(1);
    }

    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCK_PATH, sizeof(addr.sun_path) - 1);
    addr.sun_path[sizeof(addr.sun_path) - 1] = '\0';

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

    if (argc > 1) {
        for (int i = 1; i < argc; i++) {
            if (i > 1)
                write(fd, " ", 1);
            write(fd, argv[i], strlen(argv[i]));
        }
        write(fd, "\n", 1);
    } else {
        fprintf(stderr, "Enter text, then press Ctrl-D:\n");
        while ((n = read(STDIN_FILENO, buf, sizeof(buf))) > 0) {
            ssize_t off = 0;
            while (off < n) {
                ssize_t w = write(fd, buf + off, (size_t)(n - off));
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
    }

    close(fd);

    return 0;
}
