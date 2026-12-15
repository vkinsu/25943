#define _POSIX_C_SOURCE 200112L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <dirent.h>
#include <pwd.h>
#include <grp.h>
#include <inttypes.h>
#include <time.h>
#include <errno.h>

static int print_entry(const char *path, const char *name)
{
    struct stat st;
    struct passwd *pw;
    struct group *gr;
    struct tm *tm;
    char permissions[11] = "----------";
    char owner[32];
    char group[32];
    char size[32] = "";
    char date[32];
    const char *owner_name;
    const char *group_name;

    if (lstat(path, &st) == -1) {
        perror(path);
        return -1;
    }

    permissions[0] = S_ISDIR(st.st_mode) ? 'd' :
                     S_ISREG(st.st_mode) ? '-' : '?';

    if (st.st_mode & S_IRUSR) permissions[1] = 'r';
    if (st.st_mode & S_IWUSR) permissions[2] = 'w';
    if (st.st_mode & S_IXUSR) permissions[3] = 'x';
    if (st.st_mode & S_IRGRP) permissions[4] = 'r';
    if (st.st_mode & S_IWGRP) permissions[5] = 'w';
    if (st.st_mode & S_IXGRP) permissions[6] = 'x';
    if (st.st_mode & S_IROTH) permissions[7] = 'r';
    if (st.st_mode & S_IWOTH) permissions[8] = 'w';
    if (st.st_mode & S_IXOTH) permissions[9] = 'x';

    snprintf(owner, sizeof(owner), "%ju", (uintmax_t)st.st_uid);
    snprintf(group, sizeof(group), "%ju", (uintmax_t)st.st_gid);

    pw = getpwuid(st.st_uid);
    owner_name = pw != NULL ? pw->pw_name : owner;

    gr = getgrgid(st.st_gid);
    group_name = gr != NULL ? gr->gr_name : group;

    if (S_ISREG(st.st_mode)) {
        snprintf(size, sizeof(size), "%jd", (intmax_t)st.st_size);
    }

    tm = localtime(&st.st_mtime);

    if (tm == NULL ||
        strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S", tm) == 0) {
        strcpy(date, "?");
    }

    if (printf("%s %5ju %-16s %-16s %12s %-19s %s\n",
               permissions,
               (uintmax_t)st.st_nlink,
               owner_name,
               group_name,
               size,
               date,
               name) < 0) {
        return -1;
    }

    return 0;
}

static int list_path(const char *path)
{
    struct stat st;
    DIR *directory;
    struct dirent *entry;
    char *name;
    char *slash;
    size_t length;
    int result = 0;

    if (lstat(path, &st) == -1) {
        perror(path);
        return -1;
    }

    if (!S_ISDIR(st.st_mode)) {
        name = malloc(strlen(path) + 1);

        if (name == NULL) {
            perror("malloc");
            return -1;
        }

        strcpy(name, path);
        length = strlen(name);

        while (length > 1 && name[length - 1] == '/') {
            name[--length] = '\0';
        }

        slash = strrchr(name, '/');
        result = print_entry(path, slash != NULL ? slash + 1 : name);

        free(name);
        return result;
    }

    directory = opendir(path);

    if (directory == NULL) {
        perror(path);
        return -1;
    }

    length = strlen(path);

    for (;;) {
        char *full_path;
        size_t name_length;
        int separator;

        errno = 0;
        entry = readdir(directory);

        if (entry == NULL) {
            if (errno != 0) {
                perror(path);
                result = -1;
            }
            break;
        }

        name_length = strlen(entry->d_name);
        separator = length > 0 && path[length - 1] != '/';

        full_path = malloc(length + separator + name_length + 1);

        if (full_path == NULL) {
            perror("malloc");
            result = -1;
            break;
        }

        strcpy(full_path, path);

        if (separator) {
            full_path[length] = '/';
        }

        strcpy(full_path + length + separator, entry->d_name);

        if (print_entry(full_path, entry->d_name) == -1) {
            result = -1;
        }

        free(full_path);
    }

    if (closedir(directory) == -1) {
        perror("closedir");
        result = -1;
    }

    return result;
}

int main(int argc, char *argv[])
{
    int result = EXIT_SUCCESS;
    int i;

    if (argc == 1) {
        return list_path(".") == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    for (i = 1; i < argc; i++) {
        if (argc > 2) {
            if (i > 1) {
                putchar('\n');
            }
            printf("%s:\n", argv[i]);
        }

        if (list_path(argv[i]) == -1) {
            result = EXIT_FAILURE;
        }
    }

    return result;
}
