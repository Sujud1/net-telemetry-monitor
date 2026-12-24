#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include "file_descriptor.h"

struct HttpResponse {
    int status = 200;
    std::string content_type = "text/plain; charset=utf-8";
    std::string body;
};

// Receives the request path and returns the response.
using HttpHandler = std::function<HttpResponse(const std::string& path)>;

// A minimal HTTP server that supports GET only and handles one connection at
// a time. That is enough for Prometheus and a health check.
class HttpServer {
public:
    // Starts listening on all interfaces. Throws std::system_error on failure.
    HttpServer(std::uint16_t port, HttpHandler handler);

    // Serves requests until stop_fd becomes readable.
    void run(int stop_fd);

private:
    void handle_connection(int client) const;

    FileDescriptor listener_;
    HttpHandler handler_;
};
