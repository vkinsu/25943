#define _POSIX_C_SOURCE 200112L

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <signal.h>
#include <ctype.h>
#include <errno.h>

static int write_all(int fd, const char *buffer, size_t length)
{
    while (length > 0) {
        ssize_t written = write(fd, buffer, length);

        if (written == -1) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }

        if (written == 0) {
            errno = EIO;
            return -1;
        }

        buffer += written;
        length -= (size_t)written;
    }

    return 0;
}

int main(void)
{
    int channel[2];
    pid_t pid;
    int status;
    int result = EXIT_SUCCESS;
    char buffer[4096];
    ssize_t length;

    if (signal(SIGPIPE, SIG_IGN) == SIG_ERR) {
        perror("signal");
        return EXIT_FAILURE;
    }

    if (pipe(channel) == -1) {
        perror("pipe");
        return EXIT_FAILURE;
    }

    pid = fork();

    if (pid == -1) {
        perror("fork");
        close(channel[0]);
        close(channel[1]);
        return EXIT_FAILURE;
    }

    if (pid == 0) {
        size_t i;

        close(channel[1]);

        for (;;) {
            length = read(channel[0], buffer, sizeof(buffer));

            if (length == -1) {
                if (errno == EINTR) {
                    continue;
                }
                perror("read");
                close(channel[0]);
                _exit(EXIT_FAILURE);
            }

            if (length == 0) {
                break;
            }

            for (i = 0; i < (size_t)length; i++) {
                buffer[i] = (char)toupper((unsigned char)buffer[i]);
            }

            if (write_all(STDOUT_FILENO, buffer, (size_t)length) == -1) {
                perror("write");
                close(channel[0]);
                _exit(EXIT_FAILURE);
            }
        }

        close(channel[0]);
        _exit(EXIT_SUCCESS);
    }

    close(channel[0]);

    for (;;) {
        length = read(STDIN_FILENO, buffer, sizeof(buffer));

        if (length == -1) {
            if (errno == EINTR) {
                continue;
            }
            perror("read");
            result = EXIT_FAILURE;
            break;
        }

        if (length == 0) {
            break;
        }

        if (write_all(channel[1], buffer, (size_t)length) == -1) {
            perror("write");
            result = EXIT_FAILURE;
            break;
        }
    }

    close(channel[1]);

    while (waitpid(pid, &status, 0) == -1) {
        if (errno != EINTR) {
            perror("waitpid");
            return EXIT_FAILURE;
        }
    }

    if (!WIFEXITED(status) || WEXITSTATUS(status) != EXIT_SUCCESS) {
        result = EXIT_FAILURE;
    }

    return result;
}
