#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>

#define SOCKET_PATH "./socket30"

int main(void)
{
    int listen_fd, conn_fd;
    struct sockaddr_un addr;
    char buf[256];
    ssize_t n, i;

    listen_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (listen_fd == -1) {
        perror("socket");
        exit(EXIT_FAILURE);
    }

    /* На случай, если файл сокета остался от прошлого запуска */
    unlink(SOCKET_PATH);

    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCKET_PATH, sizeof(addr.sun_path) - 1);

    if (bind(listen_fd, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        perror("bind");
        exit(EXIT_FAILURE);
    }

    if (listen(listen_fd, 1) == -1) {
        perror("listen");
        exit(EXIT_FAILURE);
    }

    printf("Сервер: жду подключения клиента...\n");
    fflush(stdout);

    conn_fd = accept(listen_fd, NULL, NULL);
    if (conn_fd == -1) {
        perror("accept");
        exit(EXIT_FAILURE);
    }

    printf("Сервер: клиент подключился. Полученный текст:\n");

    while ((n = read(conn_fd, buf, sizeof(buf))) > 0) {
        for (i = 0; i < n; i++)
            buf[i] = (char)toupper((unsigned char)buf[i]);
        write(STDOUT_FILENO, buf, (size_t)n);
    }

    printf("Сервер: клиент отключился, завершение.\n");

    close(conn_fd);
    close(listen_fd);
    unlink(SOCKET_PATH);   /* убираем файл сокета за собой */
    return EXIT_SUCCESS;
}