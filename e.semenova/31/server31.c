#include "common.h"
#include <sys/select.h>

int main(int argc, char *argv[])
{
    fd_set active;
    fd_set readable;
    struct timeval timeout;
    int server;
    int maximum;
    int fd;

    if (argc != 2) {
        fprintf(stderr, "Usage: %s socket_path\n", argv[0]);
        return EXIT_FAILURE;
    }

    install_stop_handlers();

    server = create_server(argv[1]);

    if (server >= FD_SETSIZE) {
        fprintf(stderr, "Server descriptor exceeds FD_SETSIZE\n");
        close(server);
        return EXIT_FAILURE;
    }

    make_nonblocking(server);

    FD_ZERO(&active);
    FD_SET(server, &active);
    maximum = server;

    while (!stopped) {
        int ready;

        readable = active;
        timeout.tv_sec = 1;
        timeout.tv_usec = 0;

        ready = select(maximum + 1, &readable, NULL, NULL, &timeout);

        if (ready == -1) {
            if (errno == EINTR) {
                continue;
            }
            fail("select");
        }

        if (ready == 0 || stopped) {
            continue;
        }

        if (FD_ISSET(server, &readable)) {
            int client = accept(server, NULL, NULL);

            if (client == -1) {
                if (errno != EAGAIN && errno != EWOULDBLOCK &&
                    errno != EINTR) {
                    fail("accept");
                }
            } else if (client >= FD_SETSIZE) {
                fprintf(stderr, "Too many connections for select\n");
                close(client);
            } else {
                make_nonblocking(client);
                FD_SET(client, &active);

                if (client > maximum) {
                    maximum = client;
                }
            }
        }

        for (fd = 0; fd <= maximum && !stopped; fd++) {
            if (fd == server || !FD_ISSET(fd, &readable)) {
                continue;
            }

            if (receive_text(fd) < 0) {
                close(fd);
                FD_CLR(fd, &active);
            }
        }

        while (maximum > server && !FD_ISSET(maximum, &active)) {
            maximum--;
        }
    }

    for (fd = 0; fd <= maximum; fd++) {
        if (FD_ISSET(fd, &active)) {
            close(fd);
        }
    }

    return EXIT_SUCCESS;
}
