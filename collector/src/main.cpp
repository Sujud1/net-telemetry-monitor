#include <sys/signalfd.h>

#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <string>
#include <system_error>

#include "config.h"
#include "file_descriptor.h"
#include "file_reader.h"
#include "http_server.h"
#include "metrics.h"
#include "net_dev_parser.h"
#include "prober.h"

namespace {

constexpr const char* kNetDevPath = "/proc/net/dev";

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

// The interface counters are read again for every request, so they are always
// current. The probe results come from the prober's own thread, so a slow
// target cannot delay this response.
HttpResponse metrics_response(const Prober& prober) {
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
    response.body =
        format_interface_metrics(result.interfaces) + format_probe_metrics(prober.snapshot());
    return response;
}

HttpResponse handle_request(const std::string& path, const Prober& prober) {
    if (path == "/metrics") {
        return metrics_response(prober);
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
        const Config config = load_config();
        // Must come before the prober: its thread inherits the blocked signals.
        const FileDescriptor stop_signal(create_stop_signal_fd());
        const Prober prober(config.targets, config.probe_interval, config.probe_timeout);
        HttpServer server(config.port, [&prober](const std::string& path) {
            return handle_request(path, prober);
        });
        std::cout << "listening on port " << config.port << ", probing " << config.targets.size()
                  << " target(s) every " << config.probe_interval.count() << " ms" << std::endl;
        server.run(stop_signal.get());
        std::cout << "stop signal received, exiting" << std::endl;
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << "fatal: " << error.what() << std::endl;
        return EXIT_FAILURE;
    }
}
