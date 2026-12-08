#define _POSIX_C_SOURCE 200809L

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

#define SOCKET_PATH "/tmp/task30_larionova_socket"
#define MAX_LINE_LEN 80

static struct termios saved_termios;
static bool terminal_changed = false;
static volatile sig_atomic_t stop_requested = 0;

// восстановление исходных параметров терминала
static void restore_terminal(void)
{
    if (terminal_changed) 
    {
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &saved_termios);
        terminal_changed = false;
    }
}

// обработчик сигналов завершения
static void handle_signal(int signal_number)
{
    stop_requested = signal_number;
}

// отправка всех байтов строки серверу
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

// чтение одного байта с возможностью ожидания ограниченное время
static int read_byte(unsigned char *byte, int timeout_ms)
{
    struct pollfd descriptor;

    descriptor.fd = STDIN_FILENO;
    descriptor.events = POLLIN;

    for (;;) 
    {
        descriptor.revents = 0;
        int result = poll(&descriptor, 1, timeout_ms);

        if (result == 0) 
        {
            return 0;
        }

        if (result < 0) 
        {
            if (errno == EINTR) 
            {
                if (stop_requested) 
                {
                    return -1;
                }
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
}

// пропуск управляющей escape-последовательности, например нажатия стрелки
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

// перерисовка редактируемой строки
static void refresh_line(const char *buffer, size_t length)
{
    fprintf(stderr, "\r\033[2K%.*s", (int)length, buffer);
    fflush(stderr);
}

// подключение к серверу с повторными попытками на случай его запуска одновременно с клиентом
static int connect_to_server(void)
{
    struct sockaddr_un address;
    int fd;

    memset(&address, 0, sizeof(address));
    address.sun_family = AF_UNIX;
    strncpy(address.sun_path, SOCKET_PATH, sizeof(address.sun_path) - 1);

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

    fprintf(stderr, "не удалось подключиться к серверу\n");
    return -1;
}

// интерактивный ввод с редактированием строки и передачей по нажатию enter
static int interactive_input(int socket_fd)
{
    struct termios raw_termios;
    struct sigaction action;
    char input_buffer[MAX_LINE_LEN + 1];
    size_t length = 0;
    unsigned char byte;
    int exit_code = EXIT_SUCCESS;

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
    sigaction(SIGTERM, &action, NULL);
    sigaction(SIGHUP, &action, NULL);

    raw_termios = saved_termios;
    raw_termios.c_lflag &= (tcflag_t)~(ICANON | ECHO | ISIG | IEXTEN);
    raw_termios.c_iflag &= (tcflag_t)~(IXON | IXOFF | ISTRIP | INLCR | IGNCR);
    raw_termios.c_iflag |= ICRNL;
    raw_termios.c_cc[VMIN] = 1;
    raw_termios.c_cc[VTIME] = 0;

    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw_termios) == -1) 
    {
        perror("tcsetattr");
        return EXIT_FAILURE;
    }
    terminal_changed = true;

    fprintf(stderr,
            "вводите текст и нажимайте enter для отправки\n"
            "backspace — удалить символ, ctrl+d — завершить работу\n");
    fflush(stderr);

    while (!stop_requested) 
    {
        int result = read_byte(&byte, -1);

        if (result <= 0) 
        {
            if (result < 0 && !stop_requested) 
            {
                perror("read");
                exit_code = EXIT_FAILURE;
            }
            break;
        }

        if (byte == 4) 
        {
            // ctrl+d завершает соединение
            break;
        }

        if (byte == 26) 
        {
            // ctrl+z приостанавливает процесс (возобновление — fg)
            restore_terminal();
            fputc('\n', stderr);
            fflush(stderr);
            raise(SIGTSTP);

            // после возобновления возвращаем raw-режим и перерисовываем строку
            if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw_termios) == -1) 
            {
                perror("tcsetattr");
                exit_code = EXIT_FAILURE;
                break;
            }
            terminal_changed = true;
            refresh_line(input_buffer, length);
            continue;
        }

        if (byte == 27) 
        {
            // управляющие последовательности клавиш не попадают в отправляемый текст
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

int main(void)
{
    int socket_fd;
    int result;

    socket_fd = connect_to_server();
    if (socket_fd == -1) 
    {
        return EXIT_FAILURE;
    }

    fprintf(stderr, "PID клиента: %ld\n", (long)getpid());
    fprintf(stderr, "подключено к серверу\n");
    result = interactive_input(socket_fd);

    
    // закрытие соединения сообщает серверу об отключении клиента
    close(socket_fd);

    return result;
}
