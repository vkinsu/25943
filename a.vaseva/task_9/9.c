#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>

int main(void) {
    pid_t pid;
    int status;

    printf("parent: i'm startingggg (PID: %d)\n", getpid());

    pid = fork();

    if (pid == -1) {
        perror("fork failed");
        return 1;
    }

    if (pid == 0) {
        printf("child: starting cat...\n");
        execlp("cat", "cat", "data.txt", (char *)NULL);
        
        perror("exec failed");
        exit(1);
    } else {
        printf("parent: this text is here BEFORE cat ends\n");

        if (waitpid(pid, &status, 0) == -1) {
            perror("waitpid failed");
            return 1;
        }
        
        printf("parent: finnaky, cat is over, now i'll end too\n");
    }

    return 0;
}
