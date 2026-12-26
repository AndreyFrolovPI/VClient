/**
 * @file UserInterface.cpp
 * @brief Разбор параметров с помощью getopt_long и вывод справки.
 */
#include "UserInterface.h"

#include <charconv>
#include <cstdlib>
#include <getopt.h>
#include <iostream>
#include <stdexcept>

/// @brief Вспомогательные функции разбора параметров командной строки.
namespace {
/**
 * @brief Проверяет десятичную запись номера порта от 1 до 65535.
 * @param[in] value Текстовое значение ключа -p или --port.
 * @return Номер порта в порядке байтов хоста.
 * @throws std::invalid_argument Строка пуста, содержит посторонние символы
 * или задаёт число вне допустимого диапазона.
 */
std::uint16_t parsePort(const std::string& value) {
    unsigned port = 0;
    const char* end = value.data() + value.size();
    auto result = std::from_chars(value.data(), end, port);
    if (result.ec != std::errc{} || result.ptr != end || port == 0 || port > 65535) {
        throw std::invalid_argument("UserInterface::parse: порт '" + value +
                                    "' должен быть целым числом от 1 до 65535");
    }
    return static_cast<std::uint16_t>(port);
}
}

bool UserInterface::parse(int argc, char* argv[]) {
    params = Params{};
    if (argc == 1) {
        return false;
    }

    const option options[] = {
        {"address", required_argument, nullptr, 'a'},
        {"port",    required_argument, nullptr, 'p'},
        {"input",   required_argument, nullptr, 'i'},
        {"output",  required_argument, nullptr, 'o'},
        {"config",  required_argument, nullptr, 'c'},
        {"help",    no_argument,       nullptr, 'h'},
        {nullptr,   0,                 nullptr,  0 }
    };

    optind = 0;  // Повторный запуск парсера в Linux.
    opterr = 0;  // Собственные сообщения об ошибках.
    std::string used;
    int key;
    while ((key = getopt_long(argc, argv, ":a:p:i:o:c:h", options, nullptr)) != -1) {
        if (key == 'h') {
            return false;
        }
        if (key == '?' || key == ':') {
            std::string optionName = argv[optind - 1];
            throw std::invalid_argument("UserInterface::parse: " + optionName +
                (key == ':' ? " — не задано значение" : " — неизвестный параметр"));
        }
        char name = static_cast<char>(key);
        if (used.find(name) != std::string::npos) {
            throw std::invalid_argument(std::string("UserInterface::parse: повтор параметра -") + name);
        }
        used += name;
        if (!optarg || !*optarg) {
            throw std::invalid_argument(std::string("UserInterface::parse: пустое значение -") + name);
        }
        switch (key) {
            case 'a': params.serverAddress = optarg; break;
            case 'p': params.serverPort = parsePort(optarg); break;
            case 'i': params.inputFile = optarg; break;
            case 'o': params.outputFile = optarg; break;
            case 'c': params.configFile = optarg; break;
        }
    }

    if (optind < argc) {
        throw std::invalid_argument(std::string("UserInterface::parse: лишний аргумент ") + argv[optind]);
    }
    for (char name : std::string("aio")) {
        if (used.find(name) == std::string::npos) {
            throw std::invalid_argument(std::string("UserInterface::parse: отсутствует обязательный параметр -")
                                        + name + ". Для справки укажите -h");
        }
    }
    if (params.configFile.empty()) {
        const char* home = std::getenv("HOME");
        if (!home || !*home) {
            throw std::runtime_error("UserInterface::parse: HOME не задан, укажите файл через -c");
        }
        params.configFile = std::string(home) + "/.config/vclient.conf";
    }
    return true;
}

Params UserInterface::getParams() const {
    return params;
}

void UserInterface::showHelp() const {
    std::cout <<
        "Сетевой клиент. Вариант 16\n"
        "Запуск: ./client -a АДРЕС -i ВХОД -o ВЫХОД [-p ПОРТ] [-c ФАЙЛ]\n\n"
        "Обязательные параметры:\n"
        "  -a, --address   IPv4-адрес или имя сервера\n"
        "  -i, --input     двоичный файл векторов int32_t\n"
        "  -o, --output    двоичный файл результатов\n\n"
        "Дополнительные параметры:\n"
        "  -p, --port      порт сервера (по умолчанию 33333)\n"
        "  -c, --config    файл LOGIN:PASSWORD (по умолчанию ~/.config/vclient.conf)\n"
        "  -h, --help      показать справку и выйти\n\n"
        "Пример: ./client -a 127.0.0.1 -i input.bin -o result.bin -c vclient.conf\n";
}
