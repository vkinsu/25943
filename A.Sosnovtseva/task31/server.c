#define _POSIX_C_SOURCE 200809L

#ifdef __sun
#define __EXTENSIONS__
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/select.h>

#define SOCKET_PATH "./task31.sock"
#define BUFFER_SIZE 128

int main(void)
{
    struct sockaddr_un address = {0};
    address.sun_family = AF_UNIX;
    strcpy(address.sun_path, SOCKET_PATH);

    int listener = socket(AF_UNIX, SOCK_STREAM, 0);

    if (listener == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    if (listener >= FD_SETSIZE) {
        close(listener);
        return EXIT_FAILURE;
    }

    unlink(SOCKET_PATH);

    if (bind(listener, (struct sockaddr *)&address,
             sizeof(address)) == -1) {
        perror("bind");
        close(listener);
        return EXIT_FAILURE;
    }

    if (listen(listener, 10) == -1) {
        perror("listen");
        close(listener);
        unlink(SOCKET_PATH);
        return EXIT_FAILURE;
    }

    fd_set clients, ready;
    FD_ZERO(&clients);
    FD_SET(listener, &clients);

    int max_fd = listener;
    char buffer[BUFFER_SIZE];

    printf("Server started\n");
    fflush(stdout);

    while (1) {
        ready = clients;

        // Ожидаем активности на любом сокете
        if (select(max_fd + 1, &ready,
                   NULL, NULL, NULL) == -1) {
            if (errno == EINTR)
                continue;

            perror("select");
            break;
        }

        for (int fd = 0; fd <= max_fd; fd++) {
            if (!FD_ISSET(fd, &ready))
                continue;

            // Подключение нового клиента
            if (fd == listener) {
                int client = accept(listener, NULL, NULL);

                if (client == -1) {
                    perror("accept");
                    continue;
                }

                if (client >= FD_SETSIZE) {
                    close(client);
                    continue;
                }

                FD_SET(client, &clients);

                if (client > max_fd)
                    max_fd = client;
            }
            else {
                // Получаем очередную порцию текста
                ssize_t n = read(fd, buffer, sizeof(buffer));

                if (n > 0) {
                    for (ssize_t i = 0; i < n; i++) {
                        buffer[i] =
                            toupper((unsigned char)buffer[i]);
                    }

                    fwrite(buffer, 1, n, stdout);
                    fflush(stdout);
                }
                else {
                    if (n < 0 && errno == EINTR)
                        continue;

                    if (n < 0)
                        perror("read");

                    close(fd);
                    FD_CLR(fd, &clients);
                }
            }
        }
    }

    for (int fd = 0; fd <= max_fd; fd++) {
        if (FD_ISSET(fd, &clients))
            close(fd);
    }

    unlink(SOCKET_PATH);
    return EXIT_FAILURE;
}