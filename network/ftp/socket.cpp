#include "socket.h"

#include <string>
#include <unistd.h>
#include <arpa/inet.h>

namespace applet::network::ftp
{
    Socket::Socket()
    {
        fd = socket(AF_INET, SOCK_STREAM, 0);
    }

    Socket::Socket(Socket&& other) noexcept : fd(other.fd)
    {
        other.fd = -1;
    }

    Socket& Socket::operator=(Socket&& other) noexcept
    {
        if (this != &other)
        {
            if (fd >= 0)
            {
                close(fd);
            }
            fd = other.fd;
            other.fd = -1;
        }
        return *this;
    }

    bool Socket::operator==(const Socket& other) const
    {
        return this->fd == other.fd;
    }

    Socket::~Socket()
    {
        if (fd >= 0)
        {
            close(fd);
            fd = -1;
        }
    }

    int Socket::bind(const std::string& host, uint16_t port) const
    {
        // 设置端口复用
        constexpr int opt = 1;
        setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
        sockaddr_in addr{};
        addr.sin_addr.s_addr = inet_addr(host.c_str());
        addr.sin_family = AF_INET;
        addr.sin_port = htons(port);
        return ::bind(fd, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr));
    }

    int Socket::listen(const int backlog) const
    {
        return ::listen(fd, backlog);
    }

    int Socket::accept(sockaddr_in& addr, socklen_t* len) const
    {
        return ::accept(fd, reinterpret_cast<sockaddr*>(&addr), len);
    }
}
