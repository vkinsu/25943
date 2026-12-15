#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/types.h>

#define SOCK_PATH "/tmp/text_socket"
#define BUF_SIZE  4096

int main(void)
{
    int listen_fd, conn_fd;
    struct sockaddr_un addr;
    char buf[BUF_SIZE];
    ssize_t n;

    signal(SIGPIPE, SIG_IGN);

    unlink(SOCK_PATH);

    listen_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (listen_fd == -1) {
        perror("socket");
        exit(1);
    }

    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCK_PATH, sizeof(addr.sun_path) - 1);
    addr.sun_path[sizeof(addr.sun_path) - 1] = '\0';

    if (bind(listen_fd, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        perror("bind");
        close(listen_fd);
        exit(1);
    }

    if (listen(listen_fd, 16) == -1) {
        perror("listen");
        close(listen_fd);
        exit(1);
    }

    printf("Server listening on %s\n", SOCK_PATH);
    fflush(stdout);

    do {
        conn_fd = accept(listen_fd, NULL, NULL);
    } while (conn_fd == -1 && errno == EINTR);

    if (conn_fd == -1) {
        perror("accept");
        close(listen_fd);
        unlink(SOCK_PATH);
        exit(1);
    }

    printf("Client connected\n");
    fflush(stdout);

    for (;;) {
        n = read(conn_fd, buf, sizeof(buf));
        if (n == -1 && errno == EINTR)
            continue;
        if (n == -1) {
            perror("read");
            break;
        }
        if (n == 0)
            break;

        for (ssize_t i = 0; i < n; i++)
            buf[i] = (char)toupper((unsigned char)buf[i]);

        fwrite(buf, 1, (size_t)n, stdout);
        fflush(stdout);
    }

    printf("\nClient disconnected. Exiting.\n");
    fflush(stdout);

    close(conn_fd);
    close(listen_fd);
    unlink(SOCK_PATH);

    return 0;
}
