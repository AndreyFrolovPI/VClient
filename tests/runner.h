#pragma once

#include <cassert>
#include <cerrno>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <sys/wait.h>
#include <unistd.h>

#ifdef NDEBUG
#error "Для модульных тестов нужно включить assert. Используйте make test."
#endif

struct TestCase {
    const char* name;
    void (*run)();
};

// Проверяем и тип исключения, и причину ошибки. Другая ошибка не считается успехом.
template<class Error, class Function>
void expectError(Function action, const std::string& reason) {
    try {
        action();
    } catch (const Error& e) {
        if (std::string(e.what()).find(reason) == std::string::npos) {
            throw std::runtime_error(std::string("Другая причина ошибки: ") + e.what());
        }
        return;
    }
    throw std::runtime_error("Не возникла ожидаемая ошибка: " + reason);
}

// Каждый тест работает в своём процессе и временном каталоге.
// Если assert завершит процесс, остальные тесты всё равно запустятся.
inline bool runOne(const TestCase& test) {
    char dir[] = "/tmp/vclient-test-XXXXXX";
    if (mkdtemp(dir) == nullptr) {
        throw std::runtime_error("Не удалось создать временный каталог");
    }

    const pid_t pid = fork();
    if (pid == 0) {
        try {
            std::filesystem::current_path(dir);
            if (setenv("HOME", dir, 1) != 0) {
                throw std::runtime_error("Не удалось задать HOME для теста");
            }
            test.run();
            std::_Exit(0);
        } catch (const std::exception& e) {
            std::cerr << e.what() << '\n';
            std::_Exit(1);
        }
    }

    int status = 0;
    pid_t finished = -1;
    if (pid > 0) {
        do {
            finished = waitpid(pid, &status, 0);
        } while (finished == -1 && errno == EINTR);
    }
    std::filesystem::remove_all(dir);
    if (finished < 0) {
        throw std::runtime_error("Не удалось запустить тест или получить его статус");
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}
