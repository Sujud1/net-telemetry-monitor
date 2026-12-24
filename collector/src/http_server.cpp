#include "http_server.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstddef>
#include <optional>
#include <string_view>
#include <system_error>
#include <utility>

namespace {

using Clock = std::chrono::steady_clock;

// Limits that stop a slow or broken client from blocking the server.
constexpr std::size_t kMaxRequestBytes = 8192;
constexpr std::chrono::seconds kClientTimeout{2};

[[noreturn]] void throw_errno(const char* what) {
    throw std::system_error(errno, std::generic_category(), what);
}

// Waits until the socket is ready for `events`. Returns false on timeout.
bool wait_for(int fd, short events, Clock::time_point deadline) {
    while (true) {
        const auto left =
            std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now());
        if (left.count() <= 0) {
            return false;
        }
        pollfd item{fd, events, 0};
        const int ready = poll(&item, 1, static_cast<int>(left.count()));
        if (ready > 0) {
            return true;
        }
        if (ready < 0 && errno != EINTR) {
            return false;
        }
    }
}

// Reads until the blank line that ends the request headers.
std::optional<std::string> read_request(int client, Clock::time_point deadline) {
    std::string request;
    char buffer[1024];
    while (request.find("\r\n\r\n") == std::string::npos) {
        if (request.size() > kMaxRequestBytes || !wait_for(client, POLLIN, deadline)) {
            return std::nullopt;
        }
        const ssize_t received = recv(client, buffer, sizeof buffer, 0);
        if (received <= 0) {
            return std::nullopt;
        }
        request.append(buffer, static_cast<std::size_t>(received));
    }
    return request;
}

void send_all(int client, std::string_view data, Clock::time_point deadline) {
    while (!data.empty()) {
        if (!wait_for(client, POLLOUT, deadline)) {
            return;
        }
        // MSG_NOSIGNAL: a client that disconnects must not kill us with SIGPIPE.
        const ssize_t sent = send(client, data.data(), data.size(), MSG_NOSIGNAL | MSG_DONTWAIT);
        if (sent < 0) {
            if (errno == EAGAIN || errno == EINTR) {
                continue;
            }
            return;
        }
        data.remove_prefix(static_cast<std::size_t>(sent));
    }
}

const char* reason_phrase(int status) {
    switch (status) {
        case 200: return "OK";
        case 400: return "Bad Request";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        default: return "Internal Server Error";
    }
}

std::string serialize(const HttpResponse& response) {
    std::string out = "HTTP/1.1 " + std::to_string(response.status) + " " +
                      reason_phrase(response.status) + "\r\n";
    if (response.status == 405) {
        out += "Allow: GET\r\n";
    }
    out += "Content-Type: " + response.content_type + "\r\n";
    out += "Content-Length: " + std::to_string(response.body.size()) + "\r\n";
    out += "Connection: close\r\n\r\n";
    return out + response.body;
}

HttpResponse text_response(int status, std::string body) {
    HttpResponse response;
    response.status = status;
    response.body = std::move(body);
    return response;
}

// Parses the first line, for example "GET /metrics HTTP/1.1", and answers it.
HttpResponse respond(const std::string& request, const HttpHandler& handler) {
    const std::string line = request.substr(0, request.find("\r\n"));
    const auto first_space = line.find(' ');
    const auto last_space = line.rfind(' ');
    if (first_space == std::string::npos || first_space == last_space ||
        line.compare(last_space + 1, 5, "HTTP/") != 0) {
        return text_response(400, "bad request\n");
    }
    if (line.substr(0, first_space) != "GET") {
        return text_response(405, "only GET is supported\n");
    }
    const std::string target = line.substr(first_space + 1, last_space - first_space - 1);
    return handler(target.substr(0, target.find('?')));
}

}  // namespace

FileDescriptor::~FileDescriptor() {
    if (fd_ >= 0) {
        close(fd_);
    }
}

HttpServer::HttpServer(std::uint16_t port, HttpHandler handler)
    : listener_(socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0)),
      handler_(std::move(handler)) {
    if (listener_.get() < 0) {
        throw_errno("socket");
    }
    // Allows an immediate restart on the same port.
    const int enable = 1;
    if (setsockopt(listener_.get(), SOL_SOCKET, SO_REUSEADDR, &enable, sizeof enable) < 0) {
        throw_errno("setsockopt");
    }
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(port);
    if (bind(listener_.get(), reinterpret_cast<const sockaddr*>(&address), sizeof address) < 0) {
        throw_errno("bind");
    }
    if (listen(listener_.get(), SOMAXCONN) < 0) {
        throw_errno("listen");
    }
}

void HttpServer::run(int stop_fd) {
    while (true) {
        pollfd items[] = {{stop_fd, POLLIN, 0}, {listener_.get(), POLLIN, 0}};
        if (poll(items, 2, -1) < 0) {
            if (errno == EINTR) {
                continue;
            }
            throw_errno("poll");
        }
        if (items[0].revents != 0) {
            return;
        }
        const FileDescriptor client(accept4(listener_.get(), nullptr, nullptr, SOCK_CLOEXEC));
        if (client.get() >= 0) {
            handle_connection(client.get());
        } else if (errno != EAGAIN && errno != EINTR && errno != ECONNABORTED) {
            throw_errno("accept");
        }
    }
}

void HttpServer::handle_connection(int client) const {
    const auto deadline = Clock::now() + kClientTimeout;
    const auto request = read_request(client, deadline);
    if (!request) {
        return;
    }
    send_all(client, serialize(respond(*request, handler_)), deadline);
}
