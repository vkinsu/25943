#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>

static volatile sig_atomic_t beep_count = 0;

// обработчик SIGINT - счётчик
// сам звук издаём в основном цикле, чтобы не делать небезопасных вызовов (printf) в обработчике сигнала
static void on_sigint(int sig) 
{
    (void)sig;
    beep_count++;
}

// обработчик SIGQUIT - выводим сообщение и завершаемся
static void on_sigquit(int sig) 
{
    (void)sig;
    // write() — async-signal-safe, в отличие от printf
    char buf[128];
    int n = snprintf(buf, sizeof(buf),
                     "\r\nПрозвучало сигналов: %d\r\n",
                     (int)beep_count);
    write(STDOUT_FILENO, buf, n);
    _exit(0);
}

int main(void) 
{
    struct sigaction sa_int, sa_quit;

    // SIGINT: обработчик on_sigint, без SA_RESTART,
    // чтобы read() прерывался и цикл сразу реагировал
    sa_int.sa_handler = on_sigint;
    sigemptyset(&sa_int.sa_mask);
    sa_int.sa_flags = 0;   // НЕ SA_RESTART - хотим прерывать read()
    sigaction(SIGINT, &sa_int, NULL);

    // SIGQUIT: обработчик on_sigquit
    sa_quit.sa_handler = on_sigquit;
    sigemptyset(&sa_quit.sa_mask);
    sa_quit.sa_flags = 0;
    sigaction(SIGQUIT, &sa_quit, NULL);

    printf("Пищалка запущена. CTRL-C — писк, CTRL-\\ — выход.\r\n");
    fflush(stdout);

    int last_count = 0;

    while (1) 
    {
        // если пришёл SIGINT - пищим столько раз, сколько накопилось
        if (beep_count != last_count) 
        {
            int diff = beep_count - last_count;
            last_count = beep_count;
            for (int i = 0; i < diff; i++) 
            {
                putchar('\a');
                fflush(stdout);
            }
        }

        // ждём ввода (или прерывания сигналом)
        // read() вернёт -1/EINTR при SIGINT - просто крутимся дальше
        char c;
        ssize_t r = read(STDIN_FILENO, &c, 1);
        if (r == -1) 
        {
            // EINTR - прервано сигналом, продолжаем цикл
            continue;
        }
        if (r == 0) 
        {
            // EOF (например, CTRL-D) - тоже продолжаем бесконечно
            continue;
        }
        // введённый символ игнорируем
    }

    return 0;
}