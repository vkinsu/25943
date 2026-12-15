#include <grp.h>
#include <pwd.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

static char file_type(mode_t m)
{
    if (S_ISDIR(m))
        return 'd';
    if (S_ISREG(m))
        return '-';
    return '?';
}

static void print_mode(mode_t m)
{
    const char *rwx = "rwxrwxrwx";
    for (int i = 0; i < 9; i++)
        putchar((m & (S_IRUSR >> i)) ? rwx[i] : '-');
}

static void print_entry(const char *path)
{
    struct stat st;
    if (lstat(path, &st) == -1)
    {
        perror(path);
        return;
    }

    struct passwd *pw = getpwuid(st.st_uid);
    struct group *gr = getgrgid(st.st_gid);
    char date[32];
    strftime(date, sizeof(date), "%d.%m.%Y %H:%M", localtime(&st.st_mtime));
    const char *name = strrchr(path, '/');

    putchar(file_type(st.st_mode));
    print_mode(st.st_mode);
    printf(" %2ld %-8s %-8s ", (long)st.st_nlink,
           pw ? pw->pw_name : "?", gr ? gr->gr_name : "?");
    if (S_ISREG(st.st_mode))
        printf("%8lld", (long long)st.st_size);
    else
        printf("%8s", "");
    printf(" %s %s\n", date, name ? name + 1 : path);
}

int main(int argc, char *argv[])
{
    if (argc < 2)
    {
        fprintf(stderr, "использование: %s файл...\n", argv[0]);
        return 1;
    }

    for (int i = 1; i < argc; i++)
        print_entry(argv[i]);

    return 0;
}
