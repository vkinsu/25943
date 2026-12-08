#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <signal.h>
#include <errno.h>
#include <time.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/select.h>
#include <sys/wait.h>

#define SOCKET_PATH "/tmp/task31_socket"
#define REQUESTS 100
#define BUFFER_SIZE 256

static volatile sig_atomic_t running = 1;

static void stop_server(int sig)
{
    (void)sig;
    running = 0;
}

static int send_all(int fd, const char *data, size_t len)
{
    size_t pos = 0;

    while (pos < len) {
        ssize_t n = write(fd, data + pos, len - pos);

        if (n < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }

        if (n == 0)
            return -1;

        pos += (size_t)n;
    }

    return 0;
}

static int receive_all(int fd, char *data, size_t len)
{
    size_t pos = 0;

    while (pos < len) {
        ssize_t n = read(fd, data + pos, len - pos);

        if (n < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }

        if (n == 0)
            return -1;

        pos += (size_t)n;
    }

    return 0;
}

/* Сервер задачи 31: одновременная обработка клиентов через select(). */
static int server(void)
{
    int server_fd;
    int clients[FD_SETSIZE];
    struct sockaddr_un addr;
    struct sigaction sa;

    for (int i = 0; i < FD_SETSIZE; i++)
        clients[i] = -1;

    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = stop_server;
    sigemptyset(&sa.sa_mask);

    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);
    signal(SIGPIPE, SIG_IGN);

    unlink(SOCKET_PATH);

    server_fd = socket(AF_UNIX, SOCK_STREAM, 0);

    if (server_fd < 0)
        return 1;

    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCKET_PATH,
            sizeof(addr.sun_path) - 1);

    if (bind(server_fd, (struct sockaddr *)&addr,
             sizeof(addr)) < 0) {
        close(server_fd);
        return 1;
    }

    if (listen(server_fd, 100) < 0) {
        close(server_fd);
        unlink(SOCKET_PATH);
        return 1;
    }

    while (running) {
        fd_set readfds;
        int max_fd = server_fd;

        FD_ZERO(&readfds);
        FD_SET(server_fd, &readfds);

        for (int i = 0; i < FD_SETSIZE; i++) {
            if (clients[i] >= 0) {
                FD_SET(clients[i], &readfds);

                if (clients[i] > max_fd)
                    max_fd = clients[i];
            }
        }

        int ready = select(max_fd + 1, &readfds,
                           NULL, NULL, NULL);

        if (ready < 0) {
            if (errno == EINTR)
                continue;
            break;
        }

        if (FD_ISSET(server_fd, &readfds)) {
            int fd = accept(server_fd, NULL, NULL);

            if (fd >= 0) {
                int placed = 0;

                for (int i = 0; i < FD_SETSIZE; i++) {
                    if (clients[i] == -1) {
                        clients[i] = fd;
                        placed = 1;
                        break;
                    }
                }

                if (!placed)
                    close(fd);
            }
        }

        for (int i = 0; i < FD_SETSIZE; i++) {
            if (clients[i] >= 0 &&
                FD_ISSET(clients[i], &readfds)) {

                char buffer[BUFFER_SIZE];
                ssize_t n = read(clients[i], buffer,
                                 sizeof(buffer));

                if (n <= 0) {
                    close(clients[i]);
                    clients[i] = -1;
                    continue;
                }

                for (ssize_t j = 0; j < n; j++) {
                    buffer[j] = (char)toupper(
                        (unsigned char)buffer[j]);
                }

                if (send_all(clients[i], buffer,
                             (size_t)n) < 0) {
                    close(clients[i]);
                    clients[i] = -1;
                }
            }
        }
    }

    for (int i = 0; i < FD_SETSIZE; i++) {
        if (clients[i] >= 0)
            close(clients[i]);
    }

    close(server_fd);
    unlink(SOCKET_PATH);

    return 0;
}

static int connect_server(void)
{
    int fd;
    struct sockaddr_un addr;

    fd = socket(AF_UNIX, SOCK_STREAM, 0);

    if (fd < 0)
        return -1;

    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCKET_PATH,
            sizeof(addr.sun_path) - 1);

    if (connect(fd, (struct sockaddr *)&addr,
                sizeof(addr)) < 0) {
        close(fd);
        return -1;
    }

    return fd;
}

