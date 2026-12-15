#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

/* путь к файлу сокета, общий для сервера и клиента */
#define SOCK_PATH "/tmp/task30_socket"

int main(void)
{
    int listen_fd, client_fd;
    struct sockaddr_un addr;
    char buf[512];
    ssize_t n;
    int i;

    /* создаем сокет домена unix для потокового обмена данными */
    listen_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (listen_fd == -1)
    {
        perror("socket");
        return 1;
    }

    /* удаляем старый файл сокета, если он остался от прошлого запуска */
    unlink(SOCK_PATH);

    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCK_PATH, sizeof(addr.sun_path) - 1);

    /* связываем сокет с файлом по указанному пути */
    if (bind(listen_fd, (struct sockaddr *)&addr, sizeof(addr)) == -1)
    {
        perror("bind");
        close(listen_fd);
        return 1;
    }

    /* переводим сокет в режим прослушивания */
    if (listen(listen_fd, 1) == -1)
    {
        perror("listen");
        close(listen_fd);
        unlink(SOCK_PATH);
        return 1;
    }

    /* ждем присоединения клиента */
    client_fd = accept(listen_fd, NULL, NULL);
    if (client_fd == -1)
    {
        perror("accept");
        close(listen_fd);
        unlink(SOCK_PATH);
        return 1;
    }

    /* читаем данные от клиента и сразу переводим в верхний регистр */
    while ((n = read(client_fd, buf, sizeof(buf))) > 0)
    {
        for (i = 0; i < n; i++)
            buf[i] = (char)toupper((unsigned char)buf[i]);
        fwrite(buf, 1, (size_t)n, stdout);
        fflush(stdout);
    }

    /* клиент разорвал соединение */
    close(client_fd);
    close(listen_fd);
    unlink(SOCK_PATH);

    return 0;
}
