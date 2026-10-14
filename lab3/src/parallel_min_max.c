#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>

#include <getopt.h>

#include "find_min_max.h"
#include "utils.h"

int main(int argc, char **argv) {
    int seed = -1;
    int array_size = -1;
    int pnum = -1;
    bool with_files = false;

    // Обработка аргументов командной строки
    static struct option options[] = {
        {"seed", required_argument, 0, 0},
        {"array_size", required_argument, 0, 0},
        {"pnum", required_argument, 0, 0},
        {"by_files", no_argument, 0, 'f'},
        {0, 0, 0, 0}
    };

    int option_index = 0;
    int c;

    while ((c = getopt_long(argc, argv, "f", options,
                            &option_index)) != -1) {
        switch (c) {
            case 0:
                switch (option_index) {
                    case 0:
                        seed = atoi(optarg);
                        break;
                    case 1:
                        array_size = atoi(optarg);
                        break;
                    case 2:
                        pnum = atoi(optarg);
                        break;
                }
                break;

            case 'f':
                with_files = true;
                break;

            default:
                printf("Invalid argument\n");
                return 1;
        }
    }

    // Проверка аргументов
    if (optind < argc || seed < 0 || array_size <= 0 || pnum <= 0) {
        printf("Usage: %s --seed num --array_size num --pnum num [--by_files]\n",
               argv[0]);
        return 1;
    }

    if (pnum > array_size) {
        printf("Error: pnum cannot be greater than array_size\n");
        return 1;
    }

    // Создание массива
    int *array = malloc(sizeof(int) * array_size);

    if (array == NULL) {
        printf("Memory allocation failed\n");
        return 1;
    }

    GenerateArray(array, array_size, seed);

    // Массив каналов для передачи результатов
    int pipes[pnum][2];

    // Создаём pipe для каждого дочернего процесса
    if (!with_files) {
        for (int i = 0; i < pnum; i++) {
            if (pipe(pipes[i]) == -1) {
                perror("pipe");
                free(array);
                return 1;
            }
        }
    }

    struct timeval start_time;
    gettimeofday(&start_time, NULL);

    // Создание дочерних процессов
    for (int i = 0; i < pnum; i++) {

        // Разделение массива на части
        int chunk_size = array_size / pnum;

        int begin = i * chunk_size;
        int end = (i == pnum - 1)
                  ? array_size
                  : begin + chunk_size;

        pid_t child_pid = fork();

        if (child_pid < 0) {
            perror("fork");
            free(array);
            return 1;
        }

        if (child_pid == 0) {
            // Дочерний процесс

            struct MinMax result = GetMinMax(array, begin, end);

            if (with_files) {
                // Передача результата через файл

                char filename[100];

                sprintf(filename, "/tmp/minmax_%d_%d.txt",
                        (int)getppid(), i);

                FILE *file = fopen(filename, "w");

                if (file == NULL) {
                    perror("fopen");
                    _exit(1);
                }

                fprintf(file, "%d %d\n",
                        result.min, result.max);

                fclose(file);

            } else {
                // Передача результата через pipe

                // Закрываем ненужные концы каналов
                for (int j = 0; j < pnum; j++) {
                    close(pipes[j][0]);

                    if (j != i) {
                        close(pipes[j][1]);
                    }
                }

                // Записываем результат в канал
                ssize_t written = write(
                    pipes[i][1],
                    &result,
                    sizeof(result)
                );

                if (written != sizeof(result)) {
                    perror("write");
                    _exit(1);
                }

                close(pipes[i][1]);
            }

            free(array);
            _exit(0);
        }
    }

    // Родительский процесс

    if (!with_files) {
        // Закрываем концы каналов для записи
        for (int i = 0; i < pnum; i++) {
            close(pipes[i][1]);
        }
    }

    // Ожидаем завершения дочерних процессов
    for (int i = 0; i < pnum; i++) {
        int status;

        if (wait(&status) == -1 ||
            !WIFEXITED(status) ||
            WEXITSTATUS(status) != 0) {
            printf("Child process failed\n");
            free(array);
            return 1;
        }
    }

    // Общий минимум и максимум
    struct MinMax min_max;

    min_max.min = INT_MAX;
    min_max.max = INT_MIN;

    // Получение результатов от дочерних процессов
    for (int i = 0; i < pnum; i++) {
        struct MinMax result;

        if (with_files) {
            // Чтение результата из файла

            char filename[100];

            sprintf(filename, "/tmp/minmax_%d_%d.txt",
                    (int)getpid(), i);

            FILE *file = fopen(filename, "r");

            if (file == NULL) {
                perror("fopen");
                free(array);
                return 1;
            }

            if (fscanf(file, "%d %d",
                       &result.min, &result.max) != 2) {
                printf("Error reading file\n");
                fclose(file);
                free(array);
                return 1;
            }

            fclose(file);

            // Удаляем временный файл
            remove(filename);

        } else {
            // Чтение результата из pipe

            ssize_t bytes_read = read(
                pipes[i][0],
                &result,
                sizeof(result)
            );

            if (bytes_read != sizeof(result)) {
                printf("Error reading pipe\n");
                free(array);
                return 1;
            }

            close(pipes[i][0]);
        }

        // Обновляем общий минимум
        if (result.min < min_max.min) {
            min_max.min = result.min;
        }

        // Обновляем общий максимум
        if (result.max > min_max.max) {
            min_max.max = result.max;
        }
    }

    struct timeval finish_time;
    gettimeofday(&finish_time, NULL);

    // Подсчёт времени выполнения
    double elapsed_time =
        (finish_time.tv_sec - start_time.tv_sec) * 1000.0;

    elapsed_time +=
        (finish_time.tv_usec - start_time.tv_usec) / 1000.0;

    free(array);

    printf("Min: %d\n", min_max.min);
    printf("Max: %d\n", min_max.max);
    printf("Elapsed time: %fms\n", elapsed_time);

    return 0;
}