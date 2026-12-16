#ifndef SIMPLE_HTTPLIB_H
#define SIMPLE_HTTPLIB_H

/**
 * httplib.h (Lightweight Single-Header C++17 HTTP/1.1 Server)
 * -----------------------------------------------------------
 * Cross-platform embedded HTTP server using Winsock2 (Windows) or POSIX sockets (Linux/macOS).
 * Uses a select()-based multiplexing loop so:
 *  - Zero external libraries or threading-model dependencies (works with all MinGW/MSVC/GCC/Clang builds)
 *  - Zero data races on Simulator state (all route handlers execute cleanly on the server loop)
 *  - Speculative idle browser connections never stall active requests
 */

#ifdef _WIN32
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <winsock2.h>
    #include <ws2tcpip.h>
    #ifdef _MSC_VER
        #pragma comment(lib, "ws2_32.lib")
    #endif
    using SocketHandle = SOCKET;
    constexpr SocketHandle INVALID_SOCK = INVALID_SOCKET;
#else
    #include <arpa/inet.h>
    #include <netinet/in.h>
    #include <sys/select.h>
    #include <sys/socket.h>
    #include <unistd.h>
    using SocketHandle = int;
    constexpr SocketHandle INVALID_SOCK = -1;
#endif

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstring>
#include <functional>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace httplib {

struct Request {
    std::string method;
    std::string path;
    std::string query;
    std::map<std::string, std::string> headers; // lowercase keys
    std::map<std::string, std::string> params;  // decoded query params
    std::string body;

    bool has_param(const std::string& key) const {
        return params.find(key) != params.end();
    }

    std::string get_param_value(const std::string& key) const {
        auto it = params.find(key);
        return (it != params.end()) ? it->second : "";
    }

    std::string get_header_value(const std::string& key) const {
        std::string lower = key;
        std::transform(lower.begin(), lower.end(), lower.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        auto it = headers.find(lower);
        return (it != headers.end()) ? it->second : "";
    }
};

struct Response {
    int status = 200;
    std::string body;
    std::map<std::string, std::string> headers;

    void set_content(const std::string& content, const std::string& contentType) {
        body = content;
        headers["Content-Type"] = contentType;
    }

    void set_header(const std::string& key, const std::string& value) {
        headers[key] = value;
    }
};

using Handler = std::function<void(const Request&, Response&)>;

class Server {
private:
    std::map<std::string, Handler> getHandlers;
    std::map<std::string, Handler> postHandlers;
    bool running = false;

    struct ClientConnection {
        SocketHandle sock = INVALID_SOCK;
        std::string buffer;
        bool headersParsed = false;
        size_t headerEndPos = 0;
        size_t contentLength = 0;
        bool sentContinue = false;
        std::chrono::steady_clock::time_point lastActivity;
    };

    static void closeSocket(SocketHandle sock) {
        if (sock == INVALID_SOCK) return;
#ifdef _WIN32
        closesocket(sock);
#else
        close(sock);
#endif
    }

    static std::string toLower(const std::string& s) {
        std::string out = s;
        std::transform(out.begin(), out.end(), out.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return out;
    }

    static std::string trim(const std::string& s) {
        size_t start = 0;
        while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
            ++start;
        }
        size_t end = s.size();
        while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
            --end;
        }
        return s.substr(start, end - start);
    }

    static std::string urlDecode(const std::string& s) {
        std::string out;
        out.reserve(s.size());
        for (size_t i = 0; i < s.size(); ++i) {
            if (s[i] == '%' && i + 2 < s.size() &&
                std::isxdigit(static_cast<unsigned char>(s[i + 1])) &&
                std::isxdigit(static_cast<unsigned char>(s[i + 2]))) {
                int val = std::stoi(s.substr(i + 1, 2), nullptr, 16);
                out.push_back(static_cast<char>(val));
                i += 2;
            } else if (s[i] == '+') {
                out.push_back(' ');
            } else {
                out.push_back(s[i]);
            }
        }
        return out;
    }

    static void parseQueryString(const std::string& query, std::map<std::string, std::string>& params) {
        size_t pos = 0;
        while (pos < query.size()) {
            size_t amp = query.find('&', pos);
            if (amp == std::string::npos) amp = query.size();
            std::string pair = query.substr(pos, amp - pos);
            if (!pair.empty()) {
                size_t eq = pair.find('=');
                if (eq == std::string::npos) {
                    params[urlDecode(pair)] = "";
                } else {
                    params[urlDecode(pair.substr(0, eq))] = urlDecode(pair.substr(eq + 1));
                }
            }
            pos = amp + 1;
        }
    }

