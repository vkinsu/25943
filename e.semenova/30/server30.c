#include "common.h"

int main(int argc, char *argv[])
{
    int server;
    int client;
    int state;

    if (argc != 2) {
        fprintf(stderr, "Usage: %s socket_path\n", argv[0]);
        return EXIT_FAILURE;
    }

    server = create_server(argv[1]);

    do {
        client = accept(server, NULL, NULL);
    } while (client == -1 && errno == EINTR);

    if (client == -1) {
        fail("accept");
    }

    close(server);

    do {
        state = receive_text(client);
    } while (state >= 0);

    close(client);

    return state == -2 ? EXIT_FAILURE : EXIT_SUCCESS;
}
