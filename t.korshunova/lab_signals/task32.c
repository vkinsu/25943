
#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <signal.h>
#include <errno.h>
#include <time.h>
#include <aio.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>

#define SOCKET_PATH "/tmp/task32_socket"
#define REQUESTS 100
#define CLIENT_LIMIT 1000
#define MESSAGE_SIZE 64
#define AIO_SIGNAL SIGUSR1

#define STATE_READ  1
#define STATE_WRITE 2

struct client {
    int fd;
    int active;
    int state;
    int requests;
    size_t position;
    struct aiocb cb;
    char buffer[MESSAGE_SIZE];
};

static void aio_signal_handler(int signo)
{
    (void)signo;
}

static int send_all(int fd, const char *data, size_t length)
{
    size_t sent = 0;

    while (sent < length) {
        ssize_t n = write(fd, data + sent, length - sent);

        if (n < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }

        if (n == 0)
            return -1;

        sent += (size_t)n;
    }

    return 0;
}

static int receive_all(int fd, char *data, size_t length)
{
    size_t received = 0;

    while (received < length) {
        ssize_t n = read(fd, data + received,
                         length - received);

        if (n < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }

        if (n == 0)
            return -1;

        received += (size_t)n;
    }

    return 0;
}

static int start_read(struct client *c)
{
    memset(&c->cb, 0, sizeof(c->cb));

    c->cb.aio_fildes = c->fd;
    c->cb.aio_buf = c->buffer + c->position;
    c->cb.aio_nbytes = MESSAGE_SIZE - c->position;
    c->cb.aio_offset = 0;
    c->cb.aio_sigevent.sigev_notify = SIGEV_SIGNAL;
    c->cb.aio_sigevent.sigev_signo = AIO_SIGNAL;

    c->state = STATE_READ;

    if (aio_read(&c->cb) < 0)
        return -1;

    return 0;
}

static int start_write(struct client *c)
{
    memset(&c->cb, 0, sizeof(c->cb));

    c->cb.aio_fildes = c->fd;
    c->cb.aio_buf = c->buffer + c->position;
    c->cb.aio_nbytes = MESSAGE_SIZE - c->position;
    c->cb.aio_offset = 0;
    c->cb.aio_sigevent.sigev_notify = SIGEV_SIGNAL;
    c->cb.aio_sigevent.sigev_signo = AIO_SIGNAL;

    c->state = STATE_WRITE;

    if (aio_write(&c->cb) < 0)
        return -1;

    return 0;
}

