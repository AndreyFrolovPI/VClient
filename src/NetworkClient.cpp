/**
 * @file NetworkClient.cpp
 * @brief Реализация текстовой и двоичной частей протокола поверх TCP.
 */
#include "NetworkClient.h"

#include <cerrno>
#include <cstring>
#include <limits>
#include <netdb.h>
#include <stdexcept>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include <utility>

NetworkClient::~NetworkClient() {
    disconnect();
}

void NetworkClient::disconnect() noexcept {
    if (socketFd != -1) {
        ::close(socketFd);
        socketFd = -1;
    }
}

void NetworkClient::connect(const std::string& address, std::uint16_t port) {
    disconnect();
    results.clear();
    const std::string where = "NetworkClient::connect: " + address + ":" +
                              std::to_string(port) + ": ";
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* addresses = nullptr;
    int status = getaddrinfo(address.c_str(), nullptr, &hints, &addresses);
    if (status != 0) {
        throw std::runtime_error(where + "ошибка адреса: " + gai_strerror(status));
    }

    int lastError = 0;
    for (auto* item = addresses; item != nullptr; item = item->ai_next) {
        serverAddr = *reinterpret_cast<sockaddr_in*>(item->ai_addr);
        serverAddr.sin_port = htons(port);
        socketFd = ::socket(AF_INET, SOCK_STREAM, 0);
        if (socketFd < 0) {
            lastError = errno;
            break;
        }

        // Не ждать бесконечно, если сервер перестал отвечать.
        timeval timeout{10, 0};
        if (setsockopt(socketFd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) == 0 &&
            setsockopt(socketFd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) == 0 &&
            ::connect(socketFd, reinterpret_cast<sockaddr*>(&serverAddr), sizeof(serverAddr)) == 0) {
            break;
        }
        lastError = errno;
        disconnect();
    }
    freeaddrinfo(addresses);
    if (socketFd == -1) {
        throw std::runtime_error(where + "не удалось установить соединение: " +
                                 std::strerror(lastError));
    }
}

// TCP может отправить или вернуть только часть запрошенного блока.
void NetworkClient::sendAll(const void* data, std::size_t bytes) {
    const char* buffer = static_cast<const char*>(data);
    std::size_t sent = 0;
    while (sent < bytes) {
        ssize_t n = ::send(socketFd, buffer + sent, bytes - sent, MSG_NOSIGNAL);
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n <= 0) {
            std::string reason = n == 0 ? "соединение закрыто" : std::strerror(errno);
            throw std::runtime_error("NetworkClient::sendAll: отправлено " +
                std::to_string(sent) + " из " + std::to_string(bytes) + " байт: " + reason);
        }
        sent += n;
    }
}

void NetworkClient::receiveAll(void* data, std::size_t bytes) {
    char* buffer = static_cast<char*>(data);
    std::size_t received = 0;
    while (received < bytes) {
        ssize_t n = ::recv(socketFd, buffer + received, bytes - received, 0);
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n <= 0) {
            std::string reason = n == 0 ? "сервер закрыл соединение" : std::strerror(errno);
            throw std::runtime_error("NetworkClient::receiveAll: получено " +
                std::to_string(received) + " из " + std::to_string(bytes) + " байт: " + reason);
        }
        received += n;
    }
}

std::string NetworkClient::receiveText(std::size_t length) {
    std::string text(length, '\0');
    receiveAll(text.data(), length);
    return text;
}

void NetworkClient::authenticate(const std::string& login, const std::string& password,
                                 const Authenticator& auth) {
    const std::string where = "NetworkClient::authenticate: логин '" + login + "': ";
    sendAll(login.data(), login.size());

    // Первые 3 байта — либо ERR, либо начало строки из 16 цифр.
    std::string salt = receiveText(3);
    if (salt == "ERR") {
        throw std::runtime_error(where + "сервер отклонил логин (ERR)");
    }
    salt += receiveText(13);
    const std::string hash = auth.generateHash(salt, password);
    sendAll(hash.data(), hash.size());

    // OK имеет длину 2 байта, ERR — 3 байта. Переводов строки в протоколе нет.
    std::string reply = receiveText(2);
    if (reply == "ER") {
        reply += receiveText(1);
    }
    if (reply == "ERR") {
        throw std::runtime_error(where + "ошибка аутентификации (ERR)");
    }
    if (reply != "OK") {
        throw std::runtime_error(where + "неверный ответ, ожидалось OK или ERR");
    }
}

void NetworkClient::sendVectors(const Vectors& vectors) {
    if (vectors.size() > std::numeric_limits<std::uint32_t>::max()) {
        throw std::length_error("NetworkClient::sendVectors: N превышает диапазон uint32_t");
    }
    results.clear();
    const auto count = static_cast<std::uint32_t>(vectors.size());
    sendAll(&count, sizeof(count));

    for (const Vector& values : vectors) {
        if (values.size() > std::numeric_limits<std::uint32_t>::max()) {
            throw std::length_error("NetworkClient::sendVectors: S превышает диапазон uint32_t");
        }
        const auto size = static_cast<std::uint32_t>(values.size());
        sendAll(&size, sizeof(size));
        sendAll(values.data(), values.size() * sizeof(std::int32_t));

        // Следующий вектор разрешено передавать только после ответа на текущий.
        std::int32_t result = 0;
        receiveAll(&result, sizeof(result));
        results.push_back(result);
    }
}

std::vector<std::int32_t> NetworkClient::receiveResults() {
    return std::move(results);
}
