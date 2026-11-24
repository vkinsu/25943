#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

/* счётчик звуковых сигналов */
static volatile sig_atomic_t beep_count = 0;

/* обработчик SIGINT: издаёт звуковой сигнал и увеличивает счётчик */
static void sigint_handler(int signo)
{
    (void)signo;
    beep_count++;
    write(STDOUT_FILENO, "\a", 1);
}

/* обработчик SIGQUIT: выводит количество сигналов и завершает программу */
static void sigquit_handler(int signo)
{
    char buf[64];
    int len;

    (void)signo;
    len = snprintf(buf, sizeof(buf),
                   "\nзвуковой сигнал прозвучал %d раз(а)\n", (int)beep_count);
    if (len > 0)
        write(STDOUT_FILENO, buf, (size_t)len);
    _exit(0);
}

int main(void)
{
    struct sigaction sa_int, sa_quit;

    /* настраиваем обработчик для SIGINT */
    sa_int.sa_handler = sigint_handler;
    sigemptyset(&sa_int.sa_mask);
    sa_int.sa_flags = SA_RESTART;
    if (sigaction(SIGINT, &sa_int, NULL) == -1) {
        perror("sigaction(SIGINT)");
        return 1;
    }

    /* настраиваем обработчик для SIGQUIT */
    sa_quit.sa_handler = sigquit_handler;
    sigemptyset(&sa_quit.sa_mask);
    sa_quit.sa_flags = 0;
    if (sigaction(SIGQUIT, &sa_quit, NULL) == -1) {
        perror("sigaction(SIGQUIT)");
        return 1;
    }

    printf("нажимайте CTRL-C для звукового сигнала, CTRL-\\ для завершения\n");
    fflush(stdout);

    /* бесконечный цикл: программа просто ждёт сигналов */
    for (;;)
        pause();

    return 0;
}
