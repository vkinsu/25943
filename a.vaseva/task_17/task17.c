#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <termios.h>
#include <ctype.h>
#include <string.h>

#define MAX_LINE 40

static struct termios saved_termios;

void restore_terminal(void) {
    tcsetattr(STDIN_FILENO, TCSANOW, &saved_termios);
}

void setup_terminal(void) {
    struct termios t;

    if (tcgetattr(STDIN_FILENO, &saved_termios) < 0) {
        perror("tcgetattr");
        exit(1);
    }

    t = saved_termios;
    t.c_lflag &= ~(ICANON | ECHO | ISIG);
    t.c_cc[VMIN]  = 1;
    t.c_cc[VTIME] = 0;

    if (tcsetattr(STDIN_FILENO, TCSANOW, &t) < 0) {
        perror("tcsetattr");
        exit(1);
    }

    atexit(restore_terminal);
}

void erase_char(void) {
    write(STDOUT_FILENO, "\b \b", 3);
}

void erase_n(int n) {
    while (n-- > 0)
        erase_char();
}

int main(void) {
    char buf[MAX_LINE + 1];
    int  len = 0;
    int  word_start = 0;
    unsigned char c;
    unsigned char erase_char_code;
    unsigned char kill_char_code;
    unsigned char eof_char_code;

    setup_terminal();

    erase_char_code = saved_termios.c_cc[VERASE];
    kill_char_code  = saved_termios.c_cc[VKILL];
    eof_char_code   = saved_termios.c_cc[VEOF];

    while (1) {
        if (read(STDIN_FILENO, &c, 1) != 1)
            break;

        if (c == eof_char_code && len == 0)
            break;

        if (c == erase_char_code) {
            if (len > 0) {
                erase_char();
                len--;
                if (len < word_start)
                    word_start = len;
            }
            continue;
        }

        if (c == kill_char_code) {
            erase_n(len);
            len = 0;
            word_start = 0;
            continue;
        }

        if (c == 0x17) {
            if (len == 0)
                continue;

            int i = len;

            while (i > 0 && isspace((unsigned char)buf[i-1]))
                i--;

            while (i > 0 && !isspace((unsigned char)buf[i-1]))
                i--;

            erase_n(len - i);
            len = i;
            word_start = len;
            continue;
        }

        if (!isprint(c) && c != '\t') {
            write(STDOUT_FILENO, "\a", 1);
            continue;
        }

        if (len >= MAX_LINE) {
            write(STDOUT_FILENO, "\n", 1);
            len = 0;
            word_start = 0;
        }

        if (len > 0 && !isspace((unsigned char)buf[len-1]) && !isspace(c)) {
            if (len == MAX_LINE) {
                int wlen = len - word_start;
                write(STDOUT_FILENO, "\n", 1);
                write(STDOUT_FILENO, buf + word_start, wlen);
                memmove(buf, buf + word_start, wlen);
                len = wlen;
                word_start = 0;
            }
        } else if (len == MAX_LINE) {
            write(STDOUT_FILENO, "\n", 1);
            len = 0;
            word_start = 0;
        }

        if (isspace(c)) {
            word_start = len + 1;
        } else if (len == 0 || isspace((unsigned char)buf[len-1])) {
            word_start = len;
        }

        buf[len++] = c;
        write(STDOUT_FILENO, &c, 1);
    }

    write(STDOUT_FILENO, "\n", 1);
    return 0;
}
