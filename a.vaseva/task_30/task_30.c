#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <ctype.h>

#define SOCKET_PATH "/tmp/my_socket"

int main() {
    int server_fd, client_fd;
    struct sockaddr_un address;
    char buf[256];
    ssize_t n;
    int addr_len;

    server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (server_fd == -1) {
        perror("socket");
        exit(1);
    }

    unlink(SOCKET_PATH);

    memset(&address, 0, sizeof(address));
    address.sun_family = AF_UNIX;
    strncpy(address.sun_path, SOCKET_PATH, sizeof(address.sun_path) - 1);

    if (bind(server_fd, (struct sockaddr *)&address, sizeof(address)) == -1) {
        perror("bind");
        exit(1);
    }

    if (listen(server_fd, 1) == -1) {
        perror("listen");
        exit(1);
    }

    printf("Server is listening on %s...\n", SOCKET_PATH);

    addr_len = sizeof(address);
    client_fd = accept(server_fd, (struct sockaddr *)&address, (socklen_t *)&addr_len);
    if (client_fd == -1) {
        perror("accept");
        exit(1);
    }

    printf("Client connected. Receiving data...\n");

    while ((n = read(client_fd, buf, sizeof(buf) - 1)) > 0) {
        for (ssize_t i = 0; i < n; i++) {
            buf[i] = toupper((unsigned char)buf[i]);
        }
        buf[n] = '\0';
        printf("%s", buf);
    }

    printf("\nClient disconnected. Exiting.\n");

    close(client_fd);
    close(server_fd);
    unlink(SOCKET_PATH);

    return 0;
}
