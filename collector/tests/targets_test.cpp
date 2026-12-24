#include "targets.h"

#include <arpa/inet.h>

#include <cstddef>
#include <cstdlib>
#include <stdexcept>
#include <string>

#include "check.h"

namespace {

std::string address_text(const Target& target) {
    char buffer[INET_ADDRSTRLEN] = "";
    inet_ntop(AF_INET, &target.address, buffer, sizeof buffer);
    return buffer;
}

// Returns the error message, or an empty string if the list was accepted.
std::string error_for(const std::string& text) {
    try {
        parse_targets(text);
        return "";
    } catch (const std::invalid_argument& error) {
        return error.what();
    }
}

void valid_list() {
    const auto targets = parse_targets("cloudflare=1.1.1.1, my-lab_2 = 172.28.5.10");
    CHECK_EQUAL(targets.size(), std::size_t{2});
    if (targets.size() != 2) {
        return;
    }
    CHECK_EQUAL(targets[0].name, "cloudflare");
    CHECK_EQUAL(address_text(targets[0]), "1.1.1.1");
    CHECK_EQUAL(targets[1].name, "my-lab_2");
    CHECK_EQUAL(address_text(targets[1]), "172.28.5.10");
}

void invalid_lists_are_rejected() {
    const std::string invalid[] = {
        "",         "  ",        "1.1.1.1",       "=1.1.1.1",      "a=",
        "a=1.1.1",  "a=1.1.1.256", "a=example.com", "a=::1",       "a=1.1.1.1,",
        "a=1.1.1.1,,b=8.8.8.8",  "a b=1.1.1.1",   "a\"=1.1.1.1",   "a=0.0.0.0",
        "a=255.255.255.255",     "a=1.1.1.1=2",
    };
    for (const auto& text : invalid) {
        if (error_for(text).empty()) {
            std::cerr << "accepted by mistake: \"" << text << "\"\n";
            ++failed_checks;
        }
    }
}

void error_names_the_problem() {
    CHECK_EQUAL(error_for("ok=1.1.1.1,bad=1.2.3").find("target \"bad=1.2.3\""), std::size_t{0});
    CHECK_EQUAL(error_for("a=1.1.1.1,a=8.8.8.8"), "target name \"a\" is used twice");
}

}  // namespace

int main() {
    RUN_TEST(valid_list);
    RUN_TEST(invalid_lists_are_rejected);
    RUN_TEST(error_names_the_problem);
    return failed_checks == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
