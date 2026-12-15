#define _POSIX_C_SOURCE 200112L

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

// Досылаем остаток, если write() записал только часть данных.
static int write_all(int fd, const void *data, size_t size)
{
    const unsigned char *buffer = data;
    ssize_t n;

    while (size > 0) {
        n = write(fd, buffer, size);
        if (n == -1 && errno == EINTR)
            continue;
        if (n <= 0) {
            if (n == 0)
                errno = EIO;
            perror("write");
            return 1;
        }
        buffer += n;
        size -= (size_t)n;
    }
    return 0;
}

#include "demo.h"

// Подключаемся к серверу и передаём ему текст.
int main(int argc, char *argv[])
{
    struct sockaddr_un address = {0};
    char buffer[4096];
    ssize_t size;
    int fd, result = 0;

    int demo = 0;
    const char *path = NULL;
    int i;

    // Путь необязателен, а --demo можно указать до или после него.
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--demo") == 0 && !demo)
            demo = 1;
        else if (path == NULL && argv[i][0] != '-')
            path = argv[i];
        else {
            fprintf(stderr, "Usage: %s [--demo] [socket_path]\n", argv[0]);
            return 1;
        }
    }
    if (path == NULL)
        path = "s30";

    if (strlen(path) >= sizeof(address.sun_path)) {
        fprintf(stderr, "Usage: %s [--demo] [socket_path]\n", argv[0]);
        return 1;
    }
    address.sun_family = AF_UNIX;
    strcpy(address.sun_path, path);

    signal(SIGPIPE, SIG_IGN);
    // Используем тот же путь сокета, что и сервер.
    fd = connect_to_server(&address, demo);
    if (fd == -1)
        return 1;
    // В деморежиме сначала отправляем готовые фразы.
    if (demo && send_demo(fd)) {
        close(fd);
        return 1;
    }
    if (demo && isatty(STDIN_FILENO))
        fputs("Demo finished. Type text, or press Ctrl+D to exit.\n", stderr);

    // После демо читаем ручной ввод и отправляем его по тому же соединению.
    for (;;) {
        size = read(STDIN_FILENO, buffer, sizeof(buffer));
        if (size == 0)
            break;
        if (size == -1) {
            if (errno == EINTR)
                continue;
            perror("read");
            result = 1;
            break;
        }
        if (write_all(fd, buffer, (size_t)size)) {
            result = 1;
            break;
        }
    }

    close(fd);
    return result;
}
