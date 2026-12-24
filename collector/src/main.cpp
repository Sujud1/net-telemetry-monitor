#include <sys/signalfd.h>

#include <cerrno>
#include <charconv>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

#include "file_reader.h"
#include "http_server.h"
#include "metrics.h"
#include "net_dev_parser.h"

namespace {

constexpr const char* kNetDevPath = "/proc/net/dev";
constexpr const char* kPortVariable = "COLLECTOR_PORT";
constexpr std::uint16_t kDefaultPort = 9200;

std::uint16_t port_from_environment() {
    const char* value = std::getenv(kPortVariable);
    if (value == nullptr) {
        return kDefaultPort;
    }
    const std::string_view text(value);
    std::uint16_t port = 0;
    const auto [stop, error] = std::from_chars(text.data(), text.data() + text.size(), port);
    if (error != std::errc{} || stop != text.data() + text.size() || port == 0) {
        throw std::runtime_error(std::string(kPortVariable) +
                                 " must be a number from 1 to 65535, got \"" + value + "\"");
    }
    return port;
}

// Turns SIGTERM and SIGINT into a readable file descriptor, so the server can
// wait for "new connection" and "please stop" with the same poll() call.
int create_stop_signal_fd() {
    sigset_t signals;
    sigemptyset(&signals);
    sigaddset(&signals, SIGTERM);
    sigaddset(&signals, SIGINT);
    if (sigprocmask(SIG_BLOCK, &signals, nullptr) < 0) {
        throw std::system_error(errno, std::generic_category(), "sigprocmask");
    }
    const int fd = signalfd(-1, &signals, SFD_CLOEXEC);
    if (fd < 0) {
        throw std::system_error(errno, std::generic_category(), "signalfd");
    }
    return fd;
}

// The counters are read again for every request, so they are always current.
HttpResponse metrics_response() {
    HttpResponse response;
    const auto text = read_file(kNetDevPath);
    if (!text) {
        std::cerr << "cannot read " << kNetDevPath << std::endl;
        response.status = 500;
        response.body = "cannot read network counters\n";
        return response;
    }
    const ParseResult result = parse_net_dev(*text);
    if (result.malformed_lines > 0) {
        std::cerr << "skipped " << result.malformed_lines << " malformed line(s) in "
                  << kNetDevPath << std::endl;
    }
    response.content_type = "text/plain; version=0.0.4; charset=utf-8";
    response.body = format_metrics(result.interfaces);
    return response;
}

HttpResponse handle_request(const std::string& path) {
    if (path == "/metrics") {
        return metrics_response();
    }
    HttpResponse response;
    if (path == "/health") {
        response.body = "ok\n";
    } else {
        response.status = 404;
        response.body = "not found\n";
    }
    return response;
}

}  // namespace

int main() {
    try {
        const std::uint16_t port = port_from_environment();
        const FileDescriptor stop_signal(create_stop_signal_fd());
        HttpServer server(port, handle_request);
        std::cout << "listening on port " << port << std::endl;
        server.run(stop_signal.get());
        std::cout << "stop signal received, exiting" << std::endl;
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << "fatal: " << error.what() << std::endl;
        return EXIT_FAILURE;
    }
}
