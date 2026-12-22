#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>
#include <dirent.h>
#include <pwd.h>
#include <grp.h>
#include <time.h>
#include <libgen.h>

/* Формирование строки из 10 символов: тип файла + 9 бит прав доступа */
void format_mode(mode_t mode, char str[11]) {
    if (S_ISDIR(mode)) {
        str[0] = 'd';
    } else if (S_ISREG(mode)) {
        str[0] = '-';
    } else {
        str[0] = '?';
    }

    str[1] = (mode & S_IRUSR) ? 'r' : '-';
    str[2] = (mode & S_IWUSR) ? 'w' : '-';
    str[3] = (mode & S_IXUSR) ? 'x' : '-';

    str[4] = (mode & S_IRGRP) ? 'r' : '-';
    str[5] = (mode & S_IWGRP) ? 'w' : '-';
    str[6] = (mode & S_IXGRP) ? 'x' : '-';

    str[7] = (mode & S_IROTH) ? 'r' : '-';
    str[8] = (mode & S_IWOTH) ? 'w' : '-';
    str[9] = (mode & S_IXOTH) ? 'x' : '-';

    str[10] = '\0';
}

/*
 * Вывод информации об одном файле в виде строки таблицы.
 * path         — полный путь (для lstat),
 * display_name — имя, которое печатаем (без пути).
 */
int print_file_info(const char *path, const char *display_name) {
    struct stat sb;

    /* lstat, чтобы символические ссылки не разыменовывались */
    if (lstat(path, &sb) == -1) {
        perror(path);
        return -1;
    }

    char mode_str[11];
    format_mode(sb.st_mode, mode_str);

    /* Имя собственника и группы (или числовые ID, если имени нет) */
    char user_buf[32];
    char group_buf[32];
    struct passwd *pw = getpwuid(sb.st_uid);
    struct group  *gr = getgrgid(sb.st_gid);

    const char *user_name  = (pw != NULL) ? pw->pw_name : NULL;
    const char *group_name = (gr != NULL) ? gr->gr_name : NULL;

    if (user_name == NULL) {
        snprintf(user_buf, sizeof(user_buf), "%u", (unsigned int)sb.st_uid);
        user_name = user_buf;
    }
    if (group_name == NULL) {
        snprintf(group_buf, sizeof(group_buf), "%u", (unsigned int)sb.st_gid);
        group_name = group_buf;
    }

    /* Размер — только для обычных файлов, иначе пустое поле */
    char size_str[32];
    if (S_ISREG(sb.st_mode)) {
        snprintf(size_str, sizeof(size_str), "%lld", (long long)sb.st_size);
    } else {
        size_str[0] = '\0';
    }

    /* Дата модификации (mtime) */
    char time_str[32];
    struct tm *tm_info = localtime(&sb.st_mtime);
    if (tm_info != NULL) {
        strftime(time_str, sizeof(time_str), "%b %d %H:%M", tm_info);
    } else {
        strncpy(time_str, "??? ?? ??:??", sizeof(time_str));
        time_str[sizeof(time_str) - 1] = '\0';
    }

    printf("%-10s %3lu %-8s %-8s %10s %-12s %s\n",
           mode_str,
           (unsigned long)sb.st_nlink,
           user_name,
           group_name,
           size_str,
           time_str,
           display_name);

    return 0;
}

/*
 * Печать содержимого каталога (поведение ls -la):
 * выводятся ВСЕ записи, включая "." и "..".
 */
int list_directory(const char *dirpath) {
    DIR *dir = opendir(dirpath);
    struct dirent *entry;
    int status = 0;

    if (dir == NULL) {
        perror(dirpath);
        return -1;
    }

    while ((entry = readdir(dir)) != NULL) {
        /* Собираем полный путь: каталог + "/" + имя записи */
        char full_path[4096];
        snprintf(full_path, sizeof(full_path), "%s/%s",
                 dirpath, entry->d_name);

        if (print_file_info(full_path, entry->d_name) == -1) {
            status = -1;
        }
    }

    closedir(dir);
    return status;
}

/* Обработка одного аргумента командной строки */
int process_argument(const char *arg) {
    struct stat sb;

    if (lstat(arg, &sb) == -1) {
        perror(arg);
        return -1;
    }

    if (S_ISDIR(sb.st_mode)) {
        /* Каталог — печатаем его содержимое, как ls -la */
        return list_directory(arg);
    }

    /* Обычный файл/прочее — печатаем сам файл (имя без пути) */
    char *path_copy = strdup(arg);
    if (path_copy == NULL) {
        perror("strdup");
        return -1;
    }
    char *base = basename(path_copy);
    int rc = print_file_info(arg, base);
    free(path_copy);
    return rc;
}

int main(int argc, char *argv[]) {
    int exit_status = EXIT_SUCCESS;

    /* Без аргументов — как ls -la: листинг текущего каталога */
    if (argc == 1) {
        if (list_directory(".") == -1) {
            exit_status = EXIT_FAILURE;
        }
        return exit_status;
    }

    for (int i = 1; i < argc; i++) {
        if (process_argument(argv[i]) == -1) {
            exit_status = EXIT_FAILURE;
        }
    }

    return exit_status;
}