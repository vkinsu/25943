#define _POSIX_C_SOURCE 200112L

#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

static struct sockaddr_un address;

// Ctrl+C завершает сервер и убирает созданный им файл сокета.
static void stop_server(int signum)
{
    (void)signum;
    unlink(address.sun_path);
    _exit(0);
}

static int start_server(const char *path)
{
    struct sigaction action = {0};
    int fd;

    // Создаём слушающий сокет и привязываем его к пути.
    address.sun_family = AF_UNIX;
    strcpy(address.sun_path, path);
    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd == -1) {
        perror("socket");
        return -1;
    }
    if (bind(fd, (struct sockaddr *)&address, sizeof(address)) == -1) {
        perror("bind");
        close(fd);
        return -1;
    }

    // Удаляем файл сокета при остановке сервера.
    action.sa_handler = stop_server;
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGTERM, &action, NULL) == -1) {
        perror("sigaction");
    } else if (listen(fd, 16) == 0) {
        return fd;
    } else {
        perror("listen");
    }

    close(fd);
    unlink(address.sun_path);
    return -1;
}

// Читаем одну порцию текста. Ноль означает отключение клиента.
static ssize_t print_text(int client)
{
    unsigned char buffer[4096];
    ssize_t size, i;

    do {
        size = read(client, buffer, sizeof(buffer));
    } while (size == -1 && errno == EINTR);
    if (size <= 0) {
        if (size == -1)
            perror("read");
        return size;
    }

    // Преобразуем буквы и выводим текст у сервера.
    for (i = 0; i < size; i++)
        buffer[i] = (unsigned char)toupper(buffer[i]);
    if (fwrite(buffer, 1, (size_t)size, stdout) != (size_t)size ||
        fflush(stdout) == EOF) {
        perror("stdout");
        return -2;
    }
    return size;
}

// Запускаем сервер и обрабатываем подключившегося клиента.
int main(int argc, char *argv[])
{
    int server, client, result = 1;
    ssize_t size;

    // Без аргумента используем адрес сокета в текущей папке.
    const char *path = argc > 1 ? argv[1] : "s30";

    if (argc > 2 || strlen(path) >= sizeof(address.sun_path)) {
        fprintf(stderr, "Usage: %s [socket_path]\n", argv[0]);
        return 1;
    }
    server = start_server(path);
    if (server == -1)
        return 1;

    // Принимаем ровно одного клиента и читаем до отключения.
    do {
        client = accept(server, NULL, NULL);
    } while (client == -1 && errno == EINTR);
    if (client == -1) {
        perror("accept");
    } else {
        while ((size = print_text(client)) > 0)
            ;
        result = (size < 0);
        close(client);
    }

    // Закрываем слушающий сокет и освобождаем его путь.
    close(server);
    unlink(address.sun_path);
    return result;
}
