#define _POSIX_C_SOURCE 200112L

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

static int send_text(int write_fd, const char *text)
{
    FILE *output = fdopen(write_fd, "w");

    if (output == NULL) {
        perror("fdopen");
        close(write_fd);
        return EXIT_FAILURE;
    }

    int written = fprintf(output, "%s\n", text);
    int closed = fclose(output);
    if (written < 0 || closed == EOF) {
        perror("pipe output");
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}

static int print_uppercase(int read_fd)
{
    FILE *input = fdopen(read_fd, "r");

    if (input == NULL) {
        perror("fdopen");
        close(read_fd);
        return EXIT_FAILURE;
    }

    int result = EXIT_SUCCESS;
    int ch;
    while ((ch = fgetc(input)) != EOF) {
        if (putchar(toupper(ch)) == EOF) {
            perror("putchar");
            result = EXIT_FAILURE;
            break;
        }
    }

    if (ferror(input)) {
        perror("pipe input");
        result = EXIT_FAILURE;
    }

    fclose(input);
    if (fflush(stdout) == EOF) {
        perror("stdout");
        result = EXIT_FAILURE;
    }

    return result;
}

int main(int argc, char *argv[])
{
    if (argc > 2) {
        fprintf(stderr, "Usage: %s [text]\n", argv[0]);
        return EXIT_FAILURE;
    }

    const char *text = argc == 2 ? argv[1] : "Hello Ojfovmdo";
    int channel[2];

    if (pipe(channel) == -1) {
        perror("pipe");
        return EXIT_FAILURE;
    }

    pid_t child = fork();
    if (child == -1) {
        perror("fork");
        close(channel[0]);
        close(channel[1]);
        return EXIT_FAILURE;
    }

    if (child == 0) {
        close(channel[0]);
        _exit(send_text(channel[1], text));
    }

    close(channel[1]);
    int result = print_uppercase(channel[0]);

    int status;
    pid_t waited;
    do {
        waited = waitpid(child, &status, 0);
    } while (waited == -1 && errno == EINTR);

    if (waited == -1) {
        perror("waitpid");
        return EXIT_FAILURE;
    }

    if (!WIFEXITED(status) || WEXITSTATUS(status) != EXIT_SUCCESS)
        return EXIT_FAILURE;

    return result;
}