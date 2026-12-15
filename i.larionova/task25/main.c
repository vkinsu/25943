#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

enum {
    MAX_LINE_LEN = 80,
    IO_BUF_SIZE = 4096
};

static struct termios saved_termios;
static bool term_modified = false;
static volatile sig_atomic_t terminate_sig = 0;

// восстановление исходных параметров терминала при выходе
static void reset_terminal_mode(void)
{
    if (term_modified) 
    {
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &saved_termios);
        term_modified = false;
    }
}

// обработчик сигналов прерывания и завершения 
static void on_termination_signal(int sig)
{
    terminate_sig = sig;
}

// гарантированная запись всех байт буфера в дескриптор 
static int send_exact(int fd, const char *data, size_t len)
{
    size_t sent = 0;

    while (sent < len) 
    {
        ssize_t res = write(fd, data + sent, len - sent);
        if (res < 0) 
        {
            if (errno == EINTR) 
            {
                continue;
            }
            return -1;
        }
        if (res == 0) 
        {
            errno = EIO;
            return -1;
        }
        sent += (size_t)res;
    }
    return 0;
}

// ожидание и чтение одного байта со стандартного ввода через poll()
static int fetch_byte(unsigned char *out_byte, int wait_ms)
{
    struct pollfd fds[1];
    fds[0].fd = STDIN_FILENO;
    fds[0].events = POLLIN;

    while (!terminate_sig) 
    {
        fds[0].revents = 0;
        int poll_rc = poll(fds, 1, (wait_ms < 0) ? 100 : wait_ms);

        if (poll_rc < 0) 
        {
            if (errno == EINTR) 
            {
                continue;
            }
            return -1;
        }
        if (poll_rc == 0) 
        {
            if (wait_ms >= 0) 
            {
                return 0;
            }
            continue;
        }

        ssize_t nread = read(STDIN_FILENO, out_byte, 1);
        if (nread >= 0) 
        {
            return (int)nread;
        }
        if (errno != EINTR) 
        {
            return -1;
        }
    }
    return -1;
}

// пропуск многобайтовых escape-последовательностей (стрелки, функциональные клавиши)
static void discard_escape_seq(void)
{
    unsigned char ch;
    bool prev_esc = false;

    if (fetch_byte(&ch, 100) != 1) 
    {
        return;
    }

    switch (ch) 
    {
        case '[':
        case 'O':
            while (fetch_byte(&ch, 100) == 1) 
            {
                if (ch >= 0x40 && ch <= 0x7e) 
                {
                    return;
                }
            }
            break;

        case ']':
        case 'P':
        case '^':
        case '_':
        case 'X':
            while (fetch_byte(&ch, 100) == 1) 
            {
                if (ch == '\a' || (prev_esc && ch == '\\')) 
                {
                    return;
                }
                prev_esc = (ch == 27);
            }
            break;

        default:
            break;
    }
}

// перерисовка текущей редактируемой строки в терминале
static void refresh_line_display(const char *buf, size_t len)
{
    fprintf(stderr, "\r\033[2K%.*s", (int)len, buf);
    fflush(stderr);
}

// чтение пользовательского ввода в raw-режиме с базовым редактированием строки
static int run_interactive_writer(int pipe_write_fd)
{
    struct termios raw_termios;
    struct sigaction sa;
    char input_buf[MAX_LINE_LEN + 1];
    size_t cur_len = 0;
    unsigned char ch;
    int exit_code = EXIT_SUCCESS;

    if (tcgetattr(STDIN_FILENO, &saved_termios) == -1) 
    {
        perror("tcgetattr");
        return EXIT_FAILURE;
    }

    if (atexit(reset_terminal_mode) != 0) 
    {
        return EXIT_FAILURE;
    }

    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_termination_signal;
    sigemptyset(&sa.sa_mask);

    if (sigaction(SIGINT, &sa, NULL) == -1 ||
        sigaction(SIGQUIT, &sa, NULL) == -1 ||
        sigaction(SIGTERM, &sa, NULL) == -1 ||
        sigaction(SIGHUP, &sa, NULL) == -1) 
    {
        perror("sigaction");
        return EXIT_FAILURE;
    }

    raw_termios = saved_termios;
    raw_termios.c_lflag &= ~(tcflag_t)(ICANON | ECHO | ECHONL | ISIG | IEXTEN);
    raw_termios.c_iflag &= ~(tcflag_t)(IXON | IXOFF | ISTRIP | INLCR | IGNCR);
    raw_termios.c_iflag |= ICRNL;
    raw_termios.c_cc[VMIN] = 1;
    raw_termios.c_cc[VTIME] = 0;

    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw_termios) == -1) 
    {
        perror("tcsetattr");
        return EXIT_FAILURE;
    }
    term_modified = true;

    fprintf(stderr,
            "Input mode: ASCII text (up to %d chars per line)\n"
            "Controls: [Backspace] delete char | [Ctrl+W] delete word | "
            "[Ctrl+U] clear line | [Ctrl+D] finish\n",
            MAX_LINE_LEN);

    while (!terminate_sig) 
    {
        int rc = fetch_byte(&ch, -1);
        if (rc <= 0) 
        {
            if (rc < 0 && !terminate_sig) 
            {
                perror("poll/read");
                exit_code = EXIT_FAILURE;
            }
            break;
        }

        if (ch == 3 || ch == 28) 
        {
            /* Ctrl+C или Ctrl+\ */
            terminate_sig = (ch == 3) ? SIGINT : SIGQUIT;
            break;
        } 
        else if (ch == 4) 
        { 
            // Ctrl+D 
            if (cur_len == 0) 
            {
                break;
            }
            fputc('\a', stderr);
        } 
        else if (ch == 27) 
        { 
            // ESC
            discard_escape_seq();
        } 
        else if (ch == 8 || ch == 127 || ch == saved_termios.c_cc[VERASE]) 
        {
            if (cur_len > 0) 
            {
                cur_len--;
            }
            refresh_line_display(input_buf, cur_len);
        } 
        else if (ch == 21 || ch == saved_termios.c_cc[VKILL]) 
        { 
            // Ctrl+U 
            cur_len = 0;
            refresh_line_display(input_buf, cur_len);
        } 
        else if (ch == 23) 
        { 
            // Ctrl+W
            while (cur_len > 0 && input_buf[cur_len - 1] == ' ') 
            {
                cur_len--;
            }
            while (cur_len > 0 && input_buf[cur_len - 1] != ' ') 
            {
                cur_len--;
            }
            refresh_line_display(input_buf, cur_len);
        } 
        else if (ch == '\n' || ch == '\r') 
        {
            fputc('\n', stderr);
            input_buf[cur_len++] = '\n';

            if (send_exact(pipe_write_fd, input_buf, cur_len) == -1) 
            {
                perror("write to pipe");
                exit_code = EXIT_FAILURE;
                break;
            }
            cur_len = 0;
        } 
        else if (ch >= 32 && ch <= 126) 
        {
            if (cur_len < MAX_LINE_LEN) 
            {
                input_buf[cur_len++] = (char)ch;
                refresh_line_display(input_buf, cur_len);
            } 
            else 
            {
                fputc('\a', stderr);
            }
        } 
        else 
        {
            fputc('\a', stderr);
        }

        fflush(stderr);
    }

    fputc('\n', stderr);
    reset_terminal_mode();

    return terminate_sig ? EXIT_FAILURE : exit_code;
}

