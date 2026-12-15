
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

/* файл-адрес, куда сервер пишет путь к своему сокету */
#define ADDRFILE "/tmp/task32.addr"

/* максимальная длина вводимой строки */
#define LINE_SIZE 512

/* размер куска при отправке файла */
#define CHUNK_SIZE 4096

/* исходные настройки терминала, чтобы вернуть их при выходе */
static struct termios saved_tty;
static int tty_saved = 0;

/* включен ли сейчас режим без эха */
static int raw_on = 0;

static void restore_tty(void)
{
    if (tty_saved && raw_on)
    {
        tcsetattr(STDIN_FILENO, TCSANOW, &saved_tty);
        raw_on = 0;
    }
}

/* при выходе по сигналу обязательно вернем терминал как был */
static void on_exit_signal(int sig)
{
    (void)sig;
    restore_tty();
    _exit(0);
}

/* отправляет буфер в сокет целиком */
static int send_all(int fd, const char *p, size_t len)
{
    ssize_t n;

    while (len > 0)
    {
        n = write(fd, p, len);
        if (n <= 0)
        {
            perror("write");
            return -1;
        }
        p += n;
        len -= (size_t)n;
    }

    return 0;
}

/* клиент сейчас на переднем плане? вне терминала считаем что да */
static int is_foreground(void)
{
    pid_t fg;

    if (!isatty(STDIN_FILENO))
        return 1;

    fg = tcgetpgrp(STDIN_FILENO);
    return (fg != -1 && fg == getpgrp());
}

/*
   включить или выключить построчный режим без эха
   в фоне режим выключаем, чтобы терминал остался нормальным для шелла
*/
static void sync_tty(void)
{
    struct termios raw;

    if (!isatty(STDIN_FILENO))
        return;

    if (is_foreground())
    {
        if (!tty_saved)
        {
            if (tcgetattr(STDIN_FILENO, &saved_tty) == -1)
                return;
            tty_saved = 1;
        }
        if (!raw_on)
        {
            raw = saved_tty;
            /* отключаем построчную обработку и эхо, эхо рисуем сами */
            raw.c_lflag &= ~(ICANON | ECHO);
            /* enter приходит как \r, и не мешаем потоку ввода */
            raw.c_iflag &= ~(ICRNL | IXON);
            raw.c_cc[VMIN] = 1;
            raw.c_cc[VTIME] = 0;
            if (tcsetattr(STDIN_FILENO, TCSANOW, &raw) == 0)
                raw_on = 1;
        }
    }
    else
    {
        restore_tty();
    }
}

/* читает один байт, 1 - прочитали, 0 - конец ввода */
static int read_byte(unsigned char *c)
{
    ssize_t n;

    n = read(STDIN_FILENO, c, 1);
    if (n <= 0)
        return 0;

    return 1;
}

/*
   пропускает escape-последовательность терминала, начатую с esc
   стрелки приходят как esc [ a/b/c/d, прочие клавиши тоже esc [ ... финал
   всё это выбрасываем и на сервер не отправляем
   возвращает -1, если ввод уже закончился
*/
static int skip_escape(void)
{
    unsigned char c;

    if (!read_byte(&c))
        return -1;

    if (c == '[' || c == 'O')
    {
        while (read_byte(&c))
        {
            /* финальный байт последовательности завершает её */
            if (c >= 0x40 && c <= 0x7e)
                break;
        }
    }

    return 0;
}

