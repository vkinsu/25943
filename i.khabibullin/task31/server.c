#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#define ADDRFILE "/tmp/task31.addr"

#define SOCK_TEMPLATE "/tmp/task31_%d.sock"

#define MAX_CLIENTS 64

#define BUF_SIZE 512

#define READ_BUDGET 4096

/* флаг завершения работы, выставляется в обработчике сигнала */
static volatile sig_atomic_t stop_flag = 0;

static void on_signal(int sig)
{
    (void)sig;
    stop_flag = 1;
}

int main(void)
{
    int listen_fd;
    int clients[MAX_CLIENTS];
    int i, max_fd, nready;
    struct sockaddr_un addr;
    fd_set readfds;
    struct sigaction sa;
    char buf[BUF_SIZE];
    char sock_path[sizeof(addr.sun_path)];
    ssize_t n;
    int attempt;
    FILE *af;

    signal(SIGTTIN, SIG_IGN);
    signal(SIGTTOU, SIG_IGN);

    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_signal;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    for (i = 0; i < MAX_CLIENTS; i++)
        clients[i] = -1;

    listen_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (listen_fd == -1)
    {
        perror("socket");
        return 1;
    }

    /* подбираем свободное имя сокета: если занято - пробуем со следующим номером */
    sock_path[0] = '\0';
    for (attempt = 0; attempt < 20; attempt++)
    {
        if (attempt == 0)
            snprintf(sock_path, sizeof(sock_path), "/tmp/task31.sock");
        else
            snprintf(sock_path, sizeof(sock_path), SOCK_TEMPLATE, attempt);

        memset(&addr, 0, sizeof(addr));
        addr.sun_family = AF_UNIX;
        strncpy(addr.sun_path, sock_path, sizeof(addr.sun_path) - 1);

        /* удаляем остаток от прошлого запуска, если он есть */
        unlink(sock_path);

        if (bind(listen_fd, (struct sockaddr *)&addr, sizeof(addr)) == 0)
            break;
    }

    if (attempt == 20)
    {
        perror("bind");
        close(listen_fd);
        return 1;
    }

    /* переводим сокет в режим прослушивания нескольких клиентов */
    if (listen(listen_fd, 8) == -1)
    {
        perror("listen");
        close(listen_fd);
        unlink(sock_path);
        return 1;
    }

    /* пишем путь к сокету в файл-адрес, откуда его прочитает клиент */
    af = fopen(ADDRFILE, "w");
    if (af == NULL)
    {
        perror("fopen");
        close(listen_fd);
        unlink(sock_path);
        return 1;
    }
    fprintf(af, "%s\n", sock_path);
    fclose(af);

    fprintf(stderr, "сервер слушает %s, ctrl+c - выход\n", sock_path);

    /* основной цикл мультиплексирования через select */
    while (!stop_flag)
    {
        FD_ZERO(&readfds);
        FD_SET(listen_fd, &readfds);
        max_fd = listen_fd;

        for (i = 0; i < MAX_CLIENTS; i++)
        {
            if (clients[i] != -1)
            {
                FD_SET(clients[i], &readfds);
                if (clients[i] > max_fd)
                    max_fd = clients[i];
            }
        }

        /* ждем готовности хотя бы одного дескриптора */
        nready = select(max_fd + 1, &readfds, NULL, NULL, NULL);
        if (nready == -1)
        {
            if (stop_flag)
                break;
            perror("select");
            continue;
        }

        if (FD_ISSET(listen_fd, &readfds))
        {
            int fd = accept(listen_fd, NULL, NULL);
            if (fd != -1)
            {
                for (i = 0; i < MAX_CLIENTS; i++)
                {
                    if (clients[i] == -1)
                    {
                        clients[i] = fd;
                        break;
                    }
                }
                if (i == MAX_CLIENTS)
                    close(fd);
            }
        }

        /* данные от уже подключенных клиентов */
        for (i = 0; i < MAX_CLIENTS; i++)
        {
            int fd = clients[i];

            if (fd == -1 || !FD_ISSET(fd, &readfds))
                continue;

            n = read(fd, buf, sizeof(buf));
            if (n <= 0)
            {
                /* клиент закрыл соединение или ошибка */
                close(fd);
                clients[i] = -1;
                continue;
            }

            {
                ssize_t k;
                for (k = 0; k < n; k++)
                    buf[k] = (char)toupper((unsigned char)buf[k]);
            }

            fprintf(stdout, "\n[client %d fd=%d] ", i, fd);
            fwrite(buf, 1, (size_t)n, stdout);
            fflush(stdout);
        }
    }

    /* закрываем все соединения */
    for (i = 0; i < MAX_CLIENTS; i++)
    {
        if (clients[i] != -1)
            close(clients[i]);
    }
    close(listen_fd);
    unlink(sock_path);

    /* убираем файл-адрес, если он указывает на наш сокет */
    af = fopen(ADDRFILE, "r");
    if (af != NULL)
    {
        char cur[sizeof(addr.sun_path)];

        if (fgets(cur, sizeof(cur), af) != NULL)
        {
            cur[strcspn(cur, "\n")] = '\0';
            if (strcmp(cur, sock_path) == 0)
                unlink(ADDRFILE);
        }
        fclose(af);
    }

    return 0;
}
