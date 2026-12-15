#ifndef TERMINAL_INPUT_H
#define TERMINAL_INPUT_H

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "socket_io.h"

/* Проверяем, находится ли клиент в фоновой группе терминала. */
static int terminal_in_background(void)
{
    pid_t foreground = tcgetpgrp(STDIN_FILENO);
    return foreground != -1 && foreground != getpgrp();
}

/* Передаём ввод как поток; редактирование остаётся за терминалом. */
static int send_terminal_input(int connection, int client)
{
    unsigned char buffer[4096];

    if (client)
        fprintf(stderr, "[Клиент %d] Вводите текст; Ctrl+D — выход.\n", client);
    while (terminal_in_background()) {
        if (raise(SIGSTOP) != 0) {
            perror("suspend client");
            return EXIT_FAILURE;
        }
    }
    for (;;) {
        ssize_t count = read(STDIN_FILENO, buffer, sizeof(buffer));
        if (count == 0) return EXIT_SUCCESS;
        if (count < 0) {
            if (errno == EINTR) continue;
            perror("read stdin");
            return EXIT_FAILURE;
        }
        if (write_all(connection, buffer, (size_t)count) == -1) {
            perror("write socket");
            return EXIT_FAILURE;
        }
    }
}

#endif
