#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <ctype.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/select.h>

#define SOCKET_PATH "/tmp/task31_socket"

int main(void) {
    int server_fd, client_fd;
    int clients[FD_SETSIZE];
    int max_fd;
    fd_set readfds;
    struct sockaddr_un addr;
    char buffer[1024];
    ssize_t n;

    for (int i = 0; i < FD_SETSIZE; i++)
        clients[i] = -1;

    unlink(SOCKET_PATH);

    server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (server_fd < 0) {
        perror("socket");
        return 1;
    }

    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strcpy(addr.sun_path, SOCKET_PATH);

    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind");
        return 1;
    }

    if (listen(server_fd, 10) < 0) {
        perror("listen");
        return 1;
    }

    printf("Сервер запущен. Ожидание клиентов...\n");

    while (1) {
        FD_ZERO(&readfds);
        FD_SET(server_fd, &readfds);
        max_fd = server_fd;

        for (int i = 0; i < FD_SETSIZE; i++) {
            if (clients[i] >= 0) {
                FD_SET(clients[i], &readfds);
                if (clients[i] > max_fd)
                    max_fd = clients[i];
            }
        }

        if (select(max_fd + 1, &readfds, NULL, NULL, NULL) < 0) {
            perror("select");
            break;
        }

        if (FD_ISSET(server_fd, &readfds)) {
            client_fd = accept(server_fd, NULL, NULL);

            if (client_fd >= 0) {
                int added = 0;

                for (int i = 0; i < FD_SETSIZE; i++) {
                    if (clients[i] == -1) {
                        clients[i] = client_fd;
                        added = 1;
                        printf("Подключен клиент %d\n", client_fd);
                        break;
                    }
                }

                if (!added)
                    close(client_fd);
            }
        }

        for (int i = 0; i < FD_SETSIZE; i++) {
            if (clients[i] >= 0 && FD_ISSET(clients[i], &readfds)) {
                n = read(clients[i], buffer, sizeof(buffer));

                if (n <= 0) {
                    printf("Клиент %d отключился\n", clients[i]);
                    close(clients[i]);
                    clients[i] = -1;
                } else {
                    for (ssize_t j = 0; j < n; j++)
                        buffer[j] = (char)toupper((unsigned char)buffer[j]);

                    write(STDOUT_FILENO, buffer, n);
                    fflush(stdout);
                }
            }
        }
    }

    for (int i = 0; i < FD_SETSIZE; i++)
        if (clients[i] >= 0)
            close(clients[i]);

    close(server_fd);
    unlink(SOCKET_PATH);
    return 0;
}
