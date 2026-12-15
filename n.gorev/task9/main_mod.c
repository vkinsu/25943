#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

int main(int argc, char *argv[])
{
    pid_t pid;

    if (argc < 2) {
        fprintf(stderr, "Использование: %s файл\n", argv[0]);
        return 1;
    }

    pid = fork();
    if (pid == -1) {
        perror("fork");
        return 1;
    }

    if (pid == 0) {
        execlp("cat", "cat", argv[1], (char *)NULL);
        perror("execlp");
        _exit(1);
    }

    printf("Родитель: какой-то текст\n");

    if (wait(NULL) == -1) {
        perror("wait");
        return 1;
    }

    printf("Родитель: потомок завершился\n");

    return 0;
}
