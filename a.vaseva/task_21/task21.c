#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>

volatile sig_atomic_t beep_count = 0;

void handle_sigint(int sig) {
    (void)sig;
    write(STDOUT_FILENO, "\a", 1);
    beep_count++;
}

void handle_sigquit(int sig) {
    (void)sig;
    char msg[128];
    int len = snprintf(msg, sizeof(msg), "\nTotal beeps: %d.\n", beep_count);
    write(STDOUT_FILENO, msg, len);
    exit(0);
}

int main(void) {
    struct sigaction sa_int, sa_quit;

    sa_int.sa_handler = handle_sigint;
    sigemptyset(&sa_int.sa_mask);
    sa_int.sa_flags = 0; 
    sigaction(SIGINT, &sa_int, NULL);

    sa_quit.sa_handler = handle_sigquit;
    sigemptyset(&sa_quit.sa_mask);
    sa_quit.sa_flags = 0;
    sigaction(SIGQUIT, &sa_quit, NULL);

    printf("Program started.\n");
    printf("Press Ctrl+C to beep.\n");
    printf("Press Ctrl+\\ to exit.\n");
    fflush(stdout);

    while (1) {
        pause(); 
    }

    return 0;
}
