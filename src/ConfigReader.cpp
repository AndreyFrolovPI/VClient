/**
 * @file ConfigReader.cpp
 * @brief Разбор строки с логином и паролем из файла конфигурации.
 */
#include "ConfigReader.h"

#include <fstream>
#include <stdexcept>

ConfigReader::ConfigReader(const std::string& path) : filePath(path) {}

Credentials ConfigReader::read() const {
    std::ifstream file(filePath);
    const std::string where = "ConfigReader::read: " + filePath + ": ";
    if (!file) {
        throw std::runtime_error(where + "не удалось открыть конфигурационный файл");
    }

    std::string line;
    if (!std::getline(file, line)) {
        throw std::runtime_error(where + "пустой файл или ошибка чтения");
    }
    if (!line.empty() && line.back() == '\r') {
        line.pop_back(); // Поддержка окончания строки Windows.
    }

    // Двоеточия внутри пароля сохраняются. Пароль не попадает в диагностику.
    auto separator = line.find(':');
    if (separator == std::string::npos || separator == 0 || separator + 1 == line.size() ||
        line.find('\0') != std::string::npos || file.peek() != EOF || file.bad()) {
        throw std::runtime_error(where + "ожидается одна строка LOGIN:PASSWORD");
    }
    return {line.substr(0, separator), line.substr(separator + 1)};
}
