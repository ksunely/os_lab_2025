#ifndef COMMON_H
#define COMMON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Общая функция умножения по модулю
uint64_t MultModulo(uint64_t a, uint64_t b, uint64_t mod);

// Общие функции для передачи данных по TCP
bool SendAll(int fd, const void *buffer, size_t size);
bool ReceiveAll(int fd, void *buffer, size_t size);

#endif
