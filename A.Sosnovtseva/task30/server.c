#define _POSIX_C_SOURCE 200809L
#ifdef __sun
#define __EXTENSIONS__
#endif

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#define SOCKET_PATH "./task30.sock"

static int print_uppercase(int connection)
{
    FILE *input = fdopen(connection, "r");
    if (input == NULL) {
        perror("fdopen");
        close(connection);
        return EXIT_FAILURE;
    }

    int result = EXIT_SUCCESS;
    int ch;

    // читаем текст до закрытия соединения клиентом
    while ((ch = fgetc(input)) != EOF) {
        if (putchar(toupper(ch)) == EOF) {
            perror("putchar");
            result = EXIT_FAILURE;
            break;
        }
    }

    if (ferror(input)) {
        perror("read socket");
        result = EXIT_FAILURE;
    }

    if (fflush(stdout) == EOF) {
        perror("fflush");
        result = EXIT_FAILURE;
    }

    fclose(input);
    return result;
}

int main(void)
{
    struct sockaddr_un address = {0};
    address.sun_family = AF_UNIX;
    snprintf(address.sun_path, sizeof(address.sun_path), "%s", SOCKET_PATH);

    int listener = socket(AF_UNIX, SOCK_STREAM, 0);
    if (listener == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    if (bind(listener, (struct sockaddr *)&address, sizeof(address)) == -1) {
        perror("bind");
        close(listener);
        return EXIT_FAILURE;
    }

    int result = EXIT_FAILURE;

    if (listen(listener, 1) == -1) {
        perror("listen");
        close(listener);
    } else {
        // принимаем одного клиента
        int connection;
        do {
            connection = accept(listener, NULL, NULL);
        } while (connection == -1 && errno == EINTR);

        if (connection == -1) {
            perror("accept");
        }
        close(listener);

        if (connection != -1) {
            result = print_uppercase(connection);
        }
    }

    if (unlink(SOCKET_PATH) == -1) {
        perror("unlink");
        return EXIT_FAILURE;
    }

    return result;
}