#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <sys/wait.h>

int main(void)
{
    int fd[2];
    pid_t pid;
    const char *text = "Hello, World! This is a Test String 123";

    /* создаем программный канал */
    if (pipe(fd) == -1) {
        perror("pipe");
        exit(1);
    }

    /* создаем подпроцесс */
    pid = fork();
    if (pid == -1) {
        perror("fork");
        exit(1);
    }

    if (pid == 0) {
        /* код дочернего процесса */
        char buf[256];
        ssize_t n;
        int i;

        /* закрываем ненужный конец канала на запись */
        close(fd[1]);

        /* читаем текст из канала */
        n = read(fd[0], buf, sizeof(buf) - 1);
        if (n == -1) {
            perror("read");
            exit(1);
        }
        buf[n] = '\0';
        close(fd[0]);

        /* переводим все символы в верхний регистр */
        for (i = 0; buf[i] != '\0'; i++)
            buf[i] = toupper((unsigned char)buf[i]);

        /* выводим полученный текст на терминал */
        printf("%s\n", buf);
        exit(0);
    } else {
        /* код родительского процесса */

        /* закрываем ненужный конец канала на чтение */
        close(fd[0]);

        /* выдаем текст в канал */
        if (write(fd[1], text, strlen(text)) == -1) {
            perror("write");
            exit(1);
        }
        close(fd[1]);

        /* ждем завершения дочернего процесса */
        wait(NULL);
    }

    return 0;
}
