#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

int main(int argc, char *argv[]) {
    // Проверяем, передан ли файл для чтения через аргументы командной строки
    if (argc < 2) {
        fprintf(stderr, "Использование: %s <имя_файла>\n", argv[0]);
        exit(EXIT_FAILURE);
    }

    const char *filename = argv[1];

    printf("[Родитель] Начинаем работу. Создаем дочерний процесс...\n");

    // Создаем новый процесс
    pid_t pid = fork();

    if (pid < 0) {
        // Ошибка при вызове fork()
        perror("Ошибка fork");
        exit(EXIT_FAILURE);
    } 
    else if (pid == 0) {
        // --- Код дочернего процесса ---
        printf("[Порожденный процесс] Запускаем cat для файла: %s\n\n", filename);
        
        // Заменяем образ процесса на утилиту cat
        // execlp ищет 'cat' в переменной окружения PATH
        execlp("cat", "cat", filename, (char *)NULL);

        // Код ниже выполнится только в случае ошибки вызова execlp
        perror("Ошибка execlp");
        exit(EXIT_FAILURE);
    } 
    else {
        // --- Код родительского процесса ---
        printf("[Родитель] Дочерний процесс создан с PID: %d\n", pid);
        printf("[Родитель] Ожидаем завершения дочернего процесса...\n");

        int status;
        // Ожидаем завершения конкретного дочернего процесса с помощью waitpid(2)
        // (также можно использовать wait(&status))
        pid_t wpid = waitpid(pid, &status, 0);

        if (wpid == -1) {
            perror("Ошибка waitpid");
            exit(EXIT_FAILURE);
        }

        // Проверяем статус завершения
        if (WIFEXITED(status)) {
            printf("\n[Родитель] Дочерний процесс завершился с кодом: %d\n", WEXITSTATUS(status));
        }

        // Последняя строка родителя — выводится строго ПОСЛЕ завершения дочернего процесса
        printf("[Родитель] Финальная строка: дочерний процесс завершен, родитель завершает работу.\n");
    }

    return EXIT_SUCCESS;
}