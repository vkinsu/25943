#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <ctype.h>
#include <string.h>

int main(void) {
    int fd[2];
    pid_t pid;
    char text[256];
    printf("Enter text: ");
    fgets(text, sizeof(text), stdin);

    if (pipe(fd) == -1) {
        perror("pipe");
        return 1;
    }

    pid = fork();

    if (pid < 0) {
        perror("fork");
        return 1;
    } 
    else if (pid == 0) {
        close(fd[1]);

        char c;
        int bytes_read;
        
        while ((bytes_read = read(fd[0], &c, 1)) > 0) {
            putchar(toupper((unsigned char)c));
            fflush(stdout); 
        }
        
        close(fd[0]);
        _exit(0);
    } 
    else {
        close(fd[0]);

        write(fd[1], text, strlen(text));
        
        close(fd[1]);

        wait(NULL);
    }

    return 0;
}