static int server(int count, int ready_fd)
{
    int server_fd;
    int failures = 0;
    int active_count = 0;
    int accepted = 0;

    struct sockaddr_un address;
    struct client *clients;

    struct sigaction action;
    sigset_t signal_set;
    sigset_t old_set;
    sigset_t wait_set;

    clients = calloc((size_t)count, sizeof(struct client));

    if (clients == NULL)
        return 1;

    for (int i = 0; i < count; i++)
        clients[i].fd = -1;

    memset(&action, 0, sizeof(action));
    action.sa_handler = aio_signal_handler;
    sigemptyset(&action.sa_mask);

    if (sigaction(AIO_SIGNAL, &action, NULL) < 0) {
        free(clients);
        return 1;
    }

    sigemptyset(&signal_set);
    sigaddset(&signal_set, AIO_SIGNAL);

    if (sigprocmask(SIG_BLOCK, &signal_set, &old_set) < 0) {
        free(clients);
        return 1;
    }

    wait_set = old_set;
    sigdelset(&wait_set, AIO_SIGNAL);

    signal(SIGPIPE, SIG_IGN);

    unlink(SOCKET_PATH);

    server_fd = socket(AF_UNIX, SOCK_STREAM, 0);

    if (server_fd < 0) {
        free(clients);
        return 1;
    }

    memset(&address, 0, sizeof(address));
    address.sun_family = AF_UNIX;

    strncpy(address.sun_path, SOCKET_PATH,
            sizeof(address.sun_path) - 1);

    if (bind(server_fd, (struct sockaddr *)&address,
             sizeof(address)) < 0) {
        close(server_fd);
        unlink(SOCKET_PATH);
        free(clients);
        return 1;
    }

    if (listen(server_fd, 128) < 0) {
        close(server_fd);
        unlink(SOCKET_PATH);
        free(clients);
        return 1;
    }

    char ready = '1';

    if (write(ready_fd, &ready, 1) != 1) {
        close(server_fd);
        unlink(SOCKET_PATH);
        free(clients);
        return 1;
    }

    close(ready_fd);

    /* Принимаем подключения клиентов. */
    while (accepted < count) {
        int fd = accept(server_fd, NULL, NULL);

        if (fd < 0) {
            if (errno == EINTR)
                continue;

            failures++;
            break;
        }

        clients[accepted].fd = fd;
        clients[accepted].active = 1;
        clients[accepted].position = 0;

        accepted++;
        active_count++;
    }

    close(server_fd);

    /* Запускаем асинхронное чтение для всех клиентов. */
    for (int i = 0; i < accepted; i++) {
        if (start_read(&clients[i]) < 0) {
            failures++;
            clients[i].active = 0;
            close(clients[i].fd);
            clients[i].fd = -1;
            active_count--;
        }
    }

    /*
       Ожидаем сигналы о завершении асинхронных операций.
       После сигнала проверяем состояние всех клиентов.
    */
    while (active_count > 0) {
        int progress = 0;

        for (int i = 0; i < accepted; i++) {
            struct client *c = &clients[i];

            if (!c->active)
                continue;

            int error = aio_error(&c->cb);

            if (error == EINPROGRESS)
                continue;

            if (error != 0) {
                (void)aio_return(&c->cb);

                failures++;
                c->active = 0;
                close(c->fd);
                c->fd = -1;
                active_count--;
                progress = 1;
                continue;
            }

            ssize_t result = aio_return(&c->cb);

            if (result <= 0) {
                failures++;
                c->active = 0;
                close(c->fd);
                c->fd = -1;
                active_count--;
                progress = 1;
                continue;
            }

            c->position += (size_t)result;

            /* Операция завершилась частично. */
            if (c->position < MESSAGE_SIZE) {
                int rc;

                if (c->state == STATE_READ)
                    rc = start_read(c);
                else
                    rc = start_write(c);

                if (rc < 0) {
                    failures++;
                    c->active = 0;
                    close(c->fd);
                    c->fd = -1;
                    active_count--;
                }

                progress = 1;
                continue;
            }

            if (c->state == STATE_READ) {
                /* Преобразуем сообщение в заглавные буквы. */
                for (int j = 0; j < MESSAGE_SIZE; j++) {
                    c->buffer[j] = (char)toupper(
                        (unsigned char)c->buffer[j]);
                }

                c->position = 0;

                if (start_write(c) < 0) {
                    failures++;
                    c->active = 0;
                    close(c->fd);
                    c->fd = -1;
                    active_count--;
                }

                progress = 1;
            } else {
                /* Ответ отправлен. */
                c->requests++;
                c->position = 0;

                if (c->requests >= REQUESTS) {
                    c->active = 0;
                    close(c->fd);
                    c->fd = -1;
                    active_count--;
                } else {
                    if (start_read(c) < 0) {
                        failures++;
                        c->active = 0;
                        close(c->fd);
                        c->fd = -1;
                        active_count--;
                    }
                }

                progress = 1;
            }
        }

        if (active_count > 0 && !progress)
            sigsuspend(&wait_set);
    }

    unlink(SOCKET_PATH);
    free(clients);

    return failures == 0 ? 0 : 1;
}

static int connect_server(void)
{
    int fd;
    struct sockaddr_un address;

    fd = socket(AF_UNIX, SOCK_STREAM, 0);

    if (fd < 0)
        return -1;

    memset(&address, 0, sizeof(address));
    address.sun_family = AF_UNIX;

    strncpy(address.sun_path, SOCKET_PATH,
            sizeof(address.sun_path) - 1);

    if (connect(fd, (struct sockaddr *)&address,
                sizeof(address)) < 0) {
        close(fd);
        return -1;
    }

    return fd;
}

