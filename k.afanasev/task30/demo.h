#ifndef TASK_DEMO_H
#define TASK_DEMO_H

#include <time.h>

static void demo_pause(long milliseconds)
{
    struct timespec delay = {0, milliseconds * 1000000L};
    struct timespec remaining;

    while (nanosleep(&delay, &remaining) == -1 && errno == EINTR)
        delay = remaining;
}

// Пока сервер запускается, повторяем подключение до пяти секунд.
static int connect_to_server(const struct sockaddr_un *address, int demo)
{
    int fd, error, attempt;

    for (attempt = 0; ; attempt++) {
        fd = socket(AF_UNIX, SOCK_STREAM, 0);
        if (fd == -1) {
            perror("socket");
            return -1;
        }
        if (connect(fd, (const struct sockaddr *)address, sizeof(*address)) == 0)
            return fd;

        error = errno;
        close(fd);
        if (!demo || attempt == 50 ||
            (error != ENOENT && error != ECONNREFUSED && error != EINTR)) {
            errno = error;
            perror("connect");
            return -1;
        }
        demo_pause(100);
    }
}

static int send_demo(int fd)
{
    static const char *const phrases[] = {
        "cat\n", "dog\n", "aBc\n", "x7\n", "sun\n",
        "fox\n", "hi\n", "d3\n", "go\n", "red\n",
        "zip\n", "a1\n", "sky\n", "run\n", "y9\n",
        "ok\n", "egg\n", "box\n", "u2\n", "bye\n"
    };
    size_t i;

    // Отправляем фразы по одной с паузой между ними.
    for (i = 0; i < sizeof(phrases) / sizeof(phrases[0]); i++) {
        if (i != 0)
            demo_pause(400);
        if (write_all(fd, phrases[i], strlen(phrases[i])))
            return 1;
    }

    return 0;
}

#endif
