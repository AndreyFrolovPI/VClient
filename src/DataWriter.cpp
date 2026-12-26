/**
 * @file DataWriter.cpp
 * @brief Запись двоичных результатов через временный файл в целевом каталоге.
 */
#include "DataWriter.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <limits>
#include <stdexcept>
#include <unistd.h>

DataWriter::DataWriter(const std::string& path) : fileName(path) {}

void DataWriter::write(const std::vector<std::int32_t>& results) const {
    const std::string where = "DataWriter::write: " + fileName + ": ";
    if (results.size() > std::numeric_limits<std::uint32_t>::max()) {
        throw std::length_error(where + "слишком много результатов");
    }

    // Записываем во временный файл рядом с целевым, чтобы в случае ошибки
    // не потерять предыдущие результаты и не оставить частично записанный файл.
    namespace fs = std::filesystem;
    auto status = fs::symlink_status(fileName);
    if (fs::exists(status) && !fs::is_regular_file(status)) {
        throw std::runtime_error(where + "укажите обычный файл для записи");
    }
    std::string temp = fileName + ".XXXXXX";
    int fd = mkstemp(temp.data());
    if (fd < 0) {
        throw std::runtime_error(where + "не удалось создать файл для записи");
    }
    std::FILE* file = fdopen(fd, "wb");
    if (!file) {
        ::close(fd);
        std::remove(temp.c_str());
        throw std::runtime_error(where + "не удалось открыть поток записи");
    }

    const auto count = static_cast<std::uint32_t>(results.size());
    bool ok = std::fwrite(&count, sizeof(count), 1, file) == 1;
    if (ok && count != 0) {
        ok = std::fwrite(results.data(), sizeof(std::int32_t), count, file) == count;
    }
    if (std::fclose(file) != 0 || !ok || std::rename(temp.c_str(), fileName.c_str()) != 0) {
        std::remove(temp.c_str());
        throw std::runtime_error(where + "ошибка сохранения " + std::to_string(count) +
                                 " результатов");
    }
}
