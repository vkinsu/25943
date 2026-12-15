#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <termios.h>
#include <unistd.h>

/* путь к файлу сокета, тот же, что и у сервера */
#define SOCK_PATH "/tmp/task30_socket"

/* отправляет буфер в сокет целиком */
static int send_all(int fd, const char *p, size_t len)
{
    ssize_t n;

    while (len > 0) {
        n = write(fd, p, len);
        if (n <= 0) {
            perror("write");
            return -1;
        }
        p += n;
        len -= (size_t)n;
    }

    return 0;
}

/*
   переключаем терминал в неканонический режим без эха,
   чтобы символы приходили сразу, а эхо рисовали сами
   возвращаем 0, если ввод действительно с терминала
*/
static int tty_set_raw(struct termios *old)
{
    struct termios raw;

    if (!isatty(STDIN_FILENO))
        return -1;
    if (tcgetattr(STDIN_FILENO, old) == -1)
        return -1;

    raw = *old;
    raw.c_lflag &= ~(ICANON | ECHO);
    raw.c_iflag &= ~(ICRNL | IXON);
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;

    if (tcsetattr(STDIN_FILENO, TCSANOW, &raw) == -1)
        return -1;

    return 0;
}

static void tty_restore(const struct termios *old)
{
    tcsetattr(STDIN_FILENO, TCSANOW, old);
}

/* читает один байт, 1 - прочитали, 0 - конец ввода */
static int read_byte(unsigned char *c)
{
    ssize_t n;

    n = read(STDIN_FILENO, c, 1);
    if (n == 0)
        return 0;
    if (n < 0)
        return 0;

    return 1;
}

/*
   дочитывает управляющую последовательность после esc
   стрелки приходят как esc [ a/b/c/d, прочие клавиши - esc [ ... финальный байт
   или esc o x - всё это просто выбрасываем
   возвращает -1 при конце ввода
*/
static int skip_escape(void)
{
    unsigned char a, p;

    if (!read_byte(&a))
        return -1;

    if (a == '[' || a == 'O') {
        while (read_byte(&p)) {
            /* финальный байт последовательности завершает её */
            if (p >= 0x40 && p <= 0x7e)
                break;
        }
    }

    return 0;
}

int main(void)
{
    int fd;
    struct sockaddr_un addr;
    struct termios old_tty;
    int tty;
    char line[512];
    size_t len = 0;
    unsigned char c;

    /* создаем сокет того же типа, что и у сервера */
    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd == -1) {
        perror("socket");
        return 1;
    }

    /* заполняем адрес сокета сервера */
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCK_PATH, sizeof(addr.sun_path) - 1);

    /* устанавливаем соединение с сервером */
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        perror("connect");
        close(fd);
        return 1;
    }

    printf("вводите текст и жмите enter - строка сразу уходит на сервер\n");
    printf("ctrl+d - конец ввода\n");
    fflush(stdout);

    tty = (tty_set_raw(&old_tty) == 0);

    while (read_byte(&c)) {
        /* esc - начало последовательности стрелок, не отправляем */
        if (c == 0x1b) {
            if (skip_escape() == -1)
                break;
            continue;
        }

        /* ctrl+d - конец ввода */
        if (c == 4)
            break;

        /* backspace - стираем последний символ */
        if (c == 127 || c == 8) {
            if (len > 0) {
                len--;
                if (tty) {
                    printf("\b \b");
                    fflush(stdout);
                }
            }
            continue;
        }

        /*
           enter - сразу отправляем накопленную строку
           в сыром режиме enter приходит как \r,
           а из конвейера может прийти как \n, поэтому обрабатываем оба
        */
        if (c == '\r' || c == '\n') {
            if (tty) {
                printf("\r\n");
                fflush(stdout);
            }

            if (len == 0)
                continue;

            line[len++] = '\n';
            if (send_all(fd, line, len) == -1) {
                if (tty)
                    tty_restore(&old_tty);
                close(fd);
                return 1;
            }
            len = 0;
            continue;
        }

        /* обычный символ кладем в буфер и показываем на экране */
        if (len < sizeof(line) - 1) {
            line[len++] = (char)c;
            if (tty) {
                fputc(c, stdout);
                fflush(stdout);
            }
        }
    }

    /* если ввод закончился без enter, остаток строки все равно отправляем */
    if (len > 0) {
        line[len++] = '\n';
        send_all(fd, line, len);
    }

    if (tty) {
        tty_restore(&old_tty);
        printf("\n");
        fflush(stdout);
    }

    /* закрываем соединение, после чего сервер тоже завершается */
    close(fd);

    return 0;
}
