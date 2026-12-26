/**
 * @file NetworkClient.h
 * @brief Соединение по TCP, аутентификация и двоичный обмен векторами.
 */
#pragma once

#include "Authenticator.h"
#include "DataReader.h"

#include <cstddef>
#include <netinet/in.h>

/**
 * @brief Владеет сокетом IPv4 и выполняет протокол одного сеанса.
 * @details Порядок вызовов задаёт Application::run(). После connect() и authenticate()
 * метод sendVectors() передаёт векторы и читает по одному ответу на каждый.
 * Метод receiveResults() передаёт накопленный набор вызывающему коду.
 * Деструктор закрывает сокет и при выходе по исключению.
 */
class NetworkClient {
public:
    /// @brief Создаёт клиент без открытого соединения и без результатов.
    NetworkClient() = default;

    /// @brief Закрывает сокет, если он ещё открыт.
    ~NetworkClient();

    /// @brief Копирование запрещено, так как сокетом владеет один объект.
    NetworkClient(const NetworkClient&) = delete;

    /// @brief Присваивание с копированием дескриптора запрещено.
    NetworkClient& operator=(const NetworkClient&) = delete;

    /**
     * @brief Закрывает прежнее соединение, очищает результаты и открывает новый TCP-сокет.
     * @details Для имени сервера перебирает доступные IPv4-адреса. Для операций
     * отправки и приёма задаёт тайм-аут 10 секунд на системный вызов.
     * @param[in] address IPv4-адрес или имя узла.
     * @param[in] port Порт сервера в порядке байтов хоста, от 1 до 65535.
     * @throws std::runtime_error Ошибка разрешения имени, создания или настройки
     * сокета либо подключения к серверу.
     */
    void connect(const std::string& address, std::uint16_t port);

    /**
     * @brief Передаёт логин, принимает SALT16, отправляет хеш и проверяет ответ сервера.
     * @pre Соединение установлено методом connect().
     * @param[in] login Идентификатор пользователя без перевода строки.
     * @param[in] password Пароль для локального вычисления хеша.
     * @param[in] auth Объект, вычисляющий ответ по протоколу варианта 16.
     * @throws std::invalid_argument Сервер прислал соль недопустимого формата.
     * @throws std::runtime_error Сервер вернул ERR или неизвестный ответ,
     * произошла ошибка обмена либо вычисления хеша.
     * @post Получен ответ OK. Можно начинать передачу двоичных данных.
     * @see Authenticator::generateHash()
     */
    void authenticate(const std::string& login, const std::string& password,
                      const Authenticator& auth);

    /**
     * @brief Отправляет число векторов и поочерёдно обменивает каждый вектор на один ответ.
     * @pre Сервер подтвердил аутентификацию. Набор и каждый вектор непусты.
     * @param[in] vectors Векторы в порядке чтения из входного файла.
     * @details Для каждого вектора передаёт длину и элементы. Прежде чем перейти
     * к следующему вектору, принимает ровно один результат типа int32_t.
     * @throws std::length_error Количество векторов или длина вектора не помещается в uint32_t.
     * @throws std::runtime_error Не удалось передать данные или получить полный ответ.
     * @post При успехе число накопленных ответов совпадает с числом векторов.
     * @see receiveResults()
     */
    void sendVectors(const Vectors& vectors);

    /**
     * @brief Перемещает накопленные ответы из клиента в возвращаемый вектор.
     * @pre Метод sendVectors() успешно завершил обмен.
     * @return Ответы сервера в порядке поступления.
     * @note Чтение из сокета завершено в sendVectors(). Получать один набор
     * результатов следует один раз.
     */
    std::vector<std::int32_t> receiveResults();

    /// @brief Закрывает сокет, сохраняя ответы. Повторный вызов безопасен.
    void disconnect() noexcept;

private:
    int socketFd = -1; ///< Дескриптор TCP-сокета. Значение −1 означает, что сокет закрыт.
    sockaddr_in serverAddr{}; ///< IPv4-адрес и порт сервера в сетевом порядке байтов.
    std::vector<std::int32_t> results; ///< Ответы на уже переданные векторы текущего сеанса.

    /**
     * @brief Передаёт блок целиком, повторяя отправку оставшихся байтов.
     * @param[in] data Указатель на начало отправляемого блока.
     * @param[in] bytes Размер блока в байтах.
     * @throws std::runtime_error Передача прервалась до отправки всего блока.
     */
    void sendAll(const void* data, std::size_t bytes);

    /**
     * @brief Собирает полный блок из одного или нескольких чтений сокета.
     * @param[out] data Буфер ёмкостью не менее запрошенного числа байтов.
     * @param[in] bytes Точное количество ожидаемых байтов.
     * @throws std::runtime_error Сервер закрыл соединение или чтение завершилось ошибкой.
     */
    void receiveAll(void* data, std::size_t bytes);

    /**
     * @brief Принимает текстовое поле фиксированной длины через receiveAll().
     * @param[in] length Число байтов поля протокола.
     * @return Строка из полученных байтов без добавления разделителей.
     * @throws std::runtime_error Не удалось прочитать поле полностью.
     */
    std::string receiveText(std::size_t length);
};
