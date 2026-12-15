#include "common.h"
#include <sys/file.h>

struct client_node {
    int fd;
    struct client_node *next;
};

static volatile sig_atomic_t notified = 0;

static void handle_io(int signo)
{
    (void)signo;
    notified = 1;
}

static void make_async(int fd)
{
    int flags;

    if (fcntl(fd, F_SETOWN, getpid()) == -1) {
        fail("fcntl F_SETOWN");
    }

    flags = fcntl(fd, F_GETFL, 0);

    if (flags == -1 ||
        fcntl(fd, F_SETFL, flags | O_NONBLOCK | FASYNC) == -1) {
        fail("fcntl F_SETFL");
    }
}

int main(int argc, char *argv[])
{
    struct sigaction action;
    struct client_node *clients = NULL;
    sigset_t blocked;
    int server;

    if (argc != 2) {
        fprintf(stderr, "Usage: %s socket_path\n", argv[0]);
        return EXIT_FAILURE;
    }

    install_stop_handlers();

    memset(&action, 0, sizeof(action));
    action.sa_handler = handle_io;
    sigemptyset(&action.sa_mask);

    if (sigaction(SIGIO, &action, NULL) == -1) {
        fail("sigaction");
    }

    sigemptyset(&blocked);
    sigaddset(&blocked, SIGIO);
    sigaddset(&blocked, SIGINT);
    sigaddset(&blocked, SIGTERM);

    if (sigprocmask(SIG_UNBLOCK, &blocked, NULL) == -1) {
        fail("sigprocmask");
    }

    server = create_server(argv[1]);
    make_async(server);

    while (!stopped) {
        struct client_node **current;
        int progress = 0;
        int client;

        client = accept(server, NULL, NULL);

        if (client >= 0) {
            struct client_node *node;

            make_async(client);

            node = malloc(sizeof(*node));

            if (node == NULL) {
                fail("malloc");
            }

            node->fd = client;
            node->next = clients;
            clients = node;
            progress = 1;
        } else if (errno != EAGAIN && errno != EWOULDBLOCK &&
                   errno != EINTR) {
            fail("accept");
        }

        current = &clients;

        while (*current != NULL && !stopped) {
            struct client_node *node = *current;
            int state = receive_text(node->fd);

            if (state < 0) {
                close(node->fd);
                *current = node->next;
                free(node);
                progress = 1;
            } else {
                if (state > 0) {
                    progress = 1;
                }

                current = &node->next;
            }
        }

        if (!progress && !stopped) {
            sigset_t previous;

            if (sigprocmask(SIG_BLOCK, &blocked, &previous) == -1) {
                fail("sigprocmask");
            }

            if (!notified && !stopped) {
                sigsuspend(&previous);
            }

            notified = 0;

            if (sigprocmask(SIG_SETMASK, &previous, NULL) == -1) {
                fail("sigprocmask");
            }
        }
    }

    while (clients != NULL) {
        struct client_node *node = clients;

        clients = node->next;
        close(node->fd);
        free(node);
    }

    close(server);

    return EXIT_SUCCESS;
}
