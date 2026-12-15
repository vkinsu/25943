#define _POSIX_C_SOURCE 200809L
#ifdef __sun
#define __EXTENSIONS__
#endif

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#define SOCKET_PATH "./task30.sock"

int main(int argc, char *argv[])
{
    if (argc != 2) {
        fprintf(stderr, "Usage: %s \"text\"\n", argv[0]);
        return EXIT_FAILURE;
    }

    struct sockaddr_un address = {0};
    address.sun_family = AF_UNIX;
    snprintf(address.sun_path, sizeof(address.sun_path), "%s", SOCKET_PATH);

    if (signal(SIGPIPE, SIG_IGN) == SIG_ERR) {
        perror("signal");
        return EXIT_FAILURE;
    }

    int connection = socket(AF_UNIX, SOCK_STREAM, 0);
    if (connection == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    if (connect(connection, (struct sockaddr *)&address, sizeof(address)) == -1) {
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

    // отправляем фразу и закрываем соединение
    int result = EXIT_SUCCESS;

    if (fprintf(output, "%s\n", argv[1]) < 0) {
        perror("fprintf");
        result = EXIT_FAILURE;
    }

    if (fclose(output) == EOF) {
        perror("fclose");
        result = EXIT_FAILURE;
    }

    return result;
}