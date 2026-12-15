#define _DEFAULT_SOURCE
#define _POSIX_C_SOURCE 200809L

#include "common.h"

#include <sys/file.h>
#include <sys/ioctl.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

#define MAX_CLIENTS 16
#define LINE_BUF_SIZE 1024
#define READ_BUF_SIZE 512

typedef struct {
    int fd;
    int id;
    char line_buf[LINE_BUF_SIZE];
    size_t line_len;
    size_t bytes;
    char label;
    struct timeval first_byte;
    bool has_data;
} client_slot_t;

static volatile sig_atomic_t io_ready = 0;
static volatile sig_atomic_t stop_server = 0;

static bool completed_a = false;
static bool completed_b = false;
static double rate_a = 0.0;
static double rate_b = 0.0;

// обработчик сигнала асинхронного ввода-вывода sigio
static void handle_sigio(int sig)
{
    (void)sig;
    io_ready = 1;
}

// обработчик сигналов остановки сервера
static void handle_stop_sig(int sig)
{
    stop_server = sig;
}

// перевод сокета в неблокирующий режим с генерацией сигнала sigio при событиях
static int enable_async_io(int fd)
{
    if (fcntl(fd, F_SETOWN, getpid()) == -1)
    {
        perror("fcntl(F_SETOWN)");
        return -1;
    }

    int flags = fcntl(fd, F_GETFL, 0);
    if (flags == -1)
    {
        perror("fcntl(F_GETFL)");
        return -1;
    }

#ifdef O_ASYNC
    int async_flag = O_ASYNC;
#elif defined(FASYNC)
    int async_flag = FASYNC;
#else
    int async_flag = 0;
#endif

    if (fcntl(fd, F_SETFL, flags | O_NONBLOCK | async_flag) == -1)
    {
        perror("fcntl(F_SETFL)");
        return -1;
    }

#if !defined(O_ASYNC) && !defined(FASYNC)
    int on = 1;
    if (ioctl(fd, FIOASYNC, &on) == -1)
    {
        perror("ioctl(FIOASYNC)");
        return -1;
    }
#endif

    return 0;
}


// накопление символов в буфере клиента и вывод строки с префиксом
static void process_client_char(client_slot_t *client, char ch)
{
    if (!client->has_data)
    {
        gettimeofday(&client->first_byte, NULL);
        client->has_data = true;
    }

    char upper = (char)toupper((unsigned char)ch);

    if (upper == '\r')
    {
        return;
    }

    if (upper == '\n')
    {
        printf("[клиент #%d]: %.*s\n", client->id, (int)client->line_len, client->line_buf);
        fflush(stdout);
        client->line_len = 0;
        return;
    }

    // определение метки клиента по первому полученному символу a или b
    if (client->label == 0 && (upper == 'A' || upper == 'B'))
    {
        client->label = upper;
    }

    client->bytes++;

    if (client->line_len < LINE_BUF_SIZE - 1)
    {
        client->line_buf[client->line_len++] = upper;
    }
    else
    {
        printf("[клиент #%d]: %.*s\n", client->id, (int)client->line_len, client->line_buf);
        fflush(stdout);
        client->line_len = 0;
        client->line_buf[client->line_len++] = upper;
    }
}

// подсчет статистики скорости передачи и сравнение клиентов a и b
static void print_client_statistics(client_slot_t *client)
{
    if (client->line_len > 0)
    {
        printf("[клиент #%d]: %.*s\n", client->id, (int)client->line_len, client->line_buf);
        fflush(stdout);
        client->line_len = 0;
    }

    if (!client->has_data)
    {
        return;
    }

    struct timeval end;
    gettimeofday(&end, NULL);

    double seconds = (double)(end.tv_sec - client->first_byte.tv_sec) +
                     (double)(end.tv_usec - client->first_byte.tv_usec) / 1000000.0;
    if (seconds < 0.000001)
    {
        seconds = 0.000001;
    }

    double speed = (double)client->bytes / seconds;

    fprintf(stderr, "клиент #%d (%c): %zu байт, %.3f с, %.1f байт/с\n",
            client->id,
            client->label ? client->label : '?',
            client->bytes,
            seconds,
            speed);

    if (client->label == 'A')
    {
        rate_a = speed;
        completed_a = true;
    }
    else if (client->label == 'B')
    {
        rate_b = speed;
        completed_b = true;
    }

    if (completed_a && completed_b)
    {
        if (rate_a > rate_b)
        {
            fprintf(stderr, "быстрее в этом запуске: клиент A (%.1f против %.1f байт/с)\n", rate_a, rate_b);
        }
        else if (rate_b > rate_a)
        {
            fprintf(stderr, "быстрее в этом запуске: клиент B (%.1f против %.1f байт/с)\n", rate_b, rate_a);
        }
        else
        {
            fprintf(stderr, "скорости клиентов A и B равны (%.1f байт/с)\n", rate_a);
        }
        completed_a = false;
        completed_b = false;
    }
}

// закрытие клиентского слота с выводом статистики
static void disconnect_client(client_slot_t *client)
{
    print_client_statistics(client);
    printf("клиент #%d отключился\n", client->id);
    fflush(stdout);
    close(client->fd);
    client->fd = -1;
}

