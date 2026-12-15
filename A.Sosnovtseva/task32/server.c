#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE

#ifdef __sun
#define __EXTENSIONS__
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <unistd.h>
#include <signal.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/ioctl.h>
#include <sys/file.h>

#define SOCKET_PATH "./task32.sock"
#define MAX_CLIENTS 32
#define BUFFER_SIZE 128

static volatile sig_atomic_t running = 1;

//обработчик сигнала о доступности данных
static void io_handler(int sig)
{
    (void)sig;
}

//завершение работы сервера
static void stop_handler(int sig)
{
    (void)sig;
    running = 0;
}

// Настройка асинхронного режима сокета
static int setup_async(int fd)
{
    if (fcntl(fd, F_SETOWN, getpid()) == -1)
        return -1;

    int flags = fcntl(fd, F_GETFL, 0);

    if (flags == -1)
        return -1;

#ifdef __sun
    return fcntl(fd, F_SETFL,
                 flags | O_NONBLOCK | FASYNC);
#else
    int enabled = 1;

    if (fcntl(fd, F_SETFL, flags | O_NONBLOCK) == -1)
        return -1;

    return ioctl(fd, FIOASYNC, &enabled);
#endif
}

int main(void)
{
    int clients[MAX_CLIENTS];
    char buffer[BUFFER_SIZE];

    for (int i = 0; i < MAX_CLIENTS; i++)
        clients[i] = -1;

    struct sigaction action = {0};

    sigemptyset(&action.sa_mask);
    action.sa_handler = io_handler;
    sigaction(SIGIO, &action, NULL);

    action.sa_handler = stop_handler;
    sigaction(SIGINT, &action, NULL);
    sigaction(SIGTERM, &action, NULL);

    sigset_t blocked, previous;

    sigemptyset(&blocked);
    sigaddset(&blocked, SIGIO);
    sigaddset(&blocked, SIGINT);
    sigaddset(&blocked, SIGTERM);

    sigprocmask(SIG_BLOCK, &blocked, &previous);

    sigdelset(&previous, SIGIO);
    sigdelset(&previous, SIGINT);
    sigdelset(&previous, SIGTERM);

    struct sockaddr_un address = {0};
    address.sun_family = AF_UNIX;
    strcpy(address.sun_path, SOCKET_PATH);

    int listener = socket(AF_UNIX, SOCK_STREAM, 0);

    if (listener == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    unlink(SOCKET_PATH);

    if (bind(listener, (struct sockaddr *)&address,
             sizeof(address)) == -1 ||
        listen(listener, 10) == -1 ||
        setup_async(listener) == -1) {

        perror("server setup");
        close(listener);
        unlink(SOCKET_PATH);
        return EXIT_FAILURE;
    }

    printf("Server started\n");
    fflush(stdout);

    while (running) {

        //принимаем новые подключения
        while (1) {
            int fd = accept(listener, NULL, NULL);

            if (fd == -1) {
                if (errno == EINTR)
                    continue;

                if (errno != EAGAIN && errno != EWOULDBLOCK)
                    perror("accept");

                break;
            }

            int i;

            for (i = 0; i < MAX_CLIENTS; i++) {
                if (clients[i] == -1)
                    break;
            }

            if (i == MAX_CLIENTS) {
                close(fd);
                continue;
            }

            if (setup_async(fd) == -1) {
                perror("setup_async");
                close(fd);
                continue;
            }

            clients[i] = fd;
        }

        //читаем доступные данные всех клиентов
        int received;

        do {
            received = 0;

            for (int i = 0; i < MAX_CLIENTS; i++) {
                if (clients[i] == -1)
                    continue;

                ssize_t n = read(clients[i], buffer,
                                 sizeof(buffer));

                if (n > 0) {
                    for (ssize_t j = 0; j < n; j++)
                        buffer[j] = toupper(
                            (unsigned char)buffer[j]);

                    fwrite(buffer, 1, n, stdout);
                    fflush(stdout);
                    received = 1;
                }
                else if (n == 0 ||
                         (n < 0 && errno != EAGAIN &&
                          errno != EWOULDBLOCK &&
                          errno != EINTR)) {

                    close(clients[i]);
                    clients[i] = -1;
                }
                else if (n < 0 && errno == EINTR) {
                    received = 1;
                }
            }

        } while (received);

        //ожидаем следующего сигнала
        sigsuspend(&previous);
    }

    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i] != -1)
            close(clients[i]);
    }

    close(listener);
    unlink(SOCKET_PATH);

    return EXIT_SUCCESS;
}