#include <stdio.h>
#include <unistd.h>
#include <termios.h>
#include <ctype.h>
#include <string.h>

#define WIDTH 40
#define MAX_LINE 4096

int display(char *line, int old_rows)
{
    int len = strlen(line);
    int col = 0, rows = 1, i = 0;

    if (old_rows > 1)
        printf("\033[%dA", old_rows - 1);

    printf("\r");

    for (i = 0; i < old_rows; i++)
    {
        printf("\033[2K");
        if (i < old_rows - 1)
            printf("\033[1B\r");
    }

    if (old_rows > 1)
        printf("\033[%dA", old_rows - 1);

    printf("\r");

    i = 0;

    while (i < len)
    {
        if (line[i] == ' ')
        {
            if (col == WIDTH)
            {
                printf("\r\n");
                col = 0;
                rows++;
                i++;
                continue;
            }

            putchar(line[i++]);
            col++;
        }
        else
        {
            int start = i;

            while (i < len && line[i] != ' ')
                i++;

            int word_len = i - start;

            if (col > 0 && col + word_len > WIDTH)
            {
                printf("\r\n");
                col = 0;
                rows++;
            }

            for (int j = start; j < i; j++)
            {
                if (col == WIDTH)
                {
                    printf("\r\n");
                    col = 0;
                    rows++;
                }

                putchar(line[j]);
                col++;
            }
        }
    }

    fflush(stdout);
    return rows;
}

int main(void)
{
    struct termios old, new;
    char line[MAX_LINE + 1] = "";
    char ch;
    int len = 0, rows = 1;
    int esc_state = 0;

    if (tcgetattr(STDIN_FILENO, &old) == -1)
        return 1;

    new = old;
    new.c_lflag &= ~(ICANON | ECHO | ISIG | IEXTEN);
    new.c_iflag &= ~IXON;
    new.c_cc[VMIN] = 1;
    new.c_cc[VTIME] = 0;

    if (tcsetattr(STDIN_FILENO, TCSANOW, &new) == -1)
        return 1;

    printf("Enter text (Ctrl-D to exit):\r\n");
    fflush(stdout);

    while (read(STDIN_FILENO, &ch, 1) == 1)
    {
        if (esc_state == 1)
        {
            if (ch == '[' || ch == 'O')
                esc_state = 2;
            else
            {
                esc_state = 0;
                putchar('\a');
                fflush(stdout);
            }
            continue;
        }

        if (esc_state == 2)
        {
            if (ch >= 0x40 && ch <= 0x7E)
            {
                esc_state = 0;
                putchar('\a');
                fflush(stdout);
            }
            continue;
        }

        if (ch == 27)
        {
            esc_state = 1;
            continue;
        }

        if (ch == 4 && len == 0)
            break;

        if (ch == old.c_cc[VERASE])
        {
            if (len > 0)
            {
                line[--len] = '\0';
                rows = display(line, rows);
            }
        }
        else if (ch == old.c_cc[VKILL])
        {
            int col = 0;
            int last_start = 0;
            int i = 0;

            while (i < len)
            {
                if (line[i] == ' ')
                {
                    if (col == WIDTH)
                    {
                        col = 0;
                        last_start = i + 1;
                        i++;
                        continue;
                    }

                    col++;
                    i++;
                }
                else
                {
                    int start = i;

                    while (i < len && line[i] != ' ')
                        i++;

                    int word_len = i - start;

                    if (col > 0 && col + word_len > WIDTH)
                    {
                        col = 0;
                        last_start = start;
                    }

                    for (int j = start; j < i; j++)
                    {
                        if (col == WIDTH)
                        {
                            col = 0;
                            last_start = j;
                        }

                        col++;
                    }
                }
            }

            len = last_start;
            line[len] = '\0';
            rows = display(line, rows);
        }
        else if (ch == 23)
        {
            while (len > 0 && line[len - 1] == ' ')
                len--;

            while (len > 0 && line[len - 1] != ' ')
                len--;

            while (len > 0 && line[len - 1] == ' ')
                len--;

            line[len] = '\0';
            rows = display(line, rows);
        }
        else if (ch == '\n' || ch == '\r')
        {
            printf("\r\n");
            fflush(stdout);
            len = 0;
            line[0] = '\0';
            rows = 1;
        }
        else if (isprint((unsigned char)ch))
        {
            if (len < MAX_LINE)
            {
                line[len++] = ch;
                line[len] = '\0';
                rows = display(line, rows);
            }
            else
            {
                putchar('\a');
                fflush(stdout);
            }
        }
        else
        {
            putchar('\a');
            fflush(stdout);
        }
    }

    tcsetattr(STDIN_FILENO, TCSANOW, &old);
    printf("\r\n");

    return 0;
}