int main(int argc, char *argv[])
{
    int fd;
    struct sockaddr_un addr;
    char line[LINE_SIZE];
    size_t len = 0;
    unsigned char c;
    FILE *af;
    char sock_path[sizeof(addr.sun_path)];
    struct sigaction sa;

    /* терминал вернем при любом завершении */
    atexit(restore_tty);

    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_exit_signal;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    /* читаем путь к сокету сервера из файла-адреса */
    af = fopen(ADDRFILE, "r");
    if (af == NULL)
    {
        perror(ADDRFILE);
        return 1;
    }
    if (fgets(sock_path, sizeof(sock_path), af) == NULL)
    {
        fprintf(stderr, "не могу прочитать адрес из %s\n", ADDRFILE);
        fclose(af);
        return 1;
    }
    fclose(af);
    sock_path[strcspn(sock_path, "\n")] = '\0';

    /* создаем сокет того же типа, что и у сервера */
    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd == -1)
    {
        perror("socket");
        return 1;
    }

    /* заполняем адрес сокета сервера */
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, sock_path, sizeof(addr.sun_path) - 1);

    /* устанавливаем соединение с сервером */
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) == -1)
    {
        perror("connect");
        close(fd);
        return 1;
    }

    /*
       режим отправки файла: client -f <путь к файлу> <метка клиента> [секунды]
       читаем файл кусками и шлем серверу. Метка помогает понять,
       какой вывод принадлежит какому клиенту.
       Если задан третий аргумент (секунды), файл шлется по кругу,
       пока не истечет заданное время - так вывод разных клиентов
       реально перемешивается в выдаче сервера.
    */
    if (argc > 2 && strcmp(argv[1], "-f") == 0)
    {
        const char *path = argv[2];
        const char *tag = (argc > 3) ? argv[3] : "client";
        long send_sec = (argc > 4) ? atol(argv[4]) : 0;
        FILE *in;
        char chunk[CHUNK_SIZE];
        size_t got;
        unsigned long total = 0;
        time_t start = time(NULL);

        in = fopen(path, "rb");
        if (in == NULL)
        {
            perror(path);
            close(fd);
            return 1;
        }

        fprintf(stderr, "[%s] отправляю файл %s", tag, path);
        if (send_sec > 0)
            fprintf(stderr, " в течение %ld с", send_sec);
        fprintf(stderr, "\n");

        fprintf(stdout, "=== START %s ===\n", tag);
        fflush(stdout);

        /* если задано время - повторяем файл по кругу, пока оно не выйдет */
        do
        {
            /* каждый проход начинаем с начала файла */
            rewind(in);

            while ((got = fread(chunk, 1, sizeof(chunk), in)) > 0)
            {
                if (send_all(fd, chunk, got) == -1)
                {
                    fclose(in);
                    close(fd);
                    return 1;
                }
                total += (unsigned long)got;
            }

            /* без ограничения по времени - только один проход */
            if (send_sec <= 0)
                break;
        } while ((long)(time(NULL) - start) < send_sec);

        fclose(in);

        fprintf(stdout, "=== DONE %s ===\n", tag);
        fflush(stdout);

        /* закрываем соединение: сервер получит eof и освободит слот */
        close(fd);
        fprintf(stderr, "[%s] отправлено %lu байт\n", tag, total);
        return 0;
    }

    /*
       если текст передан аргументами, отправляем его одной строкой
       так demo-режим в run.sh работает без интерактивного ввода
    */
    if (argc > 1)
    {
        int i;

        for (i = 1; i < argc; i++)
        {
            if (send_all(fd, argv[i], strlen(argv[i])) == -1)
            {
                close(fd);
                return 1;
            }
            /* пробел только между аргументами, не после последнего */
            if (i + 1 < argc && send_all(fd, " ", 1) == -1)
            {
                close(fd);
                return 1;
            }
        }
        if (send_all(fd, "\n", 1) == -1)
        {
            close(fd);
            return 1;
        }
        close(fd);
        return 0;
    }

    fprintf(stderr, "вводите текст, enter - отправить строку, ctrl+d - выход\n");

    while (1)
    {
        ssize_t n;
        unsigned char ch;

        /* включаем или выключаем построчный режим в зависимости от плана */
        sync_tty();

        /*
           если клиент в фоне, ввод не читаем
           иначе шелл остановит нас сигналом sigttin
           просто ждем, пока нас вернут на передний план
        */
        if (!is_foreground())
        {
            n = read(fd, &ch, 1);
            if (n == 0)
                break;
            if (n < 0 && errno != EINTR && errno != EAGAIN)
                break;
            continue;
        }

        if (!read_byte(&c))
            break;

        /* esc - начало последовательности стрелок, отбрасываем её */
        if (c == 0x1b)
        {
            if (skip_escape() == -1)
                break;
            continue;
        }

        /* ctrl+d - конец ввода */
        if (c == 4)
            break;

        /* backspace - стираем последний символ на экране и в строке */
        if (c == 127 || c == 8)
        {
            if (len > 0)
            {
                len--;
                if (raw_on)
                {
                    printf("\b \b");
                    fflush(stdout);
                }
            }
            continue;
        }

        /* enter - сразу отправляем накопленную строку на сервер */
        if (c == '\r' || c == '\n')
        {
            if (raw_on)
            {
                printf("\r\n");
                fflush(stdout);
            }
            if (len == 0)
                continue;

            line[len++] = '\n';
            if (send_all(fd, line, len) == -1)
            {
                close(fd);
                return 1;
            }
            len = 0;
            continue;
        }

        /* прочие управляющие символы не отправляем */
        if (c < 0x20)
            continue;

        /* обычный символ копим в строке и показываем на экране */
        if (len < sizeof(line) - 1)
        {
            line[len++] = (char)c;
            if (raw_on)
            {
                fputc(c, stdout);
                fflush(stdout);
            }
        }
    }

    /* если ввод закончился без enter, остаток строки все равно отправляем */
    if (len > 0)
    {
        line[len++] = '\n';
        send_all(fd, line, len);
    }

    restore_tty();
    if (isatty(STDOUT_FILENO))
        printf("\n");

    /* закрываем соединение, сервер освобождает слот */
    close(fd);

    return 0;
}