    static std::string statusText(int code) {
        switch (code) {
            case 200: return "OK";
            case 201: return "Created";
            case 204: return "No Content";
            case 400: return "Bad Request";
            case 404: return "Not Found";
            case 405: return "Method Not Allowed";
            case 500: return "Internal Server Error";
            default:  return "OK";
        }
    }

    static bool sendAll(SocketHandle sock, const std::string& data) {
        size_t totalSent = 0;
        while (totalSent < data.size()) {
            int chunk = static_cast<int>(std::min<size_t>(data.size() - totalSent, 65536));
            int sent = send(sock, data.data() + totalSent, chunk, 0);
            if (sent <= 0) {
                return false;
            }
            totalSent += static_cast<size_t>(sent);
        }
        return true;
    }

    static bool parseRequest(const std::string& raw, size_t headerEndPos, size_t contentLength, Request& req) {
        std::string headerPart = raw.substr(0, headerEndPos);
        std::istringstream iss(headerPart);
        std::string requestLine;
        if (!std::getline(iss, requestLine)) return false;
        if (!requestLine.empty() && requestLine.back() == '\r') requestLine.pop_back();

        std::istringstream rl(requestLine);
        std::string target;
        std::string version;
        if (!(rl >> req.method >> target >> version)) return false;

        size_t qPos = target.find('?');
        if (qPos != std::string::npos) {
            req.path = target.substr(0, qPos);
            req.query = target.substr(qPos + 1);
            parseQueryString(req.query, req.params);
        } else {
            req.path = target;
        }

        std::string line;
        while (std::getline(iss, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty()) continue;
            size_t colon = line.find(':');
            if (colon != std::string::npos) {
                std::string k = toLower(trim(line.substr(0, colon)));
                std::string v = trim(line.substr(colon + 1));
                req.headers[k] = v;
            }
        }

        size_t bodyStart = headerEndPos + 4;
        if (raw.size() >= bodyStart + contentLength) {
            req.body = raw.substr(bodyStart, contentLength);
        } else if (raw.size() > bodyStart) {
            req.body = raw.substr(bodyStart);
        }
        return true;
    }

    void dispatch(const Request& req, Response& res) {
        res.set_header("Access-Control-Allow-Origin", "*");
        res.set_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
        res.set_header("Access-Control-Allow-Headers", "Content-Type");
        res.set_header("Cache-Control", "no-store");

        if (req.method == "OPTIONS") {
            res.status = 204;
            return;
        }

        if (req.method == "GET") {
            auto it = getHandlers.find(req.path);
            if (it != getHandlers.end()) {
                it->second(req, res);
                return;
            }
        } else if (req.method == "POST") {
            auto it = postHandlers.find(req.path);
            if (it != postHandlers.end()) {
                it->second(req, res);
                return;
            }
        }

        res.status = 404;
        res.set_content("{\"error\":\"Endpoint not found\"}", "application/json; charset=utf-8");
    }

    void sendResponse(SocketHandle sock, const Response& res) {
        std::ostringstream oss;
        oss << "HTTP/1.1 " << res.status << " " << statusText(res.status) << "\r\n";
        for (const auto& kv : res.headers) {
            oss << kv.first << ": " << kv.second << "\r\n";
        }
        oss << "Content-Length: " << res.body.size() << "\r\n";
        oss << "Connection: close\r\n\r\n";
        std::string payload = oss.str() + res.body;
        sendAll(sock, payload);
    }

public:
    void Get(const std::string& path, Handler handler) {
        getHandlers[path] = std::move(handler);
    }

    void Post(const std::string& path, Handler handler) {
        postHandlers[path] = std::move(handler);
    }

    void stop() {
        running = false;
    }

    bool listen(const std::string& host, int port) {
#ifdef _WIN32
        WSADATA wsaData;
        if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
            std::cerr << "[HTTP] WSAStartup failed.\n";
            return false;
        }
#endif

        SocketHandle serverSock = socket(AF_INET, SOCK_STREAM, 0);
        if (serverSock == INVALID_SOCK) {
            std::cerr << "[HTTP] Failed to create socket.\n";
#ifdef _WIN32
            WSACleanup();
#endif
            return false;
        }

