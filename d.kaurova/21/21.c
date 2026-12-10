#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>

volatile sig_atomic_t beep_count = 0;

void handle_sigint(int sig) {
    (void)sig;
    signal(SIGINT, handle_sigint);
    beep_count++;
    printf("\a");
    fflush(stdout);
    printf("Beep! (Total: %d)\n", beep_count);
    fflush(stdout); 
}

void handle_sigquit(int sig) {
    (void)sig;
    printf("\nTotal beeps: %d\n", beep_count);
    exit(0); 
}

int main(void) {
    signal(SIGINT, handle_sigint);
    signal(SIGQUIT, handle_sigquit);

    printf("Program is running. Press Ctrl+C to beep, Ctrl+\\ to quit.\n");

    while (1) {
        pause(); 
    }

    return 0;
}
