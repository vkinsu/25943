#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>
#include <errno.h>
#include <signal.h>

int main(int argc, char *argv[]) {
    if (argc < 2) {
        fprintf(stderr, "using: %s <command> [arguments...]\n", argv[0]);
        return 1;
    }
    signal(SIGINT, SIG_IGN);
    pid_t pid = fork();

    if (pid == -1) {
        perror("fork failed");
        return 1;
    }

    if (pid == 0) {
        execvp(argv[1], &argv[1]);
        
        perror("execvp failed");
        exit(127); 
    } else {
        int status;
        
        if (waitpid(pid, &status, 0) == -1) {
            perror("waitpid failed");
            return 1;
        }

        if (WIFEXITED(status)) {
            printf("process finished with: %d\n", WEXITSTATUS(status));
        } else if (WIFSIGNALED(status)) {
            printf("process killed with: %d\n", WTERMSIG(status));
        }
    }

    return 0;
}