// потоковая передача данных между дескрипторами с опциональным переводом в верхний регистр
static int forward_stream(int src_fd, int dst_fd, bool convert_upper)
{
    char chunk[IO_BUF_SIZE];

    for (;;) 
    {
        ssize_t bytes = read(src_fd, chunk, sizeof(chunk));
        if (bytes < 0) 
        {
            if (errno == EINTR) 
            {
                continue;
            }
            perror("read");
            return EXIT_FAILURE;
        }
        if (bytes == 0) 
        {
            return EXIT_SUCCESS;
        }

        if (convert_upper) 
        {
            for (ssize_t idx = 0; idx < bytes; ++idx) 
            {
                chunk[idx] = (char)toupper((unsigned char)chunk[idx]);
            }
        }

        if (send_exact(dst_fd, chunk, (size_t)bytes) == -1) 
        {
            perror("write");
            return EXIT_FAILURE;
        }
    }
}

int main(void)
{
    int pipe_fds[2];
    pid_t child_pid;
    pid_t waited_pid;
    int parent_res;
    int child_wstatus;
    struct sigaction ignore_pipe;

    memset(&ignore_pipe, 0, sizeof(ignore_pipe));
    ignore_pipe.sa_handler = SIG_IGN;
    sigemptyset(&ignore_pipe.sa_mask);

    if (sigaction(SIGPIPE, &ignore_pipe, NULL) == -1) 
    {
        perror("sigaction(SIGPIPE)");
        return EXIT_FAILURE;
    }

    if (pipe(pipe_fds) == -1) 
    {
        perror("pipe");
        return EXIT_FAILURE;
    }

    fflush(NULL);

    child_pid = fork();
    if (child_pid == -1) 
    {
        perror("fork");
        close(pipe_fds[0]);
        close(pipe_fds[1]);
        return EXIT_FAILURE;
    }

    if (child_pid == 0) 
    {
        // дочерний процесс: читает из канала и выводит в верхнем регистре
        close(pipe_fds[1]);
        int rc = forward_stream(pipe_fds[0], STDOUT_FILENO, true);
        close(pipe_fds[0]);
        _exit(rc);
    }

    // родительский процесс: читает ввод и отправляет в канал
    close(pipe_fds[0]);

    fprintf(stderr, "[Process info] Writer (parent): %ld | Reader (child): %ld\n",
            (long)getpid(), (long)child_pid);

    if (isatty(STDIN_FILENO)) 
    {
        parent_res = run_interactive_writer(pipe_fds[1]);
    } 
    else 
    {
        parent_res = forward_stream(STDIN_FILENO, pipe_fds[1], false);
    }

    close(pipe_fds[1]);

    do 
    {
        waited_pid = waitpid(child_pid, &child_wstatus, 0);
    } 
    while (waited_pid == -1 && errno == EINTR);

    if (waited_pid == -1) 
    {
        perror("waitpid");
        return EXIT_FAILURE;
    }

    if (!WIFEXITED(child_wstatus) || WEXITSTATUS(child_wstatus) != 0) 
    {
        return EXIT_FAILURE;
    }

    return parent_res;
}