        int opt = 1;
        setsockopt(serverSock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(static_cast<unsigned short>(port));
        if (host == "0.0.0.0" || host.empty()) {
            addr.sin_addr.s_addr = INADDR_ANY;
        } else {
            addr.sin_addr.s_addr = inet_addr(host.c_str());
        }

        if (bind(serverSock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
            std::cerr << "[HTTP] Failed to bind to " << host << ":" << port
                      << " (port may already be in use).\n";
            closeSocket(serverSock);
#ifdef _WIN32
            WSACleanup();
#endif
            return false;
        }

        if (::listen(serverSock, 32) != 0) {
            std::cerr << "[HTTP] Failed to listen on socket.\n";
            closeSocket(serverSock);
#ifdef _WIN32
            WSACleanup();
#endif
            return false;
        }

        running = true;
        std::vector<ClientConnection> clients;
        char readBuf[8192];

        while (running) {
            fd_set readSet;
            FD_ZERO(&readSet);
            FD_SET(serverSock, &readSet);

#ifdef _WIN32
            int nfds = 0;
#else
            int nfds = serverSock;
#endif
            for (const auto& c : clients) {
                FD_SET(c.sock, &readSet);
#ifndef _WIN32
                if (c.sock > nfds) nfds = c.sock;
#endif
            }

            timeval tv{};
            tv.tv_sec = 0;
            tv.tv_usec = 200000; // 200ms wakeup for idle cleanup & stop check

#ifdef _WIN32
            int ready = select(nfds, &readSet, nullptr, nullptr, &tv);
#else
            int ready = select(nfds + 1, &readSet, nullptr, nullptr, &tv);
#endif
            auto now = std::chrono::steady_clock::now();

            if (ready > 0) {
                if (FD_ISSET(serverSock, &readSet)) {
                    sockaddr_in clientAddr{};
#ifdef _WIN32
                    int clientLen = sizeof(clientAddr);
#else
                    socklen_t clientLen = sizeof(clientAddr);
#endif
                    SocketHandle clientSock = accept(serverSock, reinterpret_cast<sockaddr*>(&clientAddr), &clientLen);
                    if (clientSock != INVALID_SOCK) {
                        ClientConnection conn;
                        conn.sock = clientSock;
                        conn.lastActivity = now;
                        clients.push_back(std::move(conn));
                    }
                }

                for (size_t i = 0; i < clients.size();) {
                    ClientConnection& c = clients[i];
                    bool removeClient = false;

                    if (FD_ISSET(c.sock, &readSet)) {
                        int bytes = recv(c.sock, readBuf, sizeof(readBuf), 0);
                        if (bytes <= 0) {
                            removeClient = true;
                        } else {
                            c.buffer.append(readBuf, static_cast<size_t>(bytes));
                            c.lastActivity = now;

                            if (!c.headersParsed) {
                                size_t pos = c.buffer.find("\r\n\r\n");
                                if (pos != std::string::npos) {
                                    c.headersParsed = true;
                                    c.headerEndPos = pos;

                                    // Extract Content-Length and Expect headers
                                    std::string headerBlock = c.buffer.substr(0, pos);
                                    std::istringstream iss(headerBlock);
                                    std::string line;
                                    std::getline(iss, line); // request line
                                    while (std::getline(iss, line)) {
                                        if (!line.empty() && line.back() == '\r') line.pop_back();
                                        size_t colon = line.find(':');
                                        if (colon != std::string::npos) {
                                            std::string key = toLower(trim(line.substr(0, colon)));
                                            std::string val = trim(line.substr(colon + 1));
                                            if (key == "content-length") {
                                                try {
                                                    c.contentLength = static_cast<size_t>(std::stoul(val));
                                                } catch (...) {
                                                    c.contentLength = 0;
                                                }
                                            } else if (key == "expect" && toLower(val) == "100-continue" && !c.sentContinue) {
                                                sendAll(c.sock, "HTTP/1.1 100 Continue\r\n\r\n");
                                                c.sentContinue = true;
                                            }
                                        }
                                    }
                                }
                            }

                            if (c.headersParsed && c.buffer.size() >= c.headerEndPos + 4 + c.contentLength) {
                                Request req;
                                Response res;
                                if (parseRequest(c.buffer, c.headerEndPos, c.contentLength, req)) {
                                    dispatch(req, res);
                                } else {
                                    res.status = 400;
                                    res.set_content("{\"error\":\"Malformed HTTP request\"}", "application/json");
                                }
                                sendResponse(c.sock, res);
                                removeClient = true;
                            }
                        }
                    }

                    if (removeClient) {
                        closeSocket(c.sock);
                        clients.erase(clients.begin() + static_cast<std::ptrdiff_t>(i));
                    } else {
                        ++i;
                    }
                }
            }

            // Close idle/speculative sockets older than 10 seconds
            for (size_t i = 0; i < clients.size();) {
                auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - clients[i].lastActivity).count();
                if (elapsed >= 10) {
                    closeSocket(clients[i].sock);
                    clients.erase(clients.begin() + static_cast<std::ptrdiff_t>(i));
                } else {
                    ++i;
                }
            }
        }

        for (auto& c : clients) {
            closeSocket(c.sock);
        }
        closeSocket(serverSock);
#ifdef _WIN32
        WSACleanup();
#endif
        return true;
    }
};

} // namespace httplib

#endif // SIMPLE_HTTPLIB_H
