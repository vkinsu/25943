#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

int main(int argc, char *argv[]) {
    if (argc < 2) {
        fprintf(stderr, "using: %s <file>\n", argv[0]);
        return 1;
    }

    printf("Parent: Before fork\n");

    pid_t pid = fork();

    if (pid < 0) {
        perror("fork");
        return 1;
    } 
    else if (pid == 0) {
        execlp("sh", "sh", "-c", "while read line; do echo \"$line\"; sleep 0.01; done < \"$1\"", "sh",
	argv[1], (char *)NULL);    
        perror("execlp");
        _exit(1); 
    } 
    else {
        for (int i = 0; i < 5; i++) {
		printf("Parent: I am printing line %d while child is working...\n", i);
		fflush(stdout);
		usleep(100000);
	}

        wait(NULL); 

        printf("Parent: Child has finished. This is the LAST line.\n");
    }

    return 0;
}
