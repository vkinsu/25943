

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#ifdef __sun
/* в solaris описание i_setsig и флагов s_* лежит в stropts.h */
#include <stropts.h>
#endif

/* в некоторых системах сигнал называется sigpoll, а не sigio */
#ifndef SIGPOLL
#define SIGPOLL SIGIO
#endif

#define ADDRFILE "/tmp/task32.addr"

/* шаблон пути сокета, номер подставляется при подборе свободного имени */
#define SOCK_TEMPLATE "/tmp/task32_%d.sock"

/* максимальное число одновременно обслуживаемых клиентов */
#define MAX_CLIENTS 64

/* размер буфера чтения */
#define BUF_SIZE 512

/* слоты клиентов, -1 значит слот свободен */
static int clients[MAX_CLIENTS];

static int client_count = 0;

static volatile sig_atomic_t stop_flag = 0;

static volatile sig_atomic_t io_event = 0;

static volatile int io_fd = -1;

static sigset_t io_mask;

/* маска для sigsuspend: разрешены сигнал ввода-вывода, sigalrm и завершение */
static sigset_t wait_mask;

static void on_stop(int sig)
{
    (void)sig;
    stop_flag = 1;
}

static void on_io(int sig, siginfo_t *info, void *ctx)
{
    (void)sig;
    (void)ctx;
    io_event = 1;
#if defined(__sun)
    if (info != NULL)
        io_fd = info->si_fd;
#elif defined(F_SETSIG) && defined(POLL_IN)
    if (info != NULL && (info->si_code == POLL_IN || info->si_code == POLL_HUP))
        io_fd = info->si_fd;
#else
    (void)info;
#endif
}

static void on_alarm(int sig)
{
    (void)sig;
    io_event = 1;
    alarm(1);
}

static void make_async(int fd)
{
    int flags;

    flags = fcntl(fd, F_GETFL, 0);
    if (flags == -1)
        flags = 0;

#ifdef __sun

    fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    ioctl(fd, I_SETSIG, S_INPUT | S_RDNORM | S_HANGUP);
#else
    fcntl(fd, F_SETOWN, getpid());
    fcntl(fd, F_SETFL, flags | O_NONBLOCK | O_ASYNC);
#ifdef F_SETSIG
    fcntl(fd, F_SETSIG, SIGPOLL);
#endif
#endif
}

/* обработчики сигналов и маски для sigsuspend */
static void setup_signals(void)
{
    struct sigaction sa;

    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_stop;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = on_io;
    sa.sa_flags = SA_SIGINFO;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGPOLL, &sa, NULL);

    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_alarm;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGALRM, &sa, NULL);

    /* sigpoll блокируем постоянно, ждем его только в sigsuspend */
    sigemptyset(&io_mask);
    sigaddset(&io_mask, SIGPOLL);
    sigprocmask(SIG_BLOCK, &io_mask, NULL);

    /* в sigsuspend разрешаем sigpoll, sigalrm и сигналы завершения */
    sigfillset(&wait_mask);
    sigdelset(&wait_mask, SIGPOLL);
    sigdelset(&wait_mask, SIGALRM);
    sigdelset(&wait_mask, SIGINT);
    sigdelset(&wait_mask, SIGTERM);

    /* страховочное пробуждение раз в секунду */
    alarm(1);

    /* вывод сразу, без буфера, чтобы текст появлялся как пришел */
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
}

/* занять свободный слот под нового клиента */
static void add_client(int fd)
{
    int i;

    for (i = 0; i < MAX_CLIENTS; i++)
    {
        if (clients[i] == -1)
        {
            clients[i] = fd;
            make_async(fd);
            client_count++;
            return;
        }
    }

    close(fd);
}

/* читаем все готовые данные от клиента и печатаем в верхнем регистре */
static void read_client(int slot)
{
    int fd = clients[slot];
    char buf[BUF_SIZE];
    ssize_t n;
    ssize_t k;

    for (;;)
    {
        n = read(fd, buf, sizeof(buf));

        if (n > 0)
        {
            for (k = 0; k < n; k++)
                buf[k] = (char)toupper((unsigned char)buf[k]);

            /* метка клиента, чтобы в общей выдаче было видно, кто прислал данные */
            fprintf(stdout, "\n[client %d fd=%d] ", slot, fd);
            fwrite(buf, 1, (size_t)n, stdout);
            continue;
        }

        if (n == 0)
        {
            /* клиент закрыл соединение */
            close(fd);
            clients[slot] = -1;
            client_count--;
            return;
        }

        if (errno == EINTR)
            continue;
        if (errno == EAGAIN || errno == EWOULDBLOCK)
            return;

        /* прочая ошибка - соединение испорчено, закрываем */
        close(fd);
        clients[slot] = -1;
        client_count--;
        return;
    }
}

int main(void)
{
    int listen_fd;
    int fd;
    int i;
    struct sockaddr_un addr;
    char sock_path[sizeof(addr.sun_path)];
    int attempt;
    FILE *af;

    signal(SIGTTIN, SIG_IGN);
    signal(SIGTTOU, SIG_IGN);

    setup_signals();

    for (i = 0; i < MAX_CLIENTS; i++)
        clients[i] = -1;

    listen_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (listen_fd == -1)
    {
        perror("socket");
        return 1;
    }

    sock_path[0] = '\0';
    for (attempt = 0; attempt < 20; attempt++)
    {
        if (attempt == 0)
            snprintf(sock_path, sizeof(sock_path), "/tmp/task32.sock");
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

    if (listen(listen_fd, 16) == -1)
    {
        perror("listen");
        close(listen_fd);
        unlink(sock_path);
        return 1;
    }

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

    make_async(listen_fd);

    fprintf(stderr, "сервер слушает %s, ctrl+c - выход\n", sock_path);

    while (!stop_flag)
    {

        while (!io_event && !stop_flag)
            sigsuspend(&wait_mask);

        io_event = 0;

        if (io_fd != -1)
        {
            int signaled = io_fd;
            io_fd = -1;

            if (signaled == listen_fd)
            {
                fd = accept(listen_fd, NULL, NULL);
                if (fd != -1)
                    add_client(fd);
            }
            else
            {
                for (i = 0; i < MAX_CLIENTS; i++)
                {
                    if (clients[i] == signaled)
                    {
                        read_client(i);
                        break;
                    }
                }
            }
        }
        else
        {

            for (;;)
            {
                fd = accept(listen_fd, NULL, NULL);
                if (fd == -1)
                {
                    if (errno == EINTR)
                        continue;
                    break;
                }
                add_client(fd);
            }

            for (i = 0; i < MAX_CLIENTS; i++)
            {
                if (clients[i] != -1)
                    read_client(i);
            }
        }
    }

    for (i = 0; i < MAX_CLIENTS; i++)
    {
        if (clients[i] != -1)
            close(clients[i]);
    }
    close(listen_fd);
    unlink(sock_path);

    af = fopen(ADDRFILE, "r");
    if (af != NULL)
    {
        char cur[sizeof(sock_path)];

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
