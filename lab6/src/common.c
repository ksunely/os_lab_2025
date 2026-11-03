#include "common.h"
#include <sys/socket.h>

uint64_t MultModulo(uint64_t a, uint64_t b, uint64_t mod) {
    return (uint64_t)((__uint128_t)a * b % mod);
}

bool SendAll(int fd, const void *buffer, size_t size) {
    size_t sent = 0;

    while (sent < size) {
        ssize_t n = send(fd, (const char *)buffer + sent,
                         size - sent, 0);

        if (n <= 0)
            return false;

        sent += (size_t)n;
    }

    return true;
}

bool ReceiveAll(int fd, void *buffer, size_t size) {
    size_t received = 0;

    while (received < size) {
        ssize_t n = recv(fd, (char *)buffer + received,
                         size - received, 0);

        if (n <= 0)
            return false;

        received += (size_t)n;
    }

    return true;
}
