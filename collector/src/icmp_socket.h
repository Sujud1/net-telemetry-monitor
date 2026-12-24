#pragma once

#include <netinet/in.h>

#include <cstdint>
#include <optional>

#include "file_descriptor.h"

// Sends ICMP echo requests (pings) to one IPv4 address and receives the
// replies. It uses an unprivileged ICMP socket, so it needs neither root nor
// any capability. It never blocks.
class IcmpSocket {
public:
    // Throws std::system_error if the system does not allow such sockets.
    explicit IcmpSocket(in_addr address);

    // Returns false if the request could not be sent.
    bool send_request(std::uint16_t sequence);

    // Returns the sequence number of the next waiting reply, if there is one.
    std::optional<std::uint16_t> receive_reply();

    int fd() const { return socket_.get(); }

private:
    in_addr address_;
    FileDescriptor socket_;
};
