// A small HTTP server for this computer only: one thread, every reply closes the connection.
#pragma once

#ifdef _WIN32
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
using Socket = SOCKET;
#else
#include <arpa/inet.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
using Socket = int;
inline int closesocket(Socket s) { return close(s); }
#endif

#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

struct WebRequest {
    std::string method, path, query, body;
    std::map<std::string, std::string> headers; // names in lower case
};
struct WebReply {
    int status = 200;
    std::string body;
    std::map<std::string, std::string> headers{{"Content-Type", "application/json; charset=utf-8"}, {"Cache-Control", "no-store"}};
};

class WebServer {
public:
    using Handler = std::function<WebReply(const WebRequest&)>;

    WebServer() {
#ifdef _WIN32
        WSADATA data;
        WSAStartup(MAKEWORD(2, 2), &data);
#endif
    }
    void listen(const std::string& address, uint16_t port, Handler handler) {
        const Socket s = socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in at{};
        at.sin_family = AF_INET;
        at.sin_port = htons(port);
        inet_pton(AF_INET, address.c_str(), &at.sin_addr);
#ifndef _WIN32
        const int yes = 1;
        setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
#endif
        if (bind(s, reinterpret_cast<sockaddr*>(&at), sizeof(at)) != 0 || ::listen(s, 16) != 0)
            throw std::runtime_error("порт " + address + ":" + std::to_string(port) + " занят: симулятор уже запущен?");
        doors_.push_back({s, std::move(handler)});
    }
    // Waits for requests at most `ms` milliseconds and answers those that have arrived completely.
    void poll(int ms) {
        fd_set ready;
        FD_ZERO(&ready);
        Socket top = 0;
        const auto watch = [&](Socket s) {
            FD_SET(s, &ready);
            top = std::max(top, s);
        };
        for (const auto& d : doors_) watch(d.socket);
        for (const auto& g : guests_) watch(g.socket);
        timeval wait{0, ms * 1000};
        if (select(static_cast<int>(top + 1), &ready, nullptr, nullptr, &wait) <= 0) return;
        for (size_t k = 0; k < guests_.size();) {
            if (FD_ISSET(guests_[k].socket, &ready) && !serve(guests_[k])) {
                closesocket(guests_[k].socket);
                guests_.erase(guests_.begin() + static_cast<long>(k));
            } else {
                ++k;
            }
        }
        for (size_t d = 0; d < doors_.size(); ++d) {
            if (!FD_ISSET(doors_[d].socket, &ready)) continue;
            const Socket s = accept(doors_[d].socket, nullptr, nullptr);
            if (s == static_cast<Socket>(-1)) continue;
            if (guests_.size() < 40) guests_.push_back({s, d, {}});
            else closesocket(s);
        }
    }

private:
    struct Door {
        Socket socket;
        Handler handler;
    };
    struct Guest {
        Socket socket;
        size_t door;
        std::string text;
    };

    // Returns true while more of the request is expected.
    bool serve(Guest& g) {
        char part[8192];
        const int n = static_cast<int>(recv(g.socket, part, sizeof(part), 0));
        if (n <= 0) return false;
        g.text.append(part, static_cast<size_t>(n));
        const size_t end = g.text.find("\r\n\r\n");
        if (g.text.size() > 100000) return false;
        if (end == std::string::npos) return true;
        WebRequest in;
        size_t at = g.text.find("\r\n");
        const std::string first = g.text.substr(0, at);
        const size_t a = first.find(' '), b = first.find(' ', a + 1);
        if (a == std::string::npos || b == std::string::npos) return false;
        in.method = first.substr(0, a);
        in.path = first.substr(a + 1, b - a - 1);
        const size_t question = in.path.find('?');
        if (question != std::string::npos) {
            in.query = in.path.substr(question + 1);
            in.path.resize(question);
        }
        while (at < end) {
            const size_t next = g.text.find("\r\n", at + 2), colon = g.text.find(':', at + 2);
            if (colon < next) {
                std::string name = g.text.substr(at + 2, colon - at - 2);
                for (char& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                const size_t value = g.text.find_first_not_of(' ', colon + 1);
                in.headers[name] = g.text.substr(value, next - value);
            }
            at = next;
        }
        const size_t length = in.headers.count("content-length") ? std::strtoul(in.headers["content-length"].c_str(), nullptr, 10) : 0;
        if (g.text.size() < end + 4 + length) return true;
        in.body = g.text.substr(end + 4, length);

        const WebReply out = doors_[g.door].handler(in);
        std::string reply = "HTTP/1.1 " + std::to_string(out.status) + " .\r\nConnection: close\r\nContent-Length: " + std::to_string(out.body.size()) + "\r\n";
        for (const auto& [name, value] : out.headers) reply += name + ": " + value + "\r\n";
        reply += "\r\n" + out.body;
        for (size_t sent = 0; sent < reply.size();) {
            const int k = static_cast<int>(send(g.socket, reply.data() + sent, static_cast<int>(reply.size() - sent), 0));
            if (k <= 0) break;
            sent += static_cast<size_t>(k);
        }
#ifdef _WIN32
        shutdown(g.socket, SD_SEND);
#else
        shutdown(g.socket, SHUT_WR);
#endif
        return false;
    }

    std::vector<Door> doors_;
    std::vector<Guest> guests_;
};
