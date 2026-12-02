#ifndef BASE_EXAMPLES_LOCAL_HTTP_SERVER_H_
#define BASE_EXAMPLES_LOCAL_HTTP_SERVER_H_

#include <winsock2.h>

#include <cstring>
#include <string>
#include <thread>

namespace example {

// Minimal one-request HTTP server used only to make the example runnable
// without an external service.  It is intentionally not a general server.
class LocalHttpServer {
public:
    ~LocalHttpServer() {
        Stop();
    }

    bool Start(std::string& error) {
        listener_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (listener_ == INVALID_SOCKET) {
            error = "socket failed: " + std::to_string(WSAGetLastError());
            return false;
        }

        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        address.sin_port = 0;
        if (bind(listener_, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == SOCKET_ERROR) {
            error = "bind failed: " + std::to_string(WSAGetLastError());
            closesocket(listener_);
            listener_ = INVALID_SOCKET;
            return false;
        }
        if (listen(listener_, 1) == SOCKET_ERROR) {
            error = "listen failed: " + std::to_string(WSAGetLastError());
            closesocket(listener_);
            listener_ = INVALID_SOCKET;
            return false;
        }

        int length = sizeof(address);
        if (getsockname(listener_, reinterpret_cast<sockaddr*>(&address), &length) == SOCKET_ERROR) {
            error = "getsockname failed: " + std::to_string(WSAGetLastError());
            closesocket(listener_);
            listener_ = INVALID_SOCKET;
            return false;
        }
        port_ = ntohs(address.sin_port);
        thread_ = std::thread([this] { ServeOne(); });
        return true;
    }

    unsigned short port() const {
        return port_;
    }

    void Stop() {
        if (thread_.joinable()) {
            // Closing the listener wakes a pending accept().
            if (listener_ != INVALID_SOCKET) {
                closesocket(listener_);
                listener_ = INVALID_SOCKET;
            }
            thread_.join();
        }
    }

private:
    void ServeOne() {
        SOCKET client = accept(listener_, nullptr, nullptr);
        if (client == INVALID_SOCKET) return;

        std::string request;
        char buffer[4096];
        while (request.find("\r\n\r\n") == std::string::npos) {
            const int n = recv(client, buffer, static_cast<int>(sizeof(buffer)), 0);
            if (n <= 0) break;
            request.append(buffer, static_cast<size_t>(n));
        }

        const std::string body = "hello from http_util example";
        const std::string response =
            "HTTP/1.1 200 OK\r\n"
            "Content-Type: text/plain\r\n"
            "Content-Length: " + std::to_string(body.size()) + "\r\n"
            "Connection: close\r\n"
            "\r\n" + body;

        size_t sent = 0;
        while (sent < response.size()) {
            const int n = send(client, response.data() + sent,
                static_cast<int>(response.size() - sent), 0);
            if (n <= 0) break;
            sent += static_cast<size_t>(n);
        }
        closesocket(client);
    }

    SOCKET listener_ = INVALID_SOCKET;
    unsigned short port_ = 0;
    std::thread thread_;
};

}  // namespace example

#endif  // BASE_EXAMPLES_LOCAL_HTTP_SERVER_H_