static int run_client(int number)
{
    int fd = connect_server();

    if (fd < 0)
        return 1;

    for (int r = 0; r < REQUESTS; r++) {
        char message[MESSAGE_SIZE];
        char expected[MESSAGE_SIZE];
        char actual[MESSAGE_SIZE];

        memset(message, 0, sizeof(message));

        snprintf(message, sizeof(message),
                 "client_%d_request_%d hello world",
                 number, r);

        memcpy(expected, message, sizeof(message));

        for (int j = 0; j < MESSAGE_SIZE; j++) {
            expected[j] = (char)toupper(
                (unsigned char)expected[j]);
        }

        if (send_all(fd, message, sizeof(message)) < 0 ||
            receive_all(fd, actual, sizeof(actual)) < 0) {
            close(fd);
            return 1;
        }

        if (memcmp(actual, expected, sizeof(actual)) != 0) {
            close(fd);
            return 1;
        }
    }

    close(fd);
    return 0;
}

int main(int argc, char *argv[])
{
    int count = 5;
    int failures = 0;
    int ready_pipe[2];

    pid_t server_pid;
    pid_t *clients;

    struct timespec start, finish;

    if (argc > 1)
        count = atoi(argv[1]);

    if (count < 1 || count > CLIENT_LIMIT) {
        fprintf(stderr, "Количество клиентов: от 1 до %d\n",
                CLIENT_LIMIT);
        return 1;
    }

    clients = calloc((size_t)count, sizeof(pid_t));

    if (clients == NULL) {
        perror("calloc");
        return 1;
    }

    signal(SIGPIPE, SIG_IGN);
    unlink(SOCKET_PATH);

    if (pipe(ready_pipe) < 0) {
        perror("pipe");
        free(clients);
        return 1;
    }

    server_pid = fork();

    if (server_pid < 0) {
        perror("fork");
        close(ready_pipe[0]);
        close(ready_pipe[1]);
        free(clients);
        return 1;
    }

    if (server_pid == 0) {
        close(ready_pipe[0]);

        int result = server(count, ready_pipe[1]);

        _exit(result);
    }

    close(ready_pipe[1]);

    char ready;

    if (read(ready_pipe[0], &ready, 1) != 1) {
        fprintf(stderr, "ОШИБКА: сервер не запустился\n");

        kill(server_pid, SIGTERM);
        waitpid(server_pid, NULL, 0);

        close(ready_pipe[0]);
        free(clients);
        unlink(SOCKET_PATH);

        return 1;
    }

    close(ready_pipe[0]);

    printf("СЕРВЕР ЗАПУЩЕН\n");
    printf("Клиентов: %d\n", count);
    printf("Запросов на клиента: %d\n", REQUESTS);
    printf("Всего запросов: %d\n", count * REQUESTS);

    clock_gettime(CLOCK_MONOTONIC, &start);

    for (int i = 0; i < count; i++) {
        clients[i] = fork();

        if (clients[i] < 0) {
            perror("fork клиента");
            clients[i] = -1;
            failures++;
        } else if (clients[i] == 0) {
            _exit(run_client(i + 1));
        }
    }

    /* Дожидаемся завершения всех клиентов. */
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

    /*
       Если не удалось создать всех клиентов,
       завершаем сервер, чтобы он не ждал подключения вечно.
    */
    if (failures > 0)
        kill(server_pid, SIGTERM);

    int server_status;

    if (waitpid(server_pid, &server_status, 0) < 0 ||
        !WIFEXITED(server_status) ||
        WEXITSTATUS(server_status) != 0) {
        failures++;
    }

    clock_gettime(CLOCK_MONOTONIC, &finish);

    double elapsed =
        (double)(finish.tv_sec - start.tv_sec) +
        (double)(finish.tv_nsec - start.tv_nsec) /
        1000000000.0;

    printf("Время выполнения: %.6f секунд\n", elapsed);
    printf("Время выполнения: %.3f миллисекунд\n",
           elapsed * 1000.0);

    if (failures == 0)
        printf("ТЕСТ ПРОЙДЕН\n");
    else
        printf("ТЕСТ НЕ ПРОЙДЕН: ошибок — %d\n", failures);

    printf("СЕРВЕР ОСТАНОВЛЕН\n");

    unlink(SOCKET_PATH);
    free(clients);

    return failures == 0 ? 0 : 1;
}

