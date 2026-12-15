#define _POSIX_C_SOURCE 200112L

#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <unistd.h>
#include <errno.h>

static volatile sig_atomic_t count = 0;
static volatile sig_atomic_t finished = 0;

static void handle_signal(int signo)
{
    int saved_errno = errno;

    if (signo == SIGINT) {
        count++;
        (void)write(STDOUT_FILENO, "\a", 1);
    } else if (signo == SIGQUIT) {
        finished = 1;
    }

    errno = saved_errno;
}

int main(void)
{
    struct sigaction action;
    sigset_t blocked;
    sigset_t previous;
    sigset_t waiting;

    sigemptyset(&blocked);
    sigaddset(&blocked, SIGINT);
    sigaddset(&blocked, SIGQUIT);

    if (sigprocmask(SIG_BLOCK, &blocked, &previous) == -1) {
        perror("sigprocmask");
        return EXIT_FAILURE;
    }

    action.sa_handler = handle_signal;
    action.sa_mask = blocked;
    action.sa_flags = 0;

    if (sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGQUIT, &action, NULL) == -1) {
        perror("sigaction");
        return EXIT_FAILURE;
    }

    waiting = previous;
    sigdelset(&waiting, SIGINT);
    sigdelset(&waiting, SIGQUIT);

    while (!finished) {
        sigsuspend(&waiting);
    }

    if (printf("\nBell count: %d\n", (int)count) < 0) {
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
