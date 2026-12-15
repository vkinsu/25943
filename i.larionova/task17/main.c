#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <poll.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

enum {
    LINE_WRAP_COLS = 40,
    TEXT_CAP = 4096
};

static struct termios saved_tio;
static bool tio_altered = false;

// возврат терминала в исходное состояние при завершении
static void cleanup_terminal(void)
{
    if (tio_altered) 
    {
        tcsetattr(STDIN_FILENO, TCSANOW, &saved_tio);
        tio_altered = false;
    }
}

// подача звукового сигнала (CTRL-G)
static void ring_bell(void)
{
    putchar('\a');
    fflush(stdout);
}

// чтение одного байта с опциональным таймаутом (в миллисекундах)
static int read_byte_timeout(unsigned char *out, int timeout_ms)
{
    struct pollfd pfd;
    pfd.fd = STDIN_FILENO;
    pfd.events = POLLIN;
    pfd.revents = 0;

    for (;;) 
    {
        int rc = poll(&pfd, 1, timeout_ms);
        if (rc < 0) 
        {
            if (errno == EINTR) 
            {
                continue;
            }
            return -1;
        }
        if (rc == 0) 
        {
            return 0;
        }

        ssize_t n = read(STDIN_FILENO, out, 1);
        if (n >= 0) 
        {
            return (int)n;
        }
        if (errno != EINTR) 
        {
            return -1;
        }
    }
}

// поглощение escape-последовательностей (стрелки, Home/End, F1-F12)
static void consume_escape_sequence(void)
{
    unsigned char seq_byte;
    bool prev_esc = false;

    // Ждем продолжение последовательности до 50 мс
    if (read_byte_timeout(&seq_byte, 50) != 1) 
    {
        return;
    }

    switch (seq_byte) 
    {
        case '[': // CSI-последовательности (стрелки: ESC [ A/B/C/D)
        case 'O': // SS3-последовательности (функциональные клавиши)
            while (read_byte_timeout(&seq_byte, 50) == 1) 
            {
                if (seq_byte >= 0x40 && seq_byte <= 0x7e) 
                {
                    break;
                }
            }
            break;

        case ']': // OSC / DCS / APC / PM последовательности
        case 'P':
        case '^':
        case '_':
        case 'X':
            while (read_byte_timeout(&seq_byte, 50) == 1) 
            {
                if (seq_byte == '\a' || (prev_esc && seq_byte == '\\')) 
                {
                    break;
                }
                prev_esc = (seq_byte == 27);
            }
            break;

        default:
            break;
    }
}

// форматирование и перерисовка буфера с переносом слов по ширине 40 столбцов
// также вычисляет индекс в buf, с которого начинается последняя визуальная строка
static void render_buffer(const char *buf, size_t len,
                          size_t *prev_line_count, size_t *last_line_start)
{
    char screen_buf[TEXT_CAP * 2];
    size_t pos = 0;
    size_t col = 0;
    size_t extra_rows = 0;
    size_t idx = 0;
    size_t cur_row_start = 0;

    while (idx < len) 
    {
        size_t spaces_begin = idx;
        size_t space_cnt = 0;
        while (idx < len && buf[idx] == ' ') 
        {
            space_cnt++;
            idx++;
        }

        size_t word_begin = idx;
        while (idx < len && buf[idx] != ' ') 
        {
            idx++;
        }
        size_t word_len = idx - word_begin;

        // если слово не помещается в остаток текущей строки - переносим на новую
        if (word_len > 0 && col > 0 && (col + space_cnt + word_len > LINE_WRAP_COLS)) 
        {
            screen_buf[pos++] = '\n';
            col = 0;
            extra_rows++;
            space_cnt = 0;
            cur_row_start = word_begin;
        }

        for (size_t s = 0; s < space_cnt; s++) 
        {
            if (col == LINE_WRAP_COLS) 
            {
                screen_buf[pos++] = '\n';
                col = 0;
                extra_rows++;
                cur_row_start = spaces_begin + s;
            }
            screen_buf[pos++] = ' ';
            col++;
        }

        for (size_t k = 0; k < word_len; k++) 
        {
            if (col == LINE_WRAP_COLS) 
            {
                screen_buf[pos++] = '\n';
                col = 0;
                extra_rows++;
                cur_row_start = word_begin + k;
            }
            screen_buf[pos++] = buf[word_begin + k];
            col++;
        }
    }

    screen_buf[pos] = '\0';

    // возвращаем курсор на первую строку текущего ввода и очищаем область ниже
    if (*prev_line_count > 0) 
    {
        printf("\033[%zuA", *prev_line_count);
    }
    printf("\r\033[J");

    fwrite(screen_buf, 1, pos, stdout);
    fflush(stdout);

    *prev_line_count = extra_rows;
    *last_line_start = cur_row_start;
}

