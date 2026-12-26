/**
 * @file Authenticator.cpp
 * @brief Проверка SALT16 и вычисление SHA-224 через OpenSSL EVP.
 */
#include "Authenticator.h"

#include <openssl/evp.h>
#include <stdexcept>

std::string Authenticator::generateHash(const std::string& salt,
                                        const std::string& password) const {
    if (salt.size() != 16 || salt.find_first_not_of("0123456789ABCDEF") != std::string::npos) {
        throw std::invalid_argument("Authenticator::generateHash: неверная строка SALT16, "
                                    "длина " + std::to_string(salt.size()));
    }

    // Соль берём как текст, сохраняя все ведущие нули.
    const std::string message = salt + password;
    unsigned char digest[EVP_MAX_MD_SIZE];
    unsigned int length = 0;
    if (EVP_Digest(message.data(), message.size(), digest, &length, EVP_sha224(), nullptr) != 1) {
        throw std::runtime_error("Authenticator::generateHash: ошибка вычисления SHA-224");
    }

    // Каждый байт хеша даёт две шестнадцатеричные цифры.
    const char digits[] = "0123456789ABCDEF";
    std::string hash;
    hash.reserve(length * 2);
    for (unsigned int i = 0; i < length; ++i) {
        hash += digits[digest[i] >> 4];
        hash += digits[digest[i] & 15];
    }
    return hash;
}
