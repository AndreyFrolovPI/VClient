/**
 * @file main.cpp
 * @brief Запуск приложения и преобразование исключений в диагностику и код завершения.
 */
#include "Application.h"

#include <exception>
#include <iostream>

/**
 * @brief Передаёт управление приложению и обрабатывает стандартные исключения.
 * @param[in] argc Число аргументов с учётом имени программы.
 * @param[in,out] argv Аргументы, передаваемые в Application::run().
 * @retval 0 Программа вывела справку или сохранила результаты.
 * @retval 1 Возникло исключение. Сообщение об ошибке записано в stderr.
 */
int main(int argc, char* argv[]) {
    try {
        Application application;
        return application.run(argc, argv);
    } catch (const std::exception& error) {
        std::cerr << "Ошибка: " << error.what() << '\n';
        return 1;
    }
}
