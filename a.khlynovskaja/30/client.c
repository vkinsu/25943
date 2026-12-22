#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <termios.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>

#define SOCKET_PATH "./socket30"
#define MAXTEXT 1024

static struct termios saved;

static void restore_term(void)
{
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &saved);
}

/* Поглотить escape-последовательность (стрелки, Home/End, F1-F12),
   чтобы её байты не попали в текст и на экран */
static void drain_escape(void)
{
    struct termios t;
    unsigned char b;

    tcgetattr(STDIN_FILENO, &t);
    t.c_cc[VMIN] = 0;
    t.c_cc[VTIME] = 1;              /* до 0.1 с на хвост последовательности */
    tcsetattr(STDIN_FILENO, TCSANOW, &t);

    if (read(STDIN_FILENO, &b, 1) == 1) {
        if (b == '[') {             /* CSI: читаем до финального байта */
            while (read(STDIN_FILENO, &b, 1) == 1) {
                if (b >= 0x40 && b <= 0x7E)
                    break;
            }
        } else if (b == 'O') {      /* SS3: ещё один байт */
            (void)read(STDIN_FILENO, &b, 1);
        }
    }

    t.c_cc[VMIN] = 1;
    t.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSANOW, &t);
}

/* Посимвольный ввод строки без эха со стороны терминала.
   Возвращает длину введённого текста. */
static size_t read_text(char *buf, size_t cap)
{
    struct termios raw;
    size_t n = 0;
    char c;

    tcgetattr(STDIN_FILENO, &saved);
    atexit(restore_term);

    raw = saved;
    raw.c_lflag &= ~(ICANON | ECHO);    /* эхо и редактирование делаем сами */
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);

    printf("Введите текст: ");
    fflush(stdout);

    while (read(STDIN_FILENO, &c, 1) == 1) {
        if (c == '\r' || c == '\n') {   /* Enter — конец ввода */
            write(STDOUT_FILENO, "\n", 1);
            break;
        }
        if (c == 0x1B) {                /* ESC — поглотить последовательность */
            drain_escape();             /* стрелки: ничего не выводим */
            continue;
        }
        if (c == 0x7F || c == 0x08) {   /* Backspace */
            if (n > 0) {
                n--;
                write(STDOUT_FILENO, "\b \b", 3);
            }
            continue;
        }
        if (c >= 0x20 && c != 0x7F) {   /* печатный символ */
            if (n + 1 < cap) {
                buf[n++] = c;
                write(STDOUT_FILENO, &c, 1);
            }
        }
        /* остальные управляющие символы просто игнорируются */
    }

    buf[n] = '\0';
    restore_term();
    return n;
}

int main(void)
{
    int sock_fd;
    struct sockaddr_un addr;
    char text[MAXTEXT];

    read_text(text, sizeof(text));

    sock_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (sock_fd == -1) {
        perror("socket");
        exit(EXIT_FAILURE);
    }

    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCKET_PATH, sizeof(addr.sun_path) - 1);

    if (connect(sock_fd, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        perror("connect (сервер запущен?)");
        exit(EXIT_FAILURE);
    }

    write(sock_fd, text, strlen(text));
    write(sock_fd, "\n", 1);            /* перевод строки для аккуратного вывода */

    close(sock_fd);                     /* разрыв соединения -> EOF у сервера */
    printf("Клиент: текст отправлен, завершение.\n");
    return EXIT_SUCCESS;
}