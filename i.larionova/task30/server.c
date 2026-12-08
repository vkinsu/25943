#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#define SOCKET_PATH "/tmp/task30_larionova_socket"
#define BUFFER_SIZE 4096

// запись всех байтов буфера в сокет
static int send_all(int fd, const char *buffer, size_t length)
{
    size_t sent = 0;

    while (sent < length) 
    {
        ssize_t result = write(fd, buffer + sent, length - sent);

        if (result < 0) 
        {
            if (errno == EINTR) 
            {
                continue;
            }
            return -1;
        }

        if (result == 0) 
        {
            errno = EIO;
            return -1;
        }

        sent += (size_t)result;
    }

    return 0;
}

int main(void)
{
    int server_fd;
    int client_fd;
    struct sockaddr_un address;
    char buffer[BUFFER_SIZE];

    // предотвращение завершения процесса при записи в закрытый сокет
    signal(SIGPIPE, SIG_IGN);

    server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (server_fd == -1) 
    {
        perror("socket");
        return EXIT_FAILURE;
    }

    memset(&address, 0, sizeof(address));
    address.sun_family = AF_UNIX;
    strncpy(address.sun_path, SOCKET_PATH, sizeof(address.sun_path) - 1);

    // удаление файла сокета, оставшегося после предыдущего запуска
    unlink(SOCKET_PATH);

    if (bind(server_fd, (struct sockaddr *)&address, sizeof(address)) == -1) 
    {
        perror("bind");
        close(server_fd);
        return EXIT_FAILURE;
    }

    if (listen(server_fd, 1) == -1) 
    {
        perror("listen");
        close(server_fd);
        unlink(SOCKET_PATH);
        return EXIT_FAILURE;
    }

    printf("сервер запущен (PID: %ld) на %s, ожидание клиента...\n", (long)getpid(), SOCKET_PATH);
    fflush(stdout);

    // ожидание подключения клиента
    do
    {
        client_fd = accept(server_fd, NULL, NULL);
    } while (client_fd == -1 && errno == EINTR);

    if (client_fd == -1) 
    {
        perror("accept");
        close(server_fd);
        unlink(SOCKET_PATH);
        return EXIT_FAILURE;
    }

    printf("клиент подключился (fd=%d)\n", client_fd);
    fflush(stdout);

    // получение текста, перевод в верхний регистр и вывод
    for (;;) 
    {
        ssize_t bytes_read = read(client_fd, buffer, sizeof(buffer));

        if (bytes_read < 0) 
        {
            if (errno == EINTR) 
            {
                continue;
            }
            perror("read");
            close(client_fd);
            close(server_fd);
            unlink(SOCKET_PATH);
            return EXIT_FAILURE;
        }

        if (bytes_read == 0) 
        {
            break;
        }

        for (ssize_t i = 0; i < bytes_read; ++i) 
        {
            buffer[i] = (char)toupper((unsigned char)buffer[i]);
        }

        if (send_all(STDOUT_FILENO, buffer, (size_t)bytes_read) == -1) 
        {
            perror("write");
            close(client_fd);
            close(server_fd);
            unlink(SOCKET_PATH);
            return EXIT_FAILURE;
        }
    }

    printf("\nклиент отключился, сервер завершает работу\n");

    close(client_fd);
    close(server_fd);
    unlink(SOCKET_PATH);

    return EXIT_SUCCESS;
}
