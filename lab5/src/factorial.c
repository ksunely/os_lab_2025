
#include <getopt.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    int start;
    int end;
    int mod;
} ThreadData;

long long result = 1;
pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;

void *calculate(void *arg) {
    ThreadData *data = (ThreadData *)arg;
    long long local = 1;

    for (int i = data->start; i <= data->end; i++) {
        local = (local * i) % data->mod;
    }

    pthread_mutex_lock(&mutex);
    result = (result * local) % data->mod;
    pthread_mutex_unlock(&mutex);

    return NULL;
}

int main(int argc, char *argv[]) {
    int k = -1, pnum = 0, mod = 0;

    struct option options[] = {
        {"pnum", required_argument, NULL, 'p'},
        {"mod", required_argument, NULL, 'm'},
        {NULL, 0, NULL, 0}
    };

    int opt;
    while ((opt = getopt_long(argc, argv, "k:", options, NULL)) != -1) {
        switch (opt) {
            case 'k': k = atoi(optarg); break;
            case 'p': pnum = atoi(optarg); break;
            case 'm': mod = atoi(optarg); break;
            default: return 1;
        }
    }

    if (k < 0 || pnum <= 0 || mod <= 0) {
        printf("Invalid arguments\n");
        return 1;
    }

    pthread_t *threads = malloc(pnum * sizeof(pthread_t));
    ThreadData *data = malloc(pnum * sizeof(ThreadData));

    if (threads == NULL || data == NULL) {
        printf("Memory allocation error\n");
        free(threads);
        free(data);
        return 1;
    }

    result = 1 % mod;

    for (int i = 0; i < pnum; i++) {
        data[i].start = 1 + (long long)k * i / pnum;
        data[i].end = (long long)k * (i + 1) / pnum;
        data[i].mod = mod;

        if (pthread_create(&threads[i], NULL, calculate, &data[i]) != 0) {
            printf("Thread creation error\n");
            return 1;
        }
    }

    for (int i = 0; i < pnum; i++) {
        pthread_join(threads[i], NULL);
    }

    printf("Result: %lld\n", result);

    pthread_mutex_destroy(&mutex);
    free(threads);
    free(data);

    return 0;
}
