/**
 * @file Application.cpp
 * @brief Проверка входных данных, управление сеансом и передача ответов на запись.
 */
#include "Application.h"
#include "Authenticator.h"
#include "ConfigReader.h"
#include "DataReader.h"
#include "DataWriter.h"
#include "NetworkClient.h"
#include "UserInterface.h"

#include <filesystem>
#include <stdexcept>

int Application::run(int argc, char* argv[]) {
    UserInterface interface;
    if (!interface.parse(argc, argv)) {
        interface.showHelp();
        return 0;
    }
    params = interface.getParams();

    ConfigReader config(params.configFile);
    Credentials credentials = config.read();
    DataReader reader(params.inputFile);
    Vectors vectors = reader.read();

    // Файл с нулевым счётчиком читается, но учебный сервер такой запрос отвергает.
    if (vectors.empty()) {
        throw std::runtime_error("Application::run: " + params.inputFile +
                                 ", N = 0, серверу нужен хотя бы один вектор");
    }
    for (std::size_t i = 0; i < vectors.size(); ++i) {
        if (vectors[i].empty()) {
            throw std::runtime_error("Application::run: " + params.inputFile +
                                     ", вектор №" + std::to_string(i + 1) +
                                     ", S = 0, сервер не принимает пустые векторы");
        }
    }

    // Не затираем исходные данные или пароль, даже если указана ссылка на файл.
    namespace fs = std::filesystem;
    if (fs::exists(params.outputFile) &&
        (fs::equivalent(params.outputFile, params.inputFile) ||
         fs::equivalent(params.outputFile, params.configFile))) {
        throw std::runtime_error("Application::run: выходной файл совпадает с исходным "
                                 "или конфигурационным файлом: " + params.outputFile);
    }

    Authenticator auth;
    NetworkClient client;
    client.connect(params.serverAddress, params.serverPort);
    client.authenticate(credentials.login, credentials.password, auth);
    client.sendVectors(vectors);
    auto results = client.receiveResults();
    client.disconnect();

    DataWriter writer(params.outputFile);
    writer.write(results);
    return 0;
}
