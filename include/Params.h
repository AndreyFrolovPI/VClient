/**
 * @file Params.h
 * @brief Параметры подключения и пути к файлам клиента.
 */
#pragma once

#include <cstdint>
#include <string>

/**
 * @brief Настройки одного запуска, сформированные методом UserInterface::parse().
 * @details Порт задан при создании структуры. Путь к конфигурации по умолчанию
 * определяется при разборе аргументов по переменной окружения HOME.
 */
struct Params {
    std::string serverAddress;        ///< IPv4-адрес или имя сервера, ключ -a.
    std::uint16_t serverPort = 33333; ///< Порт TCP от 1 до 65535, ключ -p.
    std::string inputFile;            ///< Путь к двоичному файлу векторов, ключ -i.
    std::string outputFile;           ///< Путь к двоичному файлу результатов, ключ -o.
    std::string configFile;           ///< Путь к файлу учётных данных, ключ -c.
};