/* Один клиент отправляет 100 запросов и проверяет ответы. */
static int run_client(int number)
{
    int fd = connect_server();

    if (fd < 0)
        return 1;

    for (int r = 0; r < REQUESTS; r++) {
        char message[BUFFER_SIZE];
        char expected[BUFFER_SIZE];
        char actual[BUFFER_SIZE];

        int len = snprintf(message, sizeof(message),
                           "client_%d_request_%d hello world abc xyz 123",
                           number, r);

        if (len <= 0 || len >= BUFFER_SIZE) {
            close(fd);
            return 1;
        }

        memcpy(expected, message, (size_t)len);

        for (int j = 0; j < len; j++) {
            expected[j] = (char)toupper(
                (unsigned char)expected[j]);
        }

        if (send_all(fd, message, (size_t)len) < 0 ||
            receive_all(fd, actual, (size_t)len) < 0) {
            close(fd);
            return 1;
        }

        if (memcmp(actual, expected, (size_t)len) != 0) {
            close(fd);
            return 1;
        }
    }

    close(fd);
    return 0;
}

static int wait_server(pid_t pid)
{
    struct timespec delay;

    delay.tv_sec = 0;
    delay.tv_nsec = 100000000;

    for (int i = 0; i < 50; i++) {
        int status;

        if (waitpid(pid, &status, WNOHANG) == pid)
            return -1;

        int fd = connect_server();

        if (fd >= 0) {
            close(fd);
            return 0;
        }

        nanosleep(&delay, NULL);
    }

    return -1;
}

int main(int argc, char *argv[])
{
    int count = 5;
    int failures = 0;
    pid_t server_pid;
    pid_t *clients;
    struct timespec start, finish;

    signal(SIGPIPE, SIG_IGN);

    /* Внутренний режим запуска сервера. */
    if (argc == 2 && strcmp(argv[1], "--server") == 0)
        return server();

    if (argc > 1)
        count = atoi(argv[1]);

    if (count < 1 || count > 100) {
        fprintf(stderr, "Количество клиентов: от 1 до 100.\n");
        return 1;
    }

    unlink(SOCKET_PATH);

    server_pid = fork();

    if (server_pid < 0) {
        perror("fork");
        return 1;
    }

    if (server_pid == 0) {
        execl("./task31", "task31", "--server",
              (char *)NULL);
        _exit(127);
    }

    if (wait_server(server_pid) < 0) {
        fprintf(stderr, "ОШИБКА: сервер не запустился.\n");
        kill(server_pid, SIGTERM);
        waitpid(server_pid, NULL, 0);
        unlink(SOCKET_PATH);
        return 1;
    }

    printf("СЕРВЕР ЗАПУЩЕН\n");
    printf("Клиентов: %d\n", count);
    printf("Запросов на клиента: %d\n", REQUESTS);
    printf("Всего запросов: %d\n", count * REQUESTS);

    clients = calloc((size_t)count, sizeof(pid_t));

    if (clients == NULL) {
        perror("calloc");
        kill(server_pid, SIGTERM);
        waitpid(server_pid, NULL, 0);
        unlink(SOCKET_PATH);
        return 1;
    }

    clock_gettime(CLOCK_MONOTONIC, &start);

    for (int i = 0; i < count; i++) {
        clients[i] = fork();

        if (clients[i] < 0) {
            clients[i] = -1;
            failures++;
        } else if (clients[i] == 0) {
            _exit(run_client(i + 1));
        }
    }

    for (int i = 0; i < count; i++) {
        if (clients[i] > 0) {
            int status;

            if (waitpid(clients[i], &status, 0) < 0 ||
                !WIFEXITED(status) ||
                WEXITSTATUS(status) != 0) {
                failures++;
            }
        }
    }

    clock_gettime(CLOCK_MONOTONIC, &finish);

    double elapsed =
        (double)(finish.tv_sec - start.tv_sec) +
        (double)(finish.tv_nsec - start.tv_nsec) /
        1000000000.0;

    kill(server_pid, SIGTERM);
    waitpid(server_pid, NULL, 0);
    unlink(SOCKET_PATH);

    printf("Время выполнения: %.6f секунд\n", elapsed);
    printf("Время выполнения: %.3f миллисекунд\n",
           elapsed * 1000.0);

    if (failures == 0)
        printf("ТЕСТ ПРОЙДЕН\n");
    else
        printf("ТЕСТ НЕ ПРОЙДЕН: ошибок — %d\n", failures);

    printf("СЕРВЕР ОСТАНОВЛЕН\n");

    free(clients);

    return failures == 0 ? 0 : 1;
}
