#include "common.h"
#include <errno.h>
#include <inttypes.h>   
#include <pthread.h>    
#include <stdbool.h>
#include <stdint.h>    
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <getopt.h>
#include <arpa/inet.h>  
#include <sys/socket.h>

struct Server {
    char ip[255];
    int port;
};

// данные для работы с отдельным сервером
struct ServerTask {
    struct Server server;
    uint64_t begin;
    uint64_t end;
    uint64_t mod;
    uint64_t result;
    bool ok;
};

// // умножение без переполнения uint64_t
// uint64_t MultModulo(uint64_t a, uint64_t b, uint64_t mod) {
//     return (uint64_t)((__uint128_t)a * b % mod);
// }

// добавили проверку корректности числа
bool ConvertStringToUI64(const char *str, uint64_t *value) {
    if (!str || !*str || *str == '-')
        return false;

    errno = 0;

    char *end;
    unsigned long long number = strtoull(str, &end, 10);

    if (errno != 0 || *end != '\0')
        return false;

    *value = (uint64_t)number;
    return true;
}

// // отправка всех байтов
// bool SendAll(int fd, const void *buffer, size_t size) {
//     size_t sent = 0;

//     while (sent < size) {
//         ssize_t n = send(fd, (const char *)buffer + sent,
//                          size - sent, 0);

//         if (n <= 0)
//             return false;

//         sent += (size_t)n;
//     }

//     return true;
// }

// // получение всех байтов
// bool ReceiveAll(int fd, void *buffer, size_t size) {
//     size_t received = 0;

//     while (received < size) {
//         ssize_t n = recv(fd, (char *)buffer + received,
//                          size - received, 0);

//         if (n <= 0)
//             return false;

//         received += (size_t)n;
//     }

//     return true;
// }

// функция для параллельной работы с сервером
void *WorkWithServer(void *ptr) {
    struct ServerTask *task = ptr;

    int fd = socket(AF_INET, SOCK_STREAM, 0);

    if (fd < 0) {
        perror("socket");
        return NULL;
    }

    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_port = htons((uint16_t)task->server.port);

    // получаем IP из структуры задачи
    if (inet_pton(AF_INET, task->server.ip,
                  &addr.sin_addr) != 1 ||
        connect(fd, (struct sockaddr *)&addr,
                sizeof(addr)) < 0) {
        fprintf(stderr, "Cannot connect to %s:%d\n",
                task->server.ip, task->server.port);
        close(fd);
        return NULL;
    }

    // каждый сервер получает свой диапазон
    uint64_t packet[3] = {
        task->begin,
        task->end,
        task->mod
    };

    // отправляем задачу и получаем ответ
    if (SendAll(fd, packet, sizeof(packet)) &&
        ReceiveAll(fd, &task->result,
                   sizeof(task->result))) {
        task->ok = true;
    } else {
        fprintf(stderr, "Exchange error with %s:%d\n",
                task->server.ip, task->server.port);
    }

    close(fd);
    return NULL;
}

int main(int argc, char **argv) {
    uint64_t k = 0;
    uint64_t mod = 0;

    // проверяем наличие аргументов
    bool has_k = false;
    bool has_mod = false;

    const char *filename = NULL;

    // упростили разбор аргументов
    static struct option options[] = {
        {"k", required_argument, 0, 'k'},
        {"mod", required_argument, 0, 'm'},
        {"servers", required_argument, 0, 's'},
        {0, 0, 0, 0}
    };

    int opt;

    while ((opt = getopt_long(argc, argv, "",
                              options, NULL)) != -1) {
        if (opt == 'k')
            has_k = ConvertStringToUI64(optarg, &k);
        else if (opt == 'm')
            has_mod = ConvertStringToUI64(optarg, &mod);
        else if (opt == 's')
            filename = optarg;
        else
            return 1;
    }

    // проверка параметров клиента
    if (!has_k || !has_mod || mod == 0 || !filename) {
        fprintf(stderr,
                "Usage: %s --k 10 --mod 17 "
                "--servers servers.txt\n", argv[0]);
        return 1;
    }

    // открываем файл со списком серверов
    FILE *file = fopen(filename, "r");

    if (!file) {
        perror("fopen");
        return 1;
    }

    struct Server *servers = NULL;
    size_t count = 0;
    char line[512];

    // читаем IP и порт каждого сервера
    while (fgets(line, sizeof(line), file)) {
        struct Server server = {0};
        int port;
        char extra;

        // Формат строки: 127.0.0.1:20001
        if (sscanf(line, " %254[0-9.] : %d %c",
                   server.ip, &port, &extra) != 2 ||
            port < 1 || port > 65535) {
            fprintf(stderr, "Invalid server line: %s",
                    line);
            free(servers);
            fclose(file);
            return 1;
        }

        // расширяем массив серверов
        struct Server *new_servers =
            realloc(servers,
                    (count + 1) * sizeof(*servers));

        if (!new_servers) {
            perror("realloc");
            free(servers);
            fclose(file);
            return 1;
        }

        servers = new_servers;
        server.port = port;
        servers[count++] = server;
    }

    fclose(file);

    // проверка количества серверов
    if (count == 0 || count > 256) {
        fprintf(stderr,
                "Server count must be between 1 and 256\n");
        free(servers);
        return 1;
    }

    // задачи и потоки для серверов
    struct ServerTask *tasks =
        calloc(count, sizeof(*tasks));

    pthread_t *threads =
        calloc(count, sizeof(*threads));

    if (!tasks || !threads) {
        perror("calloc");
        free(servers);
        free(tasks);
        free(threads);
        return 1;
    }

    // делим числа от 1 до k между серверами
    uint64_t base = k / count;
    uint64_t extra = k % count;
    uint64_t current = 1;

    size_t created = 0;

    for (size_t i = 0; i < count; i++) {
        uint64_t len = base + (i < extra);

        tasks[i].server = servers[i];
        tasks[i].begin = current;
        tasks[i].end = len ? current + len - 1
                           : current - 1;
        tasks[i].mod = mod;

        current += len;

        // отдельный поток для каждого сервера
        if (pthread_create(&threads[i], NULL,
                           WorkWithServer, &tasks[i]) != 0) {
            fprintf(stderr, "pthread_create failed\n");
            break;
        }

        created++;
    }

    // собираем результаты всех серверов
    uint64_t answer = 1 % mod;
    bool success = (created == count);

    for (size_t i = 0; i < created; i++) {
        pthread_join(threads[i], NULL);

        if (!tasks[i].ok) {
            success = false;
        } else {
            answer = MultModulo(answer,
                                tasks[i].result, mod);
        }
    }

    // выводим один общий ответ
    if (success)
        printf("answer: %" PRIu64 "\n", answer);

    // освобождаем выделенную память
    free(servers);
    free(tasks);
    free(threads);

    return success ? 0 : 1;
}
