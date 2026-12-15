#include <ctype.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

#define WIDTH 40
#define CTRL_D 0x04
#define CTRL_W 0x17
#define ESC 0x1B

static char line[WIDTH];
static int len;

static void out(const char *s, int n)
{
    write(STDOUT_FILENO, s, n);
}

static void beep(void)
{
    out("\a", 1);
}

static void newline(void)
{
    out("\r\n", 2);
    len = 0;
}

static void erase_char(void)
{
    if (len > 0)
    {
        len--;
        out("\b \b", 3);
    }
}

static void kill_line(void)
{
    while (len > 0)
        erase_char();
}

static void erase_word(void)
{
    while (len > 0 && line[len - 1] == ' ')
        erase_char();
    while (len > 0 && line[len - 1] != ' ')
        erase_char();
}

static void wrap(void)
{
    int start = len;
    while (start > 0 && line[start - 1] != ' ')
        start--;

    int wlen = len - start;
    if (wlen == WIDTH)
    {
        newline();
        return;
    }

    for (int i = 0; i < wlen; i++)
        erase_char();
    newline();

    memmove(line, line + start, wlen);
    len = wlen;
    out(line, len);
}

static void add_char(char c)
{
    if (len == WIDTH)
    {
        if (c == ' ')
            newline();
        else
            wrap();
    }
    line[len++] = c;
    out(&c, 1);
}

static void set_read_mode(int vmin, int vtime)
{
    struct termios t;
    tcgetattr(STDIN_FILENO, &t);
    t.c_cc[VMIN] = vmin;
    t.c_cc[VTIME] = vtime;
    tcsetattr(STDIN_FILENO, TCSANOW, &t);
}

static void skip_escape(void)
{
    char buf[8];
    set_read_mode(0, 1);
    (void)read(STDIN_FILENO, buf, sizeof(buf));
    set_read_mode(1, 0);
}

int main(void)
{
    struct termios oldt, newt;
    char c;

    tcgetattr(STDIN_FILENO, &oldt);
    newt = oldt;
    newt.c_lflag &= ~(ICANON | ECHO | ISIG);
    newt.c_cc[VMIN] = 1;
    newt.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSANOW, &newt);

    while (read(STDIN_FILENO, &c, 1) == 1)
    {
        if (c == oldt.c_cc[VERASE])
            erase_char();
        else if (c == oldt.c_cc[VKILL])
            kill_line();
        else if (c == CTRL_W)
            erase_word();
        else if (c == CTRL_D)
        {
            if (len == 0)
                break;
        }
        else if (c == ESC)
        {
            skip_escape();
            beep();
        }
        else if (isprint((unsigned char)c))
            add_char(c);
        else
            beep();
    }

    tcsetattr(STDIN_FILENO, TCSANOW, &oldt);
    out("\n", 1);
    return 0;
}
