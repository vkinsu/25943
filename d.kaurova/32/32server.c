#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/types.h>
#include <time.h>

#define SOCK_PATH "/tmp/text_socket"
#define BUF_SIZE 16
#define MAX_CLIENTS 64

#ifndef FNDELAY
#define FNDELAY O_NDELAY
#endif

#ifndef FASYNC
#ifdef O_ASYNC
#define FASYNC O_ASYNC
#else
#error "Asynchronous I/O flag is not available"
#endif
#endif

static volatile sig_atomic_t stop = 0;

static void on_sigio(int sig)
{
    (void)sig;
}

static void on_sigint(int sig)
{
    (void)sig;
    stop = 1;
}

static int set_async(int fd)
{
    int flags;

    if (fcntl(fd, F_SETOWN, getpid()) == -1) {
        perror("fcntl F_SETOWN");
        return -1;
    }

    flags = fcntl(fd, F_GETFL, 0);
    if (flags == -1) {
        perror("fcntl F_GETFL");
        return -1;
    }

    if (fcntl(fd, F_SETFL, flags | FNDELAY | FASYNC) == -1) {
        perror("fcntl F_SETFL");
        return -1;
    }

    return 0;
}

static void print_time(void)
{
    time_t now = time(NULL);
    struct tm *tm_info = localtime(&now);

    if (tm_info != NULL) {
        printf("[%02d:%02d:%02d] ",
               tm_info->tm_hour,
               tm_info->tm_min,
               tm_info->tm_sec);
    }
}

static double elapsed_ms(struct timespec start, struct timespec end)
{
    return (end.tv_sec - start.tv_sec) * 1000.0 +
           (end.tv_nsec - start.tv_nsec) / 1000000.0;
}

int main(void)
{
    int server_fd;
    int clients[MAX_CLIENTS];
    struct timespec start_time[MAX_CLIENTS];

    int client_count = 0;
    int i;

    struct sockaddr_un addr;
    struct sigaction sa;
    sigset_t block_mask;
    sigset_t old_mask;

    char buf[BUF_SIZE];

    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_sigio;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGIO, &sa, NULL);

    sa.sa_handler = on_sigint;
    sigaction(SIGINT, &sa, NULL);

    sigemptyset(&block_mask);
    sigaddset(&block_mask, SIGIO);
    sigaddset(&block_mask, SIGINT);

    if (sigprocmask(SIG_BLOCK, &block_mask, &old_mask) == -1) {
        perror("sigprocmask");
        return 1;
    }

    signal(SIGPIPE, SIG_IGN);

    unlink(SOCK_PATH);

    server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (server_fd == -1) {
        perror("socket");
        return 1;
    }

    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCK_PATH, sizeof(addr.sun_path) - 1);

    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        perror("bind");
        close(server_fd);
        return 1;
    }

    if (listen(server_fd, MAX_CLIENTS) == -1) {
        perror("listen");
        close(server_fd);
        unlink(SOCK_PATH);
        return 1;
    }

    if (set_async(server_fd) == -1) {
        close(server_fd);
        unlink(SOCK_PATH);
        return 1;
    }

    printf("Server listening on %s (Ctrl-C to stop)\n", SOCK_PATH);
    fflush(stdout);

    while (!stop) {
        sigsuspend(&old_mask);

        if (stop)
            break;

        while (1) {
            int conn_fd = accept(server_fd, NULL, NULL);

            if (conn_fd == -1) {
                if (errno == EWOULDBLOCK || errno == EAGAIN)
                    break;

                if (errno == EINTR)
                    continue;

                perror("accept");
                break;
            }

            if (client_count >= MAX_CLIENTS) {
                fprintf(stderr, "Too many clients\n");
                close(conn_fd);
                continue;
            }

            clients[client_count] = conn_fd;

            clock_gettime(CLOCK_MONOTONIC,
                          &start_time[client_count]);

            client_count++;

            print_time();
            printf("Client connected (fd=%d)\n", conn_fd);
            fflush(stdout);
        }

        int progress;

        do {
            progress = 0;

            for (i = 0; i < client_count; i++) {
                ssize_t n = read(clients[i], buf, sizeof(buf));

                if (n > 0) {
                    ssize_t j;

                    progress = 1;

                    for (j = 0; j < n; j++) {
                        buf[j] = (char)toupper(
                            (unsigned char)buf[j]);
                    }

                    print_time();
                    printf("Client fd=%d: ", clients[i]);
                    fwrite(buf, 1, (size_t)n, stdout);
                    printf("\n");
                    fflush(stdout);

                } else if (n == 0) {
                    struct timespec end_time;
                    int client_fd = clients[i];

                    clock_gettime(CLOCK_MONOTONIC, &end_time);

                    print_time();
                    printf("Client fd=%d disconnected (%.2f ms)\n",
                           client_fd,
                           elapsed_ms(start_time[i], end_time));
                    fflush(stdout);

                    close(client_fd);

                    clients[i] = clients[client_count - 1];
                    start_time[i] = start_time[client_count - 1];
                    client_count--;

                    i--;
                    progress = 1;

                } else if (errno != EAGAIN &&
                           errno != EWOULDBLOCK &&
                           errno != EINTR) {
                    int client_fd = clients[i];

                    perror("read");
                    close(client_fd);

                    clients[i] = clients[client_count - 1];
                    start_time[i] = start_time[client_count - 1];
                    client_count--;

                    i--;
                    progress = 1;
                }
            }
        } while (progress);
    }

    for (i = 0; i < client_count; i++) {
        close(clients[i]);
    }

    close(server_fd);
    unlink(SOCK_PATH);

    sigprocmask(SIG_SETMASK, &old_mask, NULL);

    print_time();
    printf("Server stopped\n");

    return 0;
}

