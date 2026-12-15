#define _POSIX_C_SOURCE 200809L
#ifdef __sun
#define __EXTENSIONS__
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <time.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>

#define SOCKET_PATH "./task31.sock"

int main(int argc, char *argv[])
{
    if (argc != 2) {
        fprintf(stderr, "Usage: %s \"text\"\n", argv[0]);
        return EXIT_FAILURE;
    }

    signal(SIGPIPE, SIG_IGN);

    struct sockaddr_un address = {0};
    address.sun_family = AF_UNIX;
    strcpy(address.sun_path, SOCKET_PATH);

    int connection = socket(AF_UNIX, SOCK_STREAM, 0);

    if (connection == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    if (connect(connection, (struct sockaddr *)&address,
                sizeof(address)) == -1) {
        perror("connect");
        close(connection);
        return EXIT_FAILURE;
    }

    FILE *output = fdopen(connection, "w");

    if (output == NULL) {
        perror("fdopen");
        close(connection);
        return EXIT_FAILURE;
    }

    srand((unsigned int)(time(NULL) + getpid()));

    int length = strlen(argv[1]);
    int position = 0;
    struct timespec delay = {0, 100000000};

    // Отправляем текст блоками случайной длины
    while (position < length) {
        int count = 1 + rand() % 5;

        if (count > length - position)
            count = length - position;

        if (fprintf(output, "%.*s\n", count,
                    argv[1] + position) < 0 ||
            fflush(output) == EOF) {
            perror("send");
            fclose(output);
            return EXIT_FAILURE;
        }

        position += count;
        nanosleep(&delay, NULL);
    }

    if (fclose(output) == EOF) {
        perror("fclose");
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}