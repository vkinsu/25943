#define _POSIX_C_SOURCE 200809L

#include "common.h"

#include <ctype.h>
#include <errno.h>
#include <poll.h>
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

static volatile sig_atomic_t stop_server = 0;

static bool completed_a = false;
static bool completed_b = false;
static double rate_a = 0.0;
static double rate_b = 0.0;

// обработчик сигналов остановки сервера
static void handle_sig(int sig)
{
    stop_server = sig;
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
    struct sigaction sa;
    client_slot_t clients[MAX_CLIENTS];
    struct pollfd pfds[MAX_CLIENTS + 1];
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

    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = handle_sig;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGHUP, &sa, NULL);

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

    printf("сервер (poll) запущен (PID: %ld) на %s\n", (long)getpid(), socket_path);
    fflush(stdout);

    while (!stop_server)
    {
        nfds_t nfds = 0;

        // нулевой элемент массива pollfd отвечает за прием новых подключений
        pfds[nfds].fd = server_fd;
        pfds[nfds].events = POLLIN;
        pfds[nfds].revents = 0;
        nfds++;

        int active_clients = 0;
        for (int i = 0; i < MAX_CLIENTS; ++i)
        {
            if (clients[i].fd != -1)
            {
                pfds[nfds].fd = clients[i].fd;
                pfds[nfds].events = POLLIN;
                pfds[nfds].revents = 0;
                nfds++;
                active_clients++;
            }
        }

        // завершение работы после отключения всех обслуживаемых клиентов
        if (had_clients && active_clients == 0)
        {
            break;
        }

        int ready = poll(pfds, nfds, -1);
        if (ready < 0)
        {
            if (errno == EINTR)
            {
                continue;
            }
            perror("poll");
            break;
        }

        // обработка нового входящего подключения
        if (pfds[0].revents & POLLIN)
        {
            int new_fd = accept(server_fd, NULL, NULL);
            if (new_fd != -1)
            {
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
        }

        // чтение данных от активных клиентов
        nfds_t pfd_idx = 1;
        for (int i = 0; i < MAX_CLIENTS; ++i)
        {
            if (clients[i].fd == -1)
            {
                continue;
            }

            short rev = pfds[pfd_idx++].revents;
            if (rev == 0)
            {
                continue;
            }

            if (rev & (POLLIN | POLLHUP | POLLERR))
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
                else if (n == 0 || (n < 0 && errno != EINTR))
                {
                    disconnect_client(&clients[i]);
                }
            }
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