/**
 * @file DataReader.cpp
 * @brief Проверка размера двоичного файла и чтение векторов.
 */
#include "DataReader.h"

#include <fstream>
#include <stdexcept>
#include <utility>

DataReader::DataReader(const std::string& path) : fileName(path) {}

Vectors DataReader::read() const {
    std::ifstream file(fileName, std::ios::binary | std::ios::ate);
    const std::string where = "DataReader::read: " + fileName + ": ";
    if (!file) {
        throw std::runtime_error(where + "не удалось открыть входной файл");
    }
    const std::streamoff size = file.tellg();
    if (size < 4) {
        throw std::runtime_error(where + "нет полного поля N, размер файла " +
                                 std::to_string(size) + " байт");
    }
    file.seekg(0);
    std::uint32_t count = 0;
    file.read(reinterpret_cast<char*>(&count), sizeof(count));
    std::uint64_t left = size - sizeof(count);
    if (!file || count > left / sizeof(std::uint32_t)) {
        throw std::runtime_error(where + "недостаточно данных для N = " + std::to_string(count));
    }

    Vectors vectors;
    for (std::uint32_t i = 0; i < count; ++i) {
        std::uint32_t length = 0;
        file.read(reinterpret_cast<char*>(&length), sizeof(length));
        left -= sizeof(length);
        // Оставляем место под поля S всех следующих векторов.
        const std::uint64_t headers = (count - i - 1) * sizeof(length);
        const std::uint64_t bytes = std::uint64_t(length) * sizeof(std::int32_t);
        if (!file || headers + bytes > left) {
            throw std::runtime_error(where + "неполный вектор №" + std::to_string(i + 1) +
                                     ", S = " + std::to_string(length));
        }

        Vector values(length);
        if (length > 0) {
            file.read(reinterpret_cast<char*>(values.data()), bytes);
            if (!file) {
                throw std::runtime_error(where + "ошибка чтения вектора №" + std::to_string(i + 1));
            }
        }
        left -= bytes;
        vectors.push_back(std::move(values));
    }
    if (left != 0) {
        throw std::runtime_error(where + "лишние байты в конце файла: " + std::to_string(left));
    }
    return vectors;
}
