#include <stdio.h>
#include <stdlib.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>
#include <pwd.h>
#include <grp.h>
#include <time.h>
#include <string.h>

void print_file(const char *path)
{
    struct stat st;
    struct passwd *pw;
    struct group *gr;
    struct tm *tm_info;

    char permissions[11];
    char owner[32], group[32];
    char date[32];

    if (lstat(path, &st) == -1)
    {
        perror(path);
        return;
    }

    if (S_ISDIR(st.st_mode))
        permissions[0] = 'd';
    else if (S_ISREG(st.st_mode))
        permissions[0] = '-';
    else if (S_ISLNK(st.st_mode))
	permissions[0] = 'l';
    else
        permissions[0] = '?';

    permissions[1] = (st.st_mode & S_IRUSR) ? 'r' : '-';
    permissions[2] = (st.st_mode & S_IWUSR) ? 'w' : '-';
    permissions[3] = (st.st_mode & S_IXUSR) ? 'x' : '-';

    permissions[4] = (st.st_mode & S_IRGRP) ? 'r' : '-';
    permissions[5] = (st.st_mode & S_IWGRP) ? 'w' : '-';
    permissions[6] = (st.st_mode & S_IXGRP) ? 'x' : '-';

    permissions[7] = (st.st_mode & S_IROTH) ? 'r' : '-';
    permissions[8] = (st.st_mode & S_IWOTH) ? 'w' : '-';
    permissions[9] = (st.st_mode & S_IXOTH) ? 'x' : '-';
    permissions[10] = '\0';

    pw = getpwuid(st.st_uid);
    gr = getgrgid(st.st_gid);

    if (pw != NULL)
        snprintf(owner, sizeof(owner), "%s", pw->pw_name);
    else
        snprintf(owner, sizeof(owner), "%u", (unsigned int)st.st_uid);

    if (gr != NULL)
        snprintf(group, sizeof(group), "%s", gr->gr_name);
    else
        snprintf(group, sizeof(group), "%u", (unsigned int)st.st_gid);

    tm_info = localtime(&st.st_mtime);

    if (tm_info != NULL)
        strftime(date, sizeof(date), "%b %e %H:%M", tm_info);
    else
        strcpy(date, "unknown");

    const char *end = path + strlen(path);

    while (end > path + 1 && end[-1] == '/')
        end--;

    const char *name = end;

    while (name > path && name[-1] != '/')
        name--;

    printf("%-10s %3lu %-8s %-8s",
           permissions,
           (unsigned long)st.st_nlink,
           owner,
           group);

    if (S_ISREG(st.st_mode))
        printf(" %10lld", (long long)st.st_size);
    else
        printf(" %10s", "");

    printf(" %-16s %.*s\n",
           date,
           (int)(end - name),
           name);
}

int main(int argc, char *argv[])
{
    if (argc == 1)
    {
        print_file(".");
    }
    else
    {
        for (int i = 1; i < argc; i++)
            print_file(argv[i]);
    }

    return 0;
}

