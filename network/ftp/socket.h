#ifndef CPP_APPLET_SOCKET_H
#define CPP_APPLET_SOCKET_H

#include "common.h"
#include <string_view>
#include <netinet/in.h>
#include <sys/socket.h>

namespace applet::network::ftp
{
    class Socket
    {
    public:
        Socket();

        Socket(Socket&) = delete;

        Socket& operator=(const Socket&) = delete;

        bool operator==(const Socket&) const;

        Socket(Socket&&) noexcept;

        Socket& operator=(Socket&&) noexcept;

        ~Socket();

        [[nodiscard]] int bind(const std::string& host, uint16_t port = FTP_PORT) const;

        [[nodiscard]] int listen(int backlog = SOMAXCONN) const;

        int accept(sockaddr_in& addr, socklen_t* len) const;

    private:
        int fd{-1};
    };
}

#endif //CPP_APPLET_SOCKET_H
