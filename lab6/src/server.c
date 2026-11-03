#include "common.h"
#include <inttypes.h>    
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>      
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <getopt.h>
#include <netinet/in.h>
#include <sys/socket.h>

// добавили поле для результата потока
struct FactorialArgs {
    uint64_t begin;
    uint64_t end;
    uint64_t mod;
    uint64_t result;
};

// // умножение через 128-битный промежуточный результат,
// // чтобы избежать переполнения в исходной реализации
// uint64_t MultModulo(uint64_t a, uint64_t b, uint64_t mod) {
//     return (uint64_t)((__uint128_t)a * b % mod);
// }

// реализовали вычисление произведения на диапазоне
uint64_t Factorial(const struct FactorialArgs *args) {
    uint64_t ans = 1 % args->mod;

    for (uint64_t i = args->begin; i <= args->end; i++) {
        ans = MultModulo(ans, i, args->mod);

        // защита от переполнения счётчика
        if (i == UINT64_MAX)
            break;
    }

    return ans;
}

// результат сохраняем в структуру,
// а не преобразуем число в указатель
void *ThreadFactorial(void *ptr) {
    struct FactorialArgs *args = ptr;

    args->result = Factorial(args);

    return NULL;
}

// // получаем все байты сообщения.
// // Один recv() не гарантирует получение всего сообщения.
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

// // отправляем все байты сообщения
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

int main(int argc, char **argv) {
    int port = 0;
    int tnum = 0;

    // упростили обработку аргументов
    static struct option options[] = {
        {"port", required_argument, 0, 'p'},
        {"tnum", required_argument, 0, 't'},
        {0, 0, 0, 0}
    };

    int opt;

    while ((opt = getopt_long(argc, argv, "",
                              options, NULL)) != -1) {
        if (opt == 'p')
            port = atoi(optarg);
        else if (opt == 't')
            tnum = atoi(optarg);
        else
            return 1;
    }

    // добавили проверку аргументов
    if (port < 1 || port > 65535 ||
        tnum < 1 || tnum > 256) {
        fprintf(stderr,
                "Usage: %s --port 20001 --tnum 4\n",
                argv[0]);
        return 1;
    }

    int server_fd = socket(AF_INET, SOCK_STREAM, 0);

    if (server_fd < 0) {
        perror("socket");
        return 1;
    }

   
    int enabled = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR,
               &enabled, sizeof(enabled));

    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_port = htons((uint16_t)port);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);


    if (bind(server_fd, (struct sockaddr *)&addr,
             sizeof(addr)) < 0 ||
        listen(server_fd, 128) < 0) {
        perror("bind/listen");
        close(server_fd);
        return 1;
    }

    printf("Server listening at %d\n", port);
    fflush(stdout);


    while (true) {
        int client_fd = accept(server_fd, NULL, NULL);

        if (client_fd < 0) {
            perror("accept");
            continue;
        }

        // принимаем три числа через ReceiveAll
        uint64_t task[3];

        if (!ReceiveAll(client_fd, task, sizeof(task))) {
            close(client_fd);
            continue;
        }

        uint64_t begin = task[0];
        uint64_t end = task[1];
        uint64_t mod = task[2];

        // проверяем модуль
        if (mod == 0) {
            fprintf(stderr, "Invalid task\n");
            close(client_fd);
            continue;
        }


        pthread_t threads[tnum];

        // аргументы для каждого потока
        struct FactorialArgs args[tnum];

        // определяем количество чисел
        uint64_t count = (begin <= end)
                         ? end - begin + 1 : 0;

        // распределяем числа между потоками
        uint64_t base = count / (uint64_t)tnum;
        uint64_t extra = count % (uint64_t)tnum;

        uint64_t current = begin;
        int created = 0;

        for (int i = 0; i < tnum; i++) {
            uint64_t len = base + ((uint64_t)i < extra);

            args[i].begin = current;
            args[i].end = len ? current + len - 1
                              : current - 1;
            args[i].mod = mod;
            args[i].result = 1 % mod;

            current += len;

            if (pthread_create(&threads[i], NULL,
                               ThreadFactorial, &args[i]) != 0) {
                fprintf(stderr, "pthread_create failed\n");
                break;
            }

            created++;
        }

        // собираем результаты потоков
        uint64_t total = 1 % mod;

        for (int i = 0; i < created; i++) {
            pthread_join(threads[i], NULL);

            total = MultModulo(total,
                               args[i].result, mod);
        }

        // отправляем итог клиенту
        if (created == tnum) {
            printf("Received [%" PRIu64 ", %" PRIu64
                   "] mod %" PRIu64
                   "; result=%" PRIu64 "\n",
                   begin, end, mod, total);

            SendAll(client_fd, &total, sizeof(total));
        }

        close(client_fd);
    }
}
