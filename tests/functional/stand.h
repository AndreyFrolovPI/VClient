#pragma once

// Стенд не подключает заголовки клиента и не использует его классы.
#include <arpa/inet.h>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <netinet/tcp.h>
#include <poll.h>
#include <stdexcept>
#include <string>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

namespace stand {
namespace fs = std::filesystem;

inline void check(bool valid, const std::string& reason) {
    if (!valid) {
        throw std::runtime_error(reason);
    }
}

inline void save(const fs::path& path, const std::string& bytes) {
    std::ofstream file(path, std::ios::binary);
    file.write(bytes.data(), bytes.size());
    file.close();
    check(file.good(), "Не удалось подготовить " + path.string());
}

inline std::string load(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    check(file.good(), "Не удалось открыть " + path.string());
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

// Каждому сценарию выделяется отдельный каталог. Клиент запускается внутри него.
struct Workspace {
    fs::path path;
    Workspace() {
        char pattern[] = "/tmp/vclient-functional-XXXXXX";
        check(mkdtemp(pattern) != nullptr, "Не удалось создать временный каталог");
        path = pattern;
    }
    ~Workspace() {
        std::error_code ignored;
        fs::remove_all(path, ignored);
    }
    Workspace(const Workspace&) = delete;
    Workspace& operator=(const Workspace&) = delete;
};

class ClientProcess {
    pid_t pid;
public:
    ClientProcess(const fs::path& dir, const std::string& port, const std::string& out) {
        const auto client = fs::absolute("client");
        pid = fork();
        check(pid >= 0, "Ошибка fork");
        if (pid == 0) {
            // Отдельные потоки позволяют проверять вывод и диагностику независимо.
            if (chdir(dir.c_str()) != 0 || !freopen("/dev/null", "r", stdin) ||
                !freopen("stdout.txt", "w", stdout) || !freopen("stderr.txt", "w", stderr)) {
                std::_Exit(126);
            }
            alarm(8);
            execl(client.c_str(), "./client", "-a", "127.0.0.1", "-p", port.c_str(),
                  "-i", "input.bin", "-o", out.c_str(), "-c", "user.conf",
                  static_cast<char*>(nullptr));
            std::_Exit(127);
        }
    }

    int finish() {
        int status = 0;
        pid_t finished;
        do {
            finished = waitpid(pid, &status, 0);
        } while (finished < 0 && errno == EINTR);
        check(finished == pid, "Не удалось получить статус клиента");
        pid = -1;
        check(WIFEXITED(status), "Клиент завершён сигналом или превысил 8 секунд");
        return WEXITSTATUS(status);
    }

    // Если проверка на стороне сервера не прошла, не оставляем дочерний процесс.
    ~ClientProcess() {
        if (pid > 0) {
            kill(pid, SIGKILL);
            while (waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {}
        }
    }
    ClientProcess(const ClientProcess&) = delete;
    ClientProcess& operator=(const ClientProcess&) = delete;
};

struct Socket {
    int fd;
    explicit Socket(int value) : fd(value) {
        check(fd >= 0, "Не удалось открыть TCP-сокет");
    }
    ~Socket() { close(fd); }
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;

    bool ready(int milliseconds) const {
        pollfd event{fd, POLLIN, 0};
        int count = poll(&event, 1, milliseconds);
        check(count >= 0, "Ошибка poll");
        return count != 0;
    }
};

// Порт выбирает ОС. Не используем 33333 и не принимаем внешние подключения.
class LocalServer {
    Socket listener{socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0)};
public:
    std::string port;

    explicit LocalServer(bool listenEnabled) {
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        socklen_t size = sizeof(address);
        check(bind(listener.fd, reinterpret_cast<sockaddr*>(&address), size) == 0,
              "Не удалось занять локальный порт");
        check(getsockname(listener.fd, reinterpret_cast<sockaddr*>(&address), &size) == 0,
              "Не удалось узнать номер порта");
        port = std::to_string(ntohs(address.sin_port));
        if (listenEnabled) {
            check(listen(listener.fd, 1) == 0, "Ошибка listen");
        }
    }

    int acceptClient() const {
        check(listener.ready(3000), "Клиент не подключился за 3 секунды");
        return accept(listener.fd, nullptr, nullptr);
    }

    bool hasConnection() const {
        return listener.ready(0);
    }
};

class Peer {
    Socket connection;
public:
    explicit Peer(const LocalServer& server) : connection(server.acceptClient()) {
        int immediate = 1;
        check(setsockopt(connection.fd, IPPROTO_TCP, TCP_NODELAY, &immediate, sizeof(immediate)) == 0,
              "Не удалось отключить задержку коротких отправок");
        timeval limit{3, 0};
        check(setsockopt(connection.fd, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof(limit)) == 0 &&
              setsockopt(connection.fd, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof(limit)) == 0,
              "Не удалось установить тайм-аут обмена");
    }

    void expect(const std::string& expected, const std::string& field) const {
        std::string received(expected.size(), '\0');
        const auto n = recv(connection.fd, received.data(), received.size(), MSG_WAITALL);
        check(n == static_cast<ssize_t>(expected.size()) && received == expected,
              "Неверные или неполные данные поля " + field);
    }

    // Стенд отправляет короткие ответы. В режиме дробления — по одному байту.
    void sendReply(const std::string& bytes, bool split = false) const {
        std::size_t offset = 0;
        while (offset < bytes.size()) {
            const auto length = split ? 1 : bytes.size() - offset;
            const auto n = send(connection.fd, bytes.data() + offset, length, MSG_NOSIGNAL);
            check(n > 0, "Не удалось отправить ответ клиенту");
            offset += n;
            if (split && offset < bytes.size()) {
                usleep(10000);
            }
        }
    }

    void expectPause() const {
        check(!connection.ready(100), "Клиент продолжил передачу до ответа сервера");
    }

    void endSession() const {
        // После последнего ответа клиент должен сам закрыть соединение.
        char byte;
        check(recv(connection.fd, &byte, 1, 0) == 0,
              "Ожидалось закрытие соединения без дополнительных данных");
    }
};
} // namespace stand
