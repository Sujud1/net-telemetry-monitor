#include "icmp_socket.h"

#include <netinet/ip_icmp.h>
#include <sys/socket.h>
#include <sys/types.h>

#include <cerrno>
#include <system_error>

namespace {

// 8 header bytes + 56 data bytes, the same size the ping command uses.
struct EchoPacket {
    icmphdr header{};
    unsigned char data[56]{};
};

}  // namespace

IcmpSocket::IcmpSocket(in_addr address)
    : address_(address),
      socket_(socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, IPPROTO_ICMP)) {
    if (socket_.get() < 0) {
        throw std::system_error(errno, std::generic_category(),
                                "cannot open an unprivileged ICMP socket "
                                "(is this group allowed by net.ipv4.ping_group_range?)");
    }
}

bool IcmpSocket::send_request(std::uint16_t sequence) {
    // The kernel fills in the identifier and the checksum. It uses the
    // identifier to deliver each reply to the socket that sent the request.
    EchoPacket packet;
    packet.header.type = ICMP_ECHO;
    packet.header.un.echo.sequence = htons(sequence);
    sockaddr_in destination{};
    destination.sin_family = AF_INET;
    destination.sin_addr = address_;
    const ssize_t sent = sendto(socket_.get(), &packet, sizeof packet, MSG_NOSIGNAL,
                                reinterpret_cast<const sockaddr*>(&destination), sizeof destination);
    return sent == static_cast<ssize_t>(sizeof packet);
}

std::optional<std::uint16_t> IcmpSocket::receive_reply() {
    while (true) {
        EchoPacket packet;
        sockaddr_in source{};
        socklen_t source_size = sizeof source;
        const ssize_t received = recvfrom(socket_.get(), &packet, sizeof packet, 0,
                                          reinterpret_cast<sockaddr*>(&source), &source_size);
        if (received < 0) {
            if (errno == EINTR) {
                continue;
            }
            // Usually "nothing waiting". A network error such as "host
            // unreachable" is cleared by this call, and the probe times out.
            return std::nullopt;
        }
        if (received >= static_cast<ssize_t>(sizeof packet.header) &&
            packet.header.type == ICMP_ECHOREPLY && source.sin_addr.s_addr == address_.s_addr) {
            return ntohs(packet.header.un.echo.sequence);
        }
    }
}
