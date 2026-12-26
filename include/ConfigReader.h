/**
 * @file ConfigReader.h
 * @brief Чтение учётных данных из текстового файла.
 */
#pragma once

#include "Credentials.h"

/**
 * @brief Читает конфигурацию в формате `LOGIN:PASSWORD`.
 * @details Разделителем служит первое двоеточие. Остальные двоеточия и пробелы
 * сохраняются в данных. Допускаются окончания строки LF, CRLF и конец файла.
 */
class ConfigReader {
public:
    /**
     * @brief Сохраняет путь к конфигурации. Файл открывается при вызове read().
     * @param[in] path Имя файла или путь к нему.
     */
    explicit ConfigReader(const std::string& path);

    /**
     * @brief Проверяет, что в файле ровно одна строка с двумя непустыми полями.
     * @return Учётные данные без символов окончания строки.
     * @throws std::runtime_error Файл недоступен, пуст, содержит несколько строк,
     * нулевой байт, пустое поле или строку без разделителя.
     */
    Credentials read() const;

private:
    std::string filePath; ///< Путь к файлу с учётными данными.
};