int main(void)
{
    struct termios raw_tio;
    char text[TEXT_CAP];
    size_t cur_len = 0;
    size_t wrapped_rows = 0;
    size_t current_line_start = 0;
    unsigned char key;

    if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) 
    {
        fprintf(stderr, "Error: standard input and output must be a terminal.\n");
        return EXIT_FAILURE;
    }

    if (tcgetattr(STDIN_FILENO, &saved_tio) == -1) 
    {
        perror("tcgetattr");
        return EXIT_FAILURE;
    }

    raw_tio = saved_tio;
    raw_tio.c_lflag &= ~(tcflag_t)(ICANON | ECHO | ISIG | IEXTEN);
    raw_tio.c_iflag &= ~(tcflag_t)(IXON | ICRNL);
    raw_tio.c_cc[VMIN] = 1;
    raw_tio.c_cc[VTIME] = 0;

    if (tcsetattr(STDIN_FILENO, TCSANOW, &raw_tio) == -1) 
    {
        perror("tcsetattr");
        return EXIT_FAILURE;
    }

    tio_altered = true;
    atexit(cleanup_terminal);

    printf("Terminal line editor (max width: %d chars)\n", LINE_WRAP_COLS);
    printf("Keys: [Backspace] erase char | [Ctrl-U] clear current line | "
           "[Ctrl-W] erase word | [Ctrl-D] quit\n\n");
    fflush(stdout);

    for (;;) 
    {
        int status = read_byte_timeout(&key, -1);
        if (status < 0) 
        {
            perror("read/poll");
            break;
        }
        if (status == 0) 
        {
            break;
        }

        if (key == 4) 
        { 
            // CTRL-D: выход, если курсор в начале текущей строки
            if (cur_len == current_line_start) 
            {
                break;
            }
            ring_bell();
        } 
        else if (key == 27) 
        { 
            // ESC или нажатие стрелок
            consume_escape_sequence();
            ring_bell();
        } 
        else if (key == saved_tio.c_cc[VERASE] || key == 127 || key == 8) 
        {
            if (cur_len > 0) 
            {
                cur_len--;
                render_buffer(text, cur_len, &wrapped_rows, &current_line_start);
            } 
            else 
            {
                ring_bell();
            }
        } 
        else if (key == saved_tio.c_cc[VKILL] || key == 21) 
        {
            // KILL (CTRL-U): стираем только символы текущей визуальной строки
            if (cur_len > current_line_start) 
            {
                cur_len = current_line_start;
                render_buffer(text, cur_len, &wrapped_rows, &current_line_start);
            }
            else
            {
                ring_bell();
            }
        } 
        else if (key == 23) 
        { 
            // CTRL-W: удаление последнего слова и пробелов за ним
            if (cur_len > 0)
            {
                while (cur_len > 0 && text[cur_len - 1] == ' ') 
                {
                    cur_len--;
                }
                while (cur_len > 0 && text[cur_len - 1] != ' ') 
                {
                    cur_len--;
                }
                render_buffer(text, cur_len, &wrapped_rows, &current_line_start);
            }
            else
            {
                ring_bell();
            }
        } 
        else if (key == '\r' || key == '\n') 
        {
            putchar('\n');
            fflush(stdout);
            cur_len = 0;
            wrapped_rows = 0;
            current_line_start = 0;
        }
        else if (key >= 32 && key <= 126) 
        {
            if (cur_len >= TEXT_CAP - 1) 
            {
                ring_bell();
                continue;
            }
            text[cur_len++] = (char)key;
            render_buffer(text, cur_len, &wrapped_rows, &current_line_start);
        } 
        else 
        {
            // все прочие управляющие и непечатаемые символы
            ring_bell();
        }
    }

    putchar('\n');
    fflush(stdout);

    return EXIT_SUCCESS;
}