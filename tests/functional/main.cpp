#include "stand.h"

#include <cstdint>
#include <iostream>
#include <sstream>
#include <vector>

namespace {
using namespace stand;
using Numbers = std::vector<std::int32_t>;
using Vectors = std::vector<Numbers>;

// Формат учебного сервера Linux x86-64. Каждое поле содержит 4 байта.
std::string word(std::uint32_t value) {
    std::string bytes;
    for (int i = 0; i < 4; ++i) {
        bytes.push_back(static_cast<char>(value & 255));
        value >>= 8;
    }
    return bytes;
}

std::string block(const Numbers& values) {
    std::string bytes;
    bytes.reserve(values.size() * 4);
    for (auto number : values) {
        bytes += word(number);
    }
    return bytes;
}

std::string inputFile(const Vectors& vectors) {
    std::string bytes = word(vectors.size());
    for (const auto& values : vectors) {
        bytes += word(values.size());
        bytes += block(values);
    }
    return bytes;
}

enum class Mode {
    Normal, Split, Delayed, NewSalt, PortClosed, LoginDenied, HashDenied,
    LostSalt, UnknownReply, LostResult, NoConnection
};

// Две фиксированные соли и ожидаемые ответы для вымышленного пользователя.
// На стороне стенда нет вызовов Authenticator или иных функций клиента.
const std::string credentials = "student:course-16!\n";
const std::string salt1 = "E19AD74C60B8512F";
const std::string salt2 = "2FA6CE013BE9407D";
const std::string hash1 = "D7D5864C1189BD4943B0216424E98CDB06E3ADCB5A5F48F4CE85D67A";
const std::string hash2 = "4E3B4C16BBB3A7A5028664D76BE899E32D8CA8297025D0ED5D6D0F67";

void exchange(const LocalServer& server, Mode mode, const Vectors& vectors,
              const Numbers& answers) {
    Peer peer(server);
    peer.expect("student", "LOGIN");
    if (mode == Mode::LoginDenied) {
        peer.sendReply("ERR");
        peer.endSession();
        return;
    }
    if (mode == Mode::LostSalt) {
        peer.sendReply(salt1.substr(0, 7));
        return; // Обрываем сеанс в середине сообщения.
    }

    const bool split = mode == Mode::Split;
    if (mode == Mode::Delayed) peer.expectPause();
    peer.sendReply(mode == Mode::NewSalt ? salt2 : salt1, split);
    peer.expect(mode == Mode::NewSalt ? hash2 : hash1, "HASH");
    if (mode == Mode::HashDenied || mode == Mode::UnknownReply) {
        peer.sendReply(mode == Mode::HashDenied ? "ERR" : "NO");
        peer.endSession();
        return;
    }

    if (mode == Mode::Delayed) peer.expectPause();
    peer.sendReply("OK", split);
    peer.expect(word(vectors.size()), "N");
    for (std::size_t i = 0; i < vectors.size(); ++i) {
        peer.expect(word(vectors[i].size()), "S");
        peer.expect(block(vectors[i]), "элементы вектора " + std::to_string(i + 1));
        if (mode == Mode::Delayed) peer.expectPause();
        const auto result = word(answers.at(i));
        if (mode == Mode::LostResult && i == 1) {
            peer.sendReply(result.substr(0, 2));
            return; // Второй ответ обрывается после 2 из 4 байт.
        }
        peer.sendReply(result, split);
    }
    peer.endSession();
}

// Общие предусловия. В каждом тесте создаётся новый объект и отдельный каталог.
struct Session {
    Workspace dir;
    Vectors vectors = {{9, -2}, {3, 5, 6}, {-3, 2}};
    Numbers answers = {7, 14, -1};
    std::string output = "result.bin";
    std::ostringstream actual;

    Session() {
        save(dir.path / "user.conf", credentials);
        prepareInput();
    }

    void prepareInput() const {
        save(dir.path / "input.bin", inputFile(vectors));
    }

    void run(Mode mode, std::string error = "") {
        const auto destination = dir.path / output;
        const bool existed = fs::exists(destination);
        const auto previous = existed ? load(destination) : "";
        const bool hasInput = fs::exists(dir.path / "input.bin");
        LocalServer server(mode != Mode::PortClosed);
        ClientProcess client(dir.path, server.port, output);

        if (mode != Mode::PortClosed && mode != Mode::NoConnection) {
            exchange(server, mode, vectors, answers);
        }
        const int code = client.finish();
        const auto diagnostic = load(dir.path / "stderr.txt");
        const auto printed = load(dir.path / "stdout.txt");
        check(printed.empty(), "Клиент вывел данные в stdout");
        check(diagnostic.find("course-16!") == std::string::npos, "Пароль попал в диагностику");
        if (mode != Mode::PortClosed) {
            check(!server.hasConnection(), "Обнаружено незапланированное подключение");
        }

        check(load(dir.path / "user.conf") == credentials, "Повреждён файл учётных данных");
        check(fs::exists(dir.path / "input.bin") == hasInput, "Изменилось наличие входного файла");
        if (hasInput) {
            check(load(dir.path / "input.bin") == inputFile(vectors), "Изменён входной файл");
        }
        actual << "Код " << code << ". ";
        if (error.empty()) {
            check(code == 0 && diagnostic.empty(), "Сеанс не завершён успешно: " + diagnostic);
            const auto saved = load(destination);
            check(saved == word(answers.size()) + block(answers),
                  "Содержимое файла не совпадает с ответами сервера");
            actual << "Файл " << output << " (" << saved.size() << " байт), N = "
                   << answers.size() << ". Ответы";
            for (auto value : answers) actual << ' ' << value;
            actual << ".\n";
        } else {
            check(code == 1, "Ожидался код 1, получен " + std::to_string(code));
            check(diagnostic.find(error) != std::string::npos,
                  "Ожидалась ошибка «" + error + "», получено: " + diagnostic);
            if (mode == Mode::PortClosed) {
                check(diagnostic.find("127.0.0.1:" + server.port) != std::string::npos,
                      "В сообщении отсутствуют адрес и порт");
            }
            check(existed == fs::exists(destination), "Изменилось наличие выходного файла");
            if (existed) {
                check(load(destination) == previous, "Изменён прежний файл при ошибке");
            }
            actual << (existed ? "Прежний файл сохранён. " : "Выходной файл не создан. ")
                   << diagnostic;
        }
    }
};

struct Test {
    const char* name;
    void (*run)(Session&);
};

const Test cases[] = {
    {"Полный сеанс для трёх векторов", [](Session& s) {
        s.run(Mode::Normal);
    }},
    {"Соль, OK и результаты поступают по частям", [](Session& s) {
        s.run(Mode::Split);
    }},
    {"Ожидание ответа перед следующим запросом", [](Session& s) {
        // Ответы специально не равны суммам. Вычисления выполняет удалённая сторона.
        s.answers = {-401, 57, 8102};
        s.run(Mode::Delayed);
    }},
    {"Передача блока размером 1 МиБ", [](Session& s) {
        s.vectors = {Numbers(262144, 1)};
        s.vectors.front().back() = -2;
        s.answers = {262141};
        s.prepareInput();
        s.run(Mode::Normal);
    }},
    {"Повторный запуск с новой солью и новым набором данных", [](Session& s) {
        s.run(Mode::Normal);
        s.vectors = {{33, -10}};
        s.answers = {23};
        s.prepareInput();
        s.run(Mode::NewSalt);
    }},
    {"Порт занят, но сервер не слушает", [](Session& s) {
        s.run(Mode::PortClosed, "не удалось установить соединение");
    }},
    {"Сервер отклонил логин до выдачи соли", [](Session& s) {
        s.run(Mode::LoginDenied, "сервер отклонил логин (ERR)");
    }},
    {"Сервер отклонил ответ после получения хеша", [](Session& s) {
        s.run(Mode::HashDenied, "ошибка аутентификации (ERR)");
    }},
    {"Соединение оборвалось при получении соли", [](Session& s) {
        s.run(Mode::LostSalt, "сервер закрыл соединение");
    }},
    {"Сервер прислал NO вместо OK или ERR", [](Session& s) {
        s.run(Mode::UnknownReply, "ожидалось OK или ERR");
    }},
    {"Обрыв второго ответа при наличии прежнего результата", [](Session& s) {
        save(s.dir.path / s.output, word(1) + word(745));
        s.run(Mode::LostResult, "получено 2 из 4 байт");
    }},
    {"После полного обмена недоступен каталог назначения", [](Session& s) {
        s.output = "missing/result.bin";
        s.run(Mode::Normal, "не удалось создать файл для записи");
    }},
    {"Выходной путь связан с входным файлом жёсткой ссылкой", [](Session& s) {
        fs::create_hard_link(s.dir.path / "input.bin", s.dir.path / s.output);
        s.run(Mode::NoConnection, "выходной файл совпадает");
        check(fs::equivalent(s.dir.path / "input.bin", s.dir.path / s.output),
              "Заменена жёсткая ссылка");
    }},
    {"Выходной путь ссылается на конфигурацию", [](Session& s) {
        fs::create_symlink("user.conf", s.dir.path / s.output);
        s.run(Mode::NoConnection, "выходной файл совпадает");
        check(fs::read_symlink(s.dir.path / s.output) == "user.conf", "Заменена ссылка");
    }},
    {"Исходный файл исчез до запуска клиента", [](Session& s) {
        fs::remove(s.dir.path / "input.bin");
        s.run(Mode::NoConnection, "не удалось открыть входной файл");
    }}
};
} // namespace

int main() {
    std::ofstream log("build/functional.log");
    if (!log) {
        std::cerr << "Не удалось создать build/functional.log\n";
        return 2;
    }
    std::size_t passed = 0;
    for (std::size_t i = 0; i < std::size(cases); ++i) {
        const auto& test = cases[i];
        const auto title = std::string("F") + (i < 9 ? "0" : "") +
                           std::to_string(i + 1) + "  " + test.name;
        std::cout << title << " ... " << std::flush;
        log << title << '\n';
        try {
            Session session;
            test.run(session);
            ++passed;
            std::cout << "OK\n";
            log << session.actual.str() << "Итог — пройден\n\n";
        } catch (const std::exception& e) {
            std::cout << "ОШИБКА: " << e.what() << '\n';
            log << "Итог — ошибка. " << e.what() << "\n\n";
        }
    }
    const std::string summary = "Пройдено " + std::to_string(passed) + " из " +
        std::to_string(std::size(cases)) + ". Ошибок: " + std::to_string(std::size(cases) - passed);
    std::cout << summary << '\n';
    log << summary << '\n';
    log.close();
    if (!log) return 2;
    return passed == std::size(cases) ? 0 : 1;
}
