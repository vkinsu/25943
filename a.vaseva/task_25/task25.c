#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <ctype.h>
#include <string.h>
#include <sys/wait.h>

int main() {
    int fd[2];
    pid_t pid;

    if (pipe(fd) == -1) {
        perror("pipe");
        exit(1);
    }

    pid = fork();

    if (pid == -1) {
        perror("fork");
        exit(1);
    }

    if (pid > 0) {
        close(fd[0]);
        
        char *text = "marry xmas, i guess.\n";
        write(fd[1], text, strlen(text));
        
        close(fd[1]);
        
        wait(NULL);
    } else {
        close(fd[1]);
        
        char buf[128];
        ssize_t n;
        
        while ((n = read(fd[0], buf, sizeof(buf) - 1)) > 0) {
            for (ssize_t i = 0; i < n; i++) {
                buf[i] = toupper((unsigned char)buf[i]);
            }
            buf[n] = '\0';
            printf("%s", buf);
        }
        
        close(fd[0]);
        exit(0);
    }

    return 0;
}