int main(void)
{
    char socket_path[sizeof(((struct sockaddr_un *)0)->sun_path)];
    int server_fd;
    struct sockaddr_un address;
    struct sigaction sa_io;
    struct sigaction sa_stop;
    sigset_t block_mask;
    sigset_t empty_mask;
    client_slot_t clients[MAX_CLIENTS];
    int next_client_id = 1;
    bool had_clients = false;

    if (get_socket_path(socket_path, sizeof(socket_path)) == -1)
    {
        return EXIT_FAILURE;
    }

    memset(clients, 0, sizeof(clients));
    for (int i = 0; i < MAX_CLIENTS; ++i)
    {
        clients[i].fd = -1;
    }

    // игнорирование сигналов фонового терминала и разрыва канала
    signal(SIGPIPE, SIG_IGN);
    signal(SIGTTIN, SIG_IGN);
    signal(SIGTTOU, SIG_IGN);

    // блокировка sigio на время разбора сокетов, чтобы не пропустить сигнал
    sigemptyset(&block_mask);
    sigaddset(&block_mask, SIGIO);
    sigemptyset(&empty_mask);

    if (sigprocmask(SIG_BLOCK, &block_mask, NULL) == -1)
    {
        perror("sigprocmask");
        return EXIT_FAILURE;
    }

    memset(&sa_io, 0, sizeof(sa_io));
    sa_io.sa_handler = handle_sigio;
    sigemptyset(&sa_io.sa_mask);
    if (sigaction(SIGIO, &sa_io, NULL) == -1)
    {
        perror("sigaction(SIGIO)");
        return EXIT_FAILURE;
    }

    memset(&sa_stop, 0, sizeof(sa_stop));
    sa_stop.sa_handler = handle_stop_sig;
    sigemptyset(&sa_stop.sa_mask);
    sigaction(SIGINT, &sa_stop, NULL);
    sigaction(SIGTERM, &sa_stop, NULL);
    sigaction(SIGHUP, &sa_stop, NULL);

    server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (server_fd == -1)
    {
        perror("socket");
        return EXIT_FAILURE;
    }

    memset(&address, 0, sizeof(address));
    address.sun_family = AF_UNIX;
    strncpy(address.sun_path, socket_path, sizeof(address.sun_path) - 1);

    if (bind(server_fd, (struct sockaddr *)&address, sizeof(address)) == -1)
    {
        perror("bind");
        close(server_fd);
        return EXIT_FAILURE;
    }

    if (listen(server_fd, MAX_CLIENTS) == -1)
    {
        perror("listen");
        close(server_fd);
        unlink(socket_path);
        return EXIT_FAILURE;
    }

    if (enable_async_io(server_fd) == -1)
    {
        close(server_fd);
        unlink(socket_path);
        return EXIT_FAILURE;
    }

    printf("сервер (async sigio) запущен (PID: %ld) на %s\n", (long)getpid(), socket_path);
    fflush(stdout);

    // первичный проход на случай подключения клиентов до включения sigio
    io_ready = 1;

    while (!stop_server)
    {
        while (!io_ready && !stop_server)
        {
            // атомарное снятие маски sigio и ожидание прихода сигнала
            sigsuspend(&empty_mask);
        }

        if (stop_server)
        {
            break;
        }

        io_ready = 0;

        // принятие всех накопившихся подключений из очереди
        for (;;)
        {
            int new_fd = accept(server_fd, NULL, NULL);
            if (new_fd == -1)
            {
                if (errno == EAGAIN || errno == EWOULDBLOCK)
                {
                    break;
                }
                if (errno == EINTR)
                {
                    continue;
                }
                perror("accept");
                break;
            }

            if (enable_async_io(new_fd) == -1)
            {
                close(new_fd);
                continue;
            }

            bool placed = false;
            for (int i = 0; i < MAX_CLIENTS; ++i)
            {
                if (clients[i].fd == -1)
                {
                    memset(&clients[i], 0, sizeof(clients[i]));
                    clients[i].fd = new_fd;
                    clients[i].id = next_client_id++;
                    had_clients = true;
                    placed = true;
                    printf("подключен клиент #%d (fd=%d)\n", clients[i].id, new_fd);
                    fflush(stdout);
                    break;
                }
            }

            if (!placed)
            {
                fprintf(stderr, "достигнут лимит клиентов\n");
                close(new_fd);
            }
        }

        // вычитывание всех доступных данных от каждого клиента до eagain
        int active_clients = 0;
        for (int i = 0; i < MAX_CLIENTS; ++i)
        {
            if (clients[i].fd == -1)
            {
                continue;
            }

            for (;;)
            {
                char buf[READ_BUF_SIZE];
                ssize_t n = read(clients[i].fd, buf, sizeof(buf));

                if (n > 0)
                {
                    for (ssize_t k = 0; k < n; ++k)
                    {
                        process_client_char(&clients[i], buf[k]);
                    }
                }
                else if (n == 0)
                {
                    disconnect_client(&clients[i]);
                    break;
                }
                else
                {
                    if (errno == EAGAIN || errno == EWOULDBLOCK)
                    {
                        break;
                    }
                    if (errno == EINTR)
                    {
                        continue;
                    }
                    disconnect_client(&clients[i]);
                    break;
                }
            }

            if (clients[i].fd != -1)
            {
                active_clients++;
            }
        }

        if (had_clients && active_clients == 0)
        {
            break;
        }
    }

    for (int i = 0; i < MAX_CLIENTS; ++i)
    {
        if (clients[i].fd != -1)
        {
            close(clients[i].fd);
        }
    }

    printf("сервер завершает работу\n");
    close(server_fd);
    unlink(socket_path);

    return EXIT_SUCCESS;
}