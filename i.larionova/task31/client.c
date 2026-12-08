#define _POSIX_C_SOURCE 200809L

#include "common.h"

#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#define MAX_LINE_LEN 80
#define IO_BUF_SIZE 4096

static struct termios saved_termios;
static bool terminal_changed = false;
static volatile sig_atomic_t stop_requested = 0;
static volatile sig_atomic_t suspend_requested = 0;

// восстановление исходных параметров терминала при выходе или приостановке
static void restore_terminal(void)
{
    if (terminal_changed) 
    {
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &saved_termios);
        terminal_changed = false;
    }
}

// обработчик сигналов завершения и приостановки процесса
static void handle_signal(int signal_number)
{
    if (signal_number == SIGTSTP) 
    {
        suspend_requested = 1;
    } 
    else 
    {
        stop_requested = signal_number;
    }
}

// ожидание выхода процесса на передний план терминала перед настройкой termios
static int wait_for_foreground(void)
{
    for (;;) 
    {
        pid_t fg = tcgetpgrp(STDIN_FILENO);
        if (fg == -1) 
        {
            perror("tcgetpgrp");
            return -1;
        }
        if (fg == getpgrp()) 
        {
            return 0;
        }
        if (kill(0, SIGTTIN) == -1) 
        {
            perror("kill(SIGTTIN)");
            return -1;
        }
    }
}

// включение неканонического режима без эха
static int enable_raw_mode(void)
{
    struct termios raw_termios = saved_termios;

    raw_termios.c_lflag &= (tcflag_t)~(ICANON | ECHO | ECHONL | ISIG | IEXTEN);
    raw_termios.c_iflag &= (tcflag_t)~(IXON | IXOFF | ISTRIP | INLCR | IGNCR);
    raw_termios.c_iflag |= ICRNL;
    raw_termios.c_cc[VMIN] = 1;
    raw_termios.c_cc[VTIME] = 0;

    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw_termios) == -1) 
    {
        perror("tcsetattr");
        return -1;
    }
    terminal_changed = true;
    return 0;
}

// перерисовка редактируемой строки в терминале
static void refresh_line(const char *buffer, size_t length)
{
    fprintf(stderr, "\r\033[2K%.*s", (int)length, buffer);
    fflush(stderr);
}

// корректная приостановка клиента по ctrl+z с возвратом настроек терминала
static int suspend_client(const char *buffer, size_t length)
{
    restore_terminal();
    suspend_requested = 0;

    if (raise(SIGSTOP) != 0) 
    {
        perror("raise(SIGSTOP)");
        return -1;
    }

    if (wait_for_foreground() == -1) 
    {
        return -1;
    }

    if (enable_raw_mode() == -1) 
    {
        return -1;
    }

    refresh_line(buffer, length);
    return 0;
}

// гарантированная отправка всех байтов буфера в дескриптор
static int send_all(int fd, const char *buffer, size_t length)
{
    size_t sent = 0;

    while (sent < length) 
    {
        ssize_t result = write(fd, buffer + sent, length - sent);

        if (result < 0) 
        {
            if (errno == EINTR) 
            {
                continue;
            }
            return -1;
        }

        if (result == 0) 
        {
            errno = EIO;
            return -1;
        }

        sent += (size_t)result;
    }

    return 0;
}

// чтение одного байта со стандартного ввода с таймаутом
static int read_byte(unsigned char *byte, int timeout_ms)
{
    struct pollfd descriptor;

    descriptor.fd = STDIN_FILENO;
    descriptor.events = POLLIN;

    while (!stop_requested && !suspend_requested) 
    {
        descriptor.revents = 0;
        int result = poll(&descriptor, 1, (timeout_ms < 0) ? 100 : timeout_ms);

        if (result == 0) 
        {
            if (timeout_ms >= 0) 
            {
                return 0;
            }
            continue;
        }

        if (result < 0) 
        {
            if (errno == EINTR) 
            {
                continue;
            }
            return -1;
        }

        ssize_t count = read(STDIN_FILENO, byte, 1);
        if (count == 1) 
        {
            return 1;
        }
        if (count == 0) 
        {
            return 0;
        }
        if (errno != EINTR) 
        {
            return -1;
        }
    }

    return -2;
}

// пропуск управляющих escape-последовательностей при нажатии на стрелки
static void discard_escape_sequence(void)
{
    unsigned char byte;

    if (read_byte(&byte, 50) != 1) 
    {
        return;
    }

    if (byte == '[' || byte == 'O') 
    {
        while (read_byte(&byte, 50) == 1) 
        {
            if (byte >= 0x40 && byte <= 0x7e) 
            {
                break;
            }
        }
    }
}

// подключение к unix-сокету сервера с ожиданием его запуска
static int connect_to_server(const char *socket_path)
{
    struct sockaddr_un address;
    int fd;

    memset(&address, 0, sizeof(address));
    address.sun_family = AF_UNIX;
    strncpy(address.sun_path, socket_path, sizeof(address.sun_path) - 1);

    for (int attempt = 0; attempt < 50; ++attempt) 
    {
        fd = socket(AF_UNIX, SOCK_STREAM, 0);
        if (fd == -1) 
        {
            perror("socket");
            return -1;
        }

        if (connect(fd, (struct sockaddr *)&address, sizeof(address)) == 0)
        {
            return fd;
        }

        int saved_errno = errno;
        close(fd);

        if (saved_errno != ENOENT && saved_errno != ECONNREFUSED) 
        {
            errno = saved_errno;
            perror("connect");
            return -1;
        }

        struct timespec delay = {0, 100000000};
        nanosleep(&delay, NULL);
    }

    fprintf(stderr, "не удалось подключиться к серверу: %s\n", socket_path);
    return -1;
}

// интерактивный ввод с клавиатуры в raw-режиме
static int interactive_input(int socket_fd)
{
    struct sigaction action;
    char input_buffer[MAX_LINE_LEN + 1];
    size_t length = 0;
    unsigned char byte;
    int exit_code = EXIT_SUCCESS;

    if (wait_for_foreground() == -1) 
    {
        return EXIT_FAILURE;
    }

    if (tcgetattr(STDIN_FILENO, &saved_termios) == -1) 
    {
        perror("tcgetattr");
        return EXIT_FAILURE;
    }

    if (atexit(restore_terminal) != 0) 
    {
        return EXIT_FAILURE;
    }

    memset(&action, 0, sizeof(action));
    action.sa_handler = handle_signal;
    sigemptyset(&action.sa_mask);

    sigaction(SIGINT, &action, NULL);
    sigaction(SIGQUIT, &action, NULL);
    sigaction(SIGTERM, &action, NULL);
    sigaction(SIGHUP, &action, NULL);
    sigaction(SIGTSTP, &action, NULL);

    if (enable_raw_mode() == -1) 
    {
        return EXIT_FAILURE;
    }

    fprintf(stderr,
            "вводите текст и нажимайте enter для отправки\n"
            "backspace — удалить символ, ctrl+z — свернуть, ctrl+d — завершить работу\n");
    fflush(stderr);

    while (!stop_requested) 
    {
        if (suspend_requested) 
        {
            if (suspend_client(input_buffer, length) == -1) 
            {
                exit_code = EXIT_FAILURE;
                break;
            }
            continue;
        }

        int result = read_byte(&byte, -1);
        if (result == -2)
        {
            continue;
        }

        if (result <= 0)
        {
            if (result < 0 && !stop_requested)
            {
                perror("read");
                exit_code = EXIT_FAILURE;
            }
            break;
        }

        if (byte == 26)
        {
            // запрос на приостановку по ctrl+z
            suspend_requested = 1;
        }
        else if (byte == 3 || byte == 28)
        {
            // завершение по ctrl+c или ctrl+backslash
            stop_requested = (byte == 3) ? SIGINT : SIGQUIT;
            break;
        }
        else if (byte == 4)
        {
            // завершение по ctrl+d
            break;
        }
        else if (byte == 27)
        {
            // пропуск спецсимволов при нажатии на стрелки
            discard_escape_sequence();
        }
        else if (byte == 8 || byte == 127 || byte == saved_termios.c_cc[VERASE])
        {
            if (length > 0)
            {
                --length;
            }
            refresh_line(input_buffer, length);
        }
        else if (byte == '\n' || byte == '\r')
        {
            fputc('\n', stderr);
            input_buffer[length++] = '\n';

            if (send_all(socket_fd, input_buffer, length) == -1)
            {
                perror("send");
                exit_code = EXIT_FAILURE;
                break;
            }

            length = 0;
        }
        else if (byte >= 32 && byte <= 126)
        {
            if (length < MAX_LINE_LEN)
            {
                input_buffer[length++] = (char)byte;
                refresh_line(input_buffer, length);
            }
            else
            {
                fputc('\a', stderr);
            }
        }

        fflush(stderr);
    }

    restore_terminal();
    fputc('\n', stderr);

    return stop_requested ? EXIT_FAILURE : exit_code;
}

// потоковая пересылка данных из pipe или файла в сокет
static int stream_input(int socket_fd)
{
    char buffer[IO_BUF_SIZE];

    for (;;)
    {
        ssize_t bytes_read = read(STDIN_FILENO, buffer, sizeof(buffer));

        if (bytes_read < 0)
        {
            if (errno == EINTR)
            {
                continue;
            }
            perror("read");
            return EXIT_FAILURE;
        }

        if (bytes_read == 0)
        {
            return EXIT_SUCCESS;
        }

        if (send_all(socket_fd, buffer, (size_t)bytes_read) == -1)
        {
            perror("write");
            return EXIT_FAILURE;
        }
    }
}

int main(int argc, char *argv[])
{
    char default_path[sizeof(((struct sockaddr_un *)0)->sun_path)];
    const char *socket_path;
    int socket_fd;
    int result;

    if (argc > 2)
    {
        fprintf(stderr, "использование: %s [путь_к_сокету]\n", argv[0]);
        return EXIT_FAILURE;
    }

    signal(SIGPIPE, SIG_IGN);

    if (argc == 2)
    {
        socket_path = argv[1];
    }
    else
    {
        if (get_socket_path(default_path, sizeof(default_path)) == -1)
        {
            return EXIT_FAILURE;
        }
        socket_path = default_path;
    }

    socket_fd = connect_to_server(socket_path);
    if (socket_fd == -1)
    {
        return EXIT_FAILURE;
    }

    fprintf(stderr, "PID клиента: %ld\n", (long)getpid());
    
    if (isatty(STDIN_FILENO))
    {
        fprintf(stderr, "подключено к серверу\n");
        result = interactive_input(socket_fd);
    }
    else
    {
        result = stream_input(socket_fd);
    }

    close(socket_fd);
    return result;
}