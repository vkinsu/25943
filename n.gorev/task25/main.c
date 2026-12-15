#include <ctype.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>

int main() {
    int fd[2];
    char buf[256];
    int n;

    pipe(fd);

    if (fork() == 0) {
        close(fd[1]);
        while ((n = read(fd[0], buf, sizeof(buf))) > 0) {
            for (int i = 0; i < n; i++)
                buf[i] = toupper(buf[i]);
            write(1, buf, n);
        }
        close(fd[0]);
        return 0;
    }

    close(fd[0]);
    char *text = "hello world!! ! !!\n";
    write(fd[1], text, strlen(text));
    close(fd[1]);
    wait(NULL);
    return 0;
}
