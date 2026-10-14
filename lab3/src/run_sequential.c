#include <stdio.h>
#include <unistd.h>
#include <sys/wait.h>
#include <stdlib.h>

int main() {
    pid_t pid = fork();

    if (pid < 0) {
        perror("fork");
        return 1;
    }

    if (pid == 0) {
        // Дочерний процесс запускает sequential_min_max
        execl("./sequential_min_max",
              "sequential_min_max", "42", "100", (char *)NULL);

        perror("execl");
        _exit(1);
    }

    // Родительский процесс ждёт завершения дочернего
    waitpid(pid, NULL, 0);

    return 0;
}