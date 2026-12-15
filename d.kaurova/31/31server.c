#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <poll.h>
#include <time.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/types.h>

#define SOCK_PATH "/tmp/text_socket"
#define BUF_SIZE 16
#define MAX_CLIENTS 64

static volatile sig_atomic_t stop = 0;

static void on_sigint(int sig)
{
    (void)sig;
    stop = 1;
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
    int listen_fd;
    struct sockaddr_un addr;

    struct pollfd fds[MAX_CLIENTS + 1];
    struct timespec start_time[MAX_CLIENTS + 1];

    int nfds = 1;
    int i;

    char buf[BUF_SIZE];

    signal(SIGPIPE, SIG_IGN);

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_sigint;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGINT, &sa, NULL);

    unlink(SOCK_PATH);

    listen_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (listen_fd == -1) {
        perror("socket");
        return 1;
    }

    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCK_PATH, sizeof(addr.sun_path) - 1);

    if (bind(listen_fd, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        perror("bind");
        close(listen_fd);
        return 1;
    }

    if (listen(listen_fd, MAX_CLIENTS) == -1) {
        perror("listen");
        close(listen_fd);
        unlink(SOCK_PATH);
        return 1;
    }

    printf("Server listening on %s (Ctrl-C to stop)\n", SOCK_PATH);
    fflush(stdout);

    memset(fds, 0, sizeof(fds));
    fds[0].fd = listen_fd;
    fds[0].events = POLLIN;

    while (!stop) {
        int ready = poll(fds, nfds, -1);

        if (ready == -1) {
            if (errno == EINTR)
                continue;

            perror("poll");
            break;
        }

        if (fds[0].revents & POLLIN) {
            int conn_fd;

            do {
                conn_fd = accept(listen_fd, NULL, NULL);
            } while (conn_fd == -1 && errno == EINTR);

            if (conn_fd != -1) {
                if (nfds < MAX_CLIENTS + 1) {
                    fds[nfds].fd = conn_fd;
                    fds[nfds].events = POLLIN;
                    fds[nfds].revents = 0;

                    clock_gettime(CLOCK_MONOTONIC,
                                  &start_time[nfds]);

                    nfds++;

                    print_time();
                    printf("Client connected (fd=%d)\n", conn_fd);
                    fflush(stdout);
                } else {
                    fprintf(stderr, "Too many clients\n");
                    close(conn_fd);
                }
            } else if (errno != EAGAIN && errno != EWOULDBLOCK) {
                perror("accept");
            }
        }

        for (i = 1; i < nfds; i++) {
            if (fds[i].revents & POLLIN) {
                int client_fd = fds[i].fd;
                ssize_t n = read(client_fd, buf, sizeof(buf));

                if (n > 0) {
                    ssize_t j;

                    for (j = 0; j < n; j++) {
                        buf[j] = (char)toupper(
                            (unsigned char)buf[j]);
                    }

                    print_time();
                    printf("Client fd=%d: ", client_fd);
                    fwrite(buf, 1, (size_t)n, stdout);
                    printf("\n");
                    fflush(stdout);

                } else if (n == 0) {
                    struct timespec end_time;

                    clock_gettime(CLOCK_MONOTONIC, &end_time);

                    print_time();
                    printf("Client fd=%d disconnected (%.2f ms)\n",
                           client_fd,
                           elapsed_ms(start_time[i], end_time));
                    fflush(stdout);

                    close(client_fd);

                    fds[i] = fds[nfds - 1];
                    start_time[i] = start_time[nfds - 1];
                    nfds--;
                    i--;

                } else {
                    if (errno == EINTR ||
                        errno == EAGAIN ||
                        errno == EWOULDBLOCK) {
                        continue;
                    }

                    perror("read");
                    close(client_fd);

                    fds[i] = fds[nfds - 1];
                    start_time[i] = start_time[nfds - 1];
                    nfds--;
                    i--;
                }

            } else if (fds[i].revents & (POLLERR | POLLHUP | POLLNVAL)) {
                int client_fd = fds[i].fd;
                struct timespec end_time;

                clock_gettime(CLOCK_MONOTONIC, &end_time);

                print_time();
                printf("Client fd=%d disconnected (%.2f ms)\n",
                       client_fd,
                       elapsed_ms(start_time[i], end_time));
                fflush(stdout);

                close(client_fd);

                fds[i] = fds[nfds - 1];
                start_time[i] = start_time[nfds - 1];
                nfds--;
                i--;
            }
        }
    }

    print_time();
    printf("Server stopped\n");
    fflush(stdout);

    for (i = 1; i < nfds; i++) {
        close(fds[i].fd);
    }

    close(listen_fd);
    unlink(SOCK_PATH);

    return 0;
}

