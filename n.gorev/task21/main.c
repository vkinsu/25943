#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

volatile sig_atomic_t count = 0;

void on_int(int sig) {
    signal(SIGINT, on_int);
    write(1, "\a", 1);
    count++;
}

void on_quit(int sig) {
    printf("\nСигнал прозвучал %d раз\n", count);
    exit(0);
}

int main() {
    signal(SIGINT, on_int);
    signal(SIGQUIT, on_quit);
    for (;;)
        pause();
}
