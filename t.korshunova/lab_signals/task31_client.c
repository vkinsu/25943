#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>

#define SOCKET_PATH "/tmp/task31_socket"

int main(void) {
    int fd;
    struct sockaddr_un addr;
    char buffer[1024];

    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) {
        perror("socket");
        return 1;
    }

    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strcpy(addr.sun_path, SOCKET_PATH);

    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("connect");
        close(fd);
        return 1;
    }

    printf("Подключено. Введите текст (Ctrl+D для выхода):\n");

    while (fgets(buffer, sizeof(buffer), stdin) != NULL) {
        if (write(fd, buffer, strlen(buffer)) < 0) {
            perror("write");
            break;
        }
    }

    close(fd);
    return 0;
}
