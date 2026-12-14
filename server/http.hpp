#pragma once
// Minimal single-threaded HTTP/1.1 server (one request per connection).
// Enough for a local demo; not meant to face the internet.
#include <cstring>
#include <fstream>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>

#include "api.hpp"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
using socket_t = SOCKET;
inline void close_socket(socket_t s) { closesocket(s); }
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using socket_t = int;
inline void close_socket(socket_t s) { close(s); }
constexpr socket_t INVALID_SOCKET = -1;
#endif

namespace treelogic::server {

constexpr std::size_t kMaxBody = 200 * 1024 * 1024;  // 8192x8192 RGB image

inline std::string status_text(int status) {
    switch (status) {
        case 200: return "OK";
        case 400: return "Bad Request";
        case 404: return "Not Found";
        case 413: return "Payload Too Large";
        default: return "Internal Server Error";
    }
}

// Splits "/path?a=1&b=2" into the path and its query parameters.
inline void parse_target(const std::string& target, Request& req) {
    auto q = target.find('?');
    req.path = target.substr(0, q);
    if (q == std::string::npos) return;
    std::istringstream params(target.substr(q + 1));
    std::string pair;
    while (std::getline(params, pair, '&')) {
        auto eq = pair.find('=');
        if (eq != std::string::npos) req.query[pair.substr(0, eq)] = pair.substr(eq + 1);
    }
}

inline bool send_all(socket_t s, const std::string& data) {
    std::size_t sent = 0;
    while (sent < data.size()) {
        auto chunk = static_cast<int>(std::min<std::size_t>(data.size() - sent, 1 << 20));
        int n = send(s, data.data() + sent, chunk, 0);
        if (n <= 0) return false;
        sent += static_cast<std::size_t>(n);
    }
    return true;
}

inline void send_response(socket_t s, const Response& res) {
    std::ostringstream head;
    head << "HTTP/1.1 " << res.status << ' ' << status_text(res.status) << "\r\n"
         << "Content-Type: " << res.content_type << "\r\n"
         << "Content-Length: " << res.body.size() << "\r\n"
         << "Cache-Control: no-store\r\nConnection: close\r\n\r\n";
    if (send_all(s, head.str())) send_all(s, res.body);
}

// Reads one request. Returns false if the connection broke or was malformed.
inline bool read_request(socket_t s, Request& req, Response& early_error) {
    std::string data;
    char buffer[65536];
    std::size_t header_end;
    while ((header_end = data.find("\r\n\r\n")) == std::string::npos) {
        int n = recv(s, buffer, sizeof buffer, 0);
        if (n <= 0 || data.size() > 64 * 1024) return false;
        data.append(buffer, static_cast<std::size_t>(n));
    }

    std::istringstream head(data.substr(0, header_end));
    std::string target, version, line;
    head >> req.method >> target >> version;
    parse_target(target, req);

    std::size_t length = 0;
    std::getline(head, line);
    while (std::getline(head, line)) {
        auto colon = line.find(':');
        if (colon == std::string::npos) continue;
        std::string name = line.substr(0, colon);
        for (auto& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (name == "content-length") length = std::stoull(line.substr(colon + 1));
    }
    if (length > kMaxBody) {
        early_error = error(413, "request body too large");
        return false;
    }

    req.body = data.substr(header_end + 4);
    while (req.body.size() < length) {
        int n = recv(s, buffer, sizeof buffer, 0);
        if (n <= 0) return false;
        req.body.append(buffer, static_cast<std::size_t>(n));
    }
    req.body.resize(length);
    return true;
}

// Serves the web UI files; everything under /api/ goes to the Api.
class Server {
public:
    Server(std::string web_dir) : web_dir_(std::move(web_dir)) {}

    Response route(const Request& req) {
        if (req.path.rfind("/api/", 0) == 0) return api_.handle(req);
        // Only these fixed files are served, so no path can escape web_dir_.
        static const std::map<std::string, std::pair<std::string, std::string>> files = {
            {"/", {"index.html", "text/html; charset=utf-8"}},
            {"/index.html", {"index.html", "text/html; charset=utf-8"}},
            {"/app.js", {"app.js", "text/javascript; charset=utf-8"}},
            {"/style.css", {"style.css", "text/css; charset=utf-8"}},
        };
        auto it = files.find(req.path);
        if (it == files.end() || req.method != "GET") return error(404, "not found");
        std::ifstream file(web_dir_ + "/" + it->second.first, std::ios::binary);
        if (!file) return error(404, "web file missing: " + it->second.first);
        std::ostringstream content;
        content << file.rdbuf();
        return {200, it->second.second, content.str()};
    }

    int run(const char* host, unsigned short port) {
#ifdef _WIN32
        WSADATA wsa;
        WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
        socket_t listener = socket(AF_INET, SOCK_STREAM, 0);
        int yes = 1;
        setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes), sizeof yes);
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(port);
        inet_pton(AF_INET, host, &addr.sin_addr);
        if (bind(listener, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0 || listen(listener, 16) != 0) {
            std::cerr << "cannot listen on " << host << ":" << port << "\n";
            return 1;
        }
        std::cout << "TreeLogic demo running at http://" << host << ":" << port << "/\n" << std::flush;

        while (true) {
            socket_t client = accept(listener, nullptr, nullptr);
            if (client == INVALID_SOCKET) continue;
            Request req;
            Response early_error;
            early_error.status = 0;
            if (read_request(client, req, early_error)) send_response(client, route(req));
            else if (early_error.status) send_response(client, early_error);
            close_socket(client);
        }
    }

private:
    std::string web_dir_;
    Api api_;
};

}  // namespace treelogic::server
