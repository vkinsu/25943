#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

int main(int argc, char *argv[]) {
    if (argc < 2) {
        fprintf(stderr, "Использование: %s <команда> [аргументы...]\n", argv[0]);
        exit(EXIT_FAILURE);
    }

    pid_t pid = fork();

    if (pid < 0) {
        perror("Ошибка fork");
        exit(EXIT_FAILURE);
    }
    else if (pid == 0) {
        // --- Ребёнок ---
        // argv[1] — команда, &argv[1] — массив: [команда, арг1, арг2, ..., NULL]
        // execvp сам ищет команду в PATH и передаёт ей все аргументы
        execvp(argv[1], &argv[1]);

        // Сюда попадём только если execvp не смог запустить команду
        perror("Ошибка execvp");
        exit(EXIT_FAILURE);
    }
    else {
        // --- Родитель ---
        int status;
        pid_t wpid = waitpid(pid, &status, 0);

        if (wpid == -1) {
            perror("Ошибка waitpid");
            exit(EXIT_FAILURE);
        }

        if (WIFEXITED(status)) {
            printf("Команда завершилась с кодом: %d\n", WEXITSTATUS(status));
        } else if (WIFSIGNALED(status)) {
            // На всякий случай: команду убили сигналом (например, Ctrl+C или kill)
            printf("Команда убита сигналом: %d\n", WTERMSIG(status));
        }
    }

    return EXIT_SUCCESS;
}