/**
 * @file Authenticator.h
 * @brief Формирование ответа на соль сервера по протоколу варианта 16.
 */
#pragma once

#include <string>

/**
 * @brief Вычисляет ответ клиента на запрос аутентификации с помощью OpenSSL.
 * @details Соль формирует сервер. Клиент использует её текстовое представление
 * целиком, сохраняя ведущие нули.
 */
class Authenticator {
public:
    /**
     * @brief Вычисляет SHA-224 от последовательности байтов соли и пароля без разделителя.
     * @param[in] salt Ровно 16 шестнадцатеричных цифр из диапазонов 0–9 и A–F.
     * @param[in] password Пароль пользователя из конфигурационного файла.
     * @return 56 шестнадцатеричных символов верхнего регистра, по два на каждый байт хеша.
     * @throws std::invalid_argument Длина соли или набор символов нарушает формат SALT16.
     * @throws std::runtime_error Библиотека OpenSSL не смогла вычислить хеш.
     * @see NetworkClient::authenticate()
     */
    std::string generateHash(const std::string& salt, const std::string& password) const;
};
