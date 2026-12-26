#include "runner.h"
#include "Authenticator.h"
#include "ConfigReader.h"
#include "DataReader.h"
#include "DataWriter.h"
#include "UserInterface.h"

#include <cstdint>
#include <fstream>
#include <iterator>
#include <limits>
#include <sstream>
#include <vector>

namespace {

// Формируем изменяемый argv с завершающим nullptr, как при запуске из терминала.
bool parse(UserInterface& ui, std::vector<std::string> args) {
    std::vector<char*> argv;
    for (auto& arg : args) {
        argv.push_back(arg.data());
    }
    argv.push_back(nullptr);
    return ui.parse(static_cast<int>(args.size()), argv.data());
}

void writeConfig(const std::string& line) {
    std::ofstream file("user.conf", std::ios::binary);
    file << line;
    file.close();
    assert(file.good());
}

// Небольшие двоичные файлы формируем независимо от проверяемых классов.
void writeWords(const std::vector<std::int32_t>& words) {
    std::ofstream file("input.bin", std::ios::binary);
    for (const auto word : words) {
        file.write(reinterpret_cast<const char*>(&word), sizeof(word));
    }
    file.close();
    assert(file.good());
}

// 01–07. UserInterface

void helpWithoutArgs() {
    UserInterface ui;
    assert(!parse(ui, {"client"}));
    std::ostringstream output;
    auto* previous = std::cout.rdbuf(output.rdbuf());
    ui.showHelp();
    std::cout.rdbuf(previous);
    assert(output.str().find("--help") != std::string::npos);
    assert(output.str().find("--address") != std::string::npos);
}

void helpOptions() {
    UserInterface ui;
    assert(!parse(ui, {"client", "-h"}));
    assert(!parse(ui, {"client", "--help"}));
    assert(!parse(ui, {"client", "-h", "-a", "localhost"}));
    assert(!parse(ui, {"client", "-a", "localhost", "--help"}));
}

void shortOptionsWithDefaults() {
    UserInterface ui;
    assert(parse(ui, {"client", "-i", "in.bin", "-o", "out.bin", "-a", "localhost"}));
    const auto p = ui.getParams();
    assert(p.serverAddress == "localhost");
    assert(p.inputFile == "in.bin" && p.outputFile == "out.bin");
    assert(p.serverPort == 33333);
    assert(p.configFile == std::string(std::getenv("HOME")) + "/.config/vclient.conf");
}

void longOptionsWithPort() {
    UserInterface ui;
    assert(parse(ui, {"client", "--port", "65535", "--config", "my.conf",
                      "--address", "127.0.0.1", "--output", "out.bin", "--input", "in.bin"}));
    const auto p = ui.getParams();
    assert(p.serverPort == 65535 && p.configFile == "my.conf");
    assert(p.serverAddress == "127.0.0.1");
    assert(p.inputFile == "in.bin" && p.outputFile == "out.bin");
}

void missingRequiredOption() {
    UserInterface ui;
    expectError<std::invalid_argument>([&] {
        parse(ui, {"client", "-i", "in.bin", "-o", "out.bin"});
    }, "-a");
    expectError<std::invalid_argument>([&] {
        parse(ui, {"client", "-a", "localhost", "-o", "out.bin"});
    }, "-i");
    expectError<std::invalid_argument>([&] {
        parse(ui, {"client", "-a", "localhost", "-i", "in.bin"});
    }, "-o");
}

void unknownOption() {
    UserInterface ui;
    expectError<std::invalid_argument>([&] {
        parse(ui, {"client", "-a", "localhost", "-i", "in.bin", "-o", "out.bin", "--wrong"});
    }, "--wrong");
}

void invalidPort() {
    UserInterface ui;
    for (const std::string port : {"0", "-1", "65536", "80abc"}) {
        expectError<std::invalid_argument>([&] {
            parse(ui, {"client", "-a", "localhost", "-i", "in.bin", "-o", "out.bin", "-p", port});
        }, "порт '" + port + "'");
    }
}

// 08–11. ConfigReader

void readCredentials() {
    writeConfig("student:abc:123\r\n");
    const auto data = ConfigReader("user.conf").read();
    assert(data.login == "student");
    assert(data.password == "abc:123");
}

void missingConfig() {
    expectError<std::runtime_error>([] {
        ConfigReader("missing.conf").read();
    }, "missing.conf");
}

void invalidCredentials() {
    for (const auto* line : {"student", ":secret", "student:"}) {
        writeConfig(line);
        expectError<std::runtime_error>([] {
            ConfigReader("user.conf").read();
        }, "LOGIN:PASSWORD");
    }
}

void extraConfigLine() {
    writeConfig("student:first\nanother:second\n");
    expectError<std::runtime_error>([] {
        ConfigReader("user.conf").read();
    }, "одна строка");
}

// 12–18. DataReader

void readSignedVectors() {
    constexpr auto low = std::numeric_limits<std::int32_t>::min();
    constexpr auto high = std::numeric_limits<std::int32_t>::max();
    writeWords({3, 3, low, 0, high, 1, -7, 2, 4, 5});
    const Vectors expected = {{low, 0, high}, {-7}, {4, 5}};
    assert(DataReader("input.bin").read() == expected);
}

void zeroCount() {
    writeWords({0});
    assert(DataReader("input.bin").read().empty());
}

void zeroLengths() {
    writeWords({3, 0, 0, 0});
    const Vectors expected = {{}, {}, {}};
    assert(DataReader("input.bin").read() == expected);
}

void missingCount() {
    writeWords({});
    expectError<std::runtime_error>([] {
        DataReader("input.bin").read();
    }, "нет полного поля N");
}

void missingVectorHeader() {
    // Объявлены два вектора, но после N есть только одно поле S.
    writeWords({2, 0});
    expectError<std::runtime_error>([] {
        DataReader("input.bin").read();
    }, "N = 2");
}

void truncatedVector() {
    // В первом векторе всё верно, во втором вместо трёх значений записаны два.
    writeWords({2, 1, 42, 3, 10, 20});
    expectError<std::runtime_error>([] {
        DataReader("input.bin").read();
    }, "вектор №2, S = 3");
}

void trailingBytes() {
    writeWords({1, 2, 10, 20, 99});
    expectError<std::runtime_error>([] {
        DataReader("input.bin").read();
    }, "лишние байты в конце файла: 4");
}

// 19–21. DataWriter

void writeResults() {
    DataWriter("out.bin").write({15, -5, 0, 11});
    std::ifstream file("out.bin", std::ios::binary);
    std::uint32_t count = 0;
    file.read(reinterpret_cast<char*>(&count), sizeof(count));
    assert(file && count == 4);
    for (const std::int32_t expected : {15, -5, 0, 11}) {
        std::int32_t value = 0;
        file.read(reinterpret_cast<char*>(&value), sizeof(value));
        assert(file && value == expected);
    }
    assert(file.peek() == std::char_traits<char>::eof() && !file.bad());
}

void replaceWithEmptyResults() {
    std::ofstream("out.bin") << "previous data";
    assert(std::filesystem::file_size("out.bin") > 4);
    DataWriter("out.bin").write({});
    assert(std::filesystem::file_size("out.bin") == 4);
    std::ifstream file("out.bin", std::ios::binary);
    std::uint32_t count = 1;
    file.read(reinterpret_cast<char*>(&count), sizeof(count));
    assert(file && count == 0);
}

void rejectDirectory() {
    std::filesystem::create_directory("folder");
    expectError<std::runtime_error>([] {
        DataWriter("folder").write({42});
    }, "обычный файл");
    assert(std::filesystem::is_directory("folder"));
}

// 22–25. Authenticator. Эталонные хеши заранее вычислены командой openssl dgst -sha224.

void hashWithLeadingZeros() {
    const auto hash = Authenticator().generateHash("0000000000000123", "test");
    assert(hash == "910FFC0A056C0AC91BEEF05345840348B83D13434CD012989CF7C9D0");
}

void hashWithLetters() {
    const auto hash = Authenticator().generateHash("ABCDEF0123456789", "pass:42!");
    assert(hash == "487F81619B5233F51F259505158ED9E05D5909D774E837770EBD4887");
}

void invalidSaltLength() {
    for (const auto* salt : {"000000000000000", "00000000000000000"}) {
        expectError<std::invalid_argument>([&] {
            Authenticator().generateHash(salt, "test");
        }, "SALT16");
    }
}

void invalidSaltCharacter() {
    for (const auto* salt : {"0123456789ABCDEG", "0123456789ABCDEf"}) {
        expectError<std::invalid_argument>([&] {
            Authenticator().generateHash(salt, "test");
        }, "SALT16");
    }
}

const TestCase tests[] = {
    {"UserInterface — справка без аргументов", helpWithoutArgs},
    {"UserInterface — ключи -h и --help", helpOptions},
    {"UserInterface — короткие ключи и значения по умолчанию", shortOptionsWithDefaults},
    {"UserInterface — длинные ключи и порт 65535", longOptionsWithPort},
    {"UserInterface — пропущен обязательный ключ", missingRequiredOption},
    {"UserInterface — неизвестный ключ", unknownOption},
    {"UserInterface — некорректный порт", invalidPort},
    {"ConfigReader — пароль с двоеточием и окончание строки CRLF", readCredentials},
    {"ConfigReader — файл отсутствует", missingConfig},
    {"ConfigReader — нарушен формат LOGIN:PASSWORD", invalidCredentials},
    {"ConfigReader — вторая строка в файле", extraConfigLine},
    {"DataReader — векторы разной длины и границы int32_t", readSignedVectors},
    {"DataReader — ноль векторов", zeroCount},
    {"DataReader — три пустых вектора", zeroLengths},
    {"DataReader — пустой файл без N", missingCount},
    {"DataReader — отсутствует поле S", missingVectorHeader},
    {"DataReader — неполный второй вектор", truncatedVector},
    {"DataReader — лишние байты после векторов", trailingBytes},
    {"DataWriter — количество, значения и порядок результатов", writeResults},
    {"DataWriter — замена старого файла пустым набором", replaceWithEmptyResults},
    {"DataWriter — каталог вместо файла", rejectDirectory},
    {"Authenticator — SHA-224 с ведущими нулями соли", hashWithLeadingZeros},
    {"Authenticator — SHA-224 с буквами в соли и спецсимволами в пароле", hashWithLetters},
    {"Authenticator — неверная длина соли", invalidSaltLength},
    {"Authenticator — недопустимые символы соли", invalidSaltCharacter},
};
static_assert(std::size(tests) == 25, "В наборе должно быть 25 тестов");

} // namespace

int main() {
    std::size_t passed = 0;
    for (std::size_t i = 0; i < std::size(tests); ++i) {
        std::cout << i + 1 << ". " << tests[i].name << " ... " << std::flush;
        try {
            if (runOne(tests[i])) {
                ++passed;
                std::cout << "OK\n";
            } else {
                std::cout << "ОШИБКА\n";
            }
        } catch (const std::exception& e) {
            std::cout << "ОШИБКА: " << e.what() << '\n';
        }
    }
    std::cout << "Пройдено " << passed << " из " << std::size(tests)
              << ". Ошибок: " << std::size(tests) - passed << '\n';
    return passed == std::size(tests) ? 0 : 1;
}
