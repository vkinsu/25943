#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

int main(int argc, char *argv[]) {
    if (argc < 2) {
        fprintf(stderr, "using: %s <command> [args...]\n", argv[0]);
        return 1;
    }

    pid_t pid = fork();

    if (pid < 0) {
        perror("fork");
        return 1;
    } 
    else if (pid == 0) {
        execvp(argv[1], &argv[1]);
        
        perror("execvp");
        _exit(127); 
    } 
    else {
        int status;
        
        wait(&status);

        if (WIFEXITED(status)) {
            printf("Command exited with status: %d\n", WEXITSTATUS(status));
        } 
        else if (WIFSIGNALED(status)) {
            printf("Command killed by signal: %d\n", WTERMSIG(status));
        }
    }

    return 0;
}
