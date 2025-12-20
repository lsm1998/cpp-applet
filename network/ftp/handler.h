#ifndef CPP_APPLET_HANDLER_H
#define CPP_APPLET_HANDLER_H

#include <netinet/in.h>

namespace applet::network::ftp
{
    // FTP 服务器处理函数
    void ftpServerHandler(sockaddr_in addr, int fd);

} // namespace applet::network::ftp

#endif //CPP_APPLET_HANDLER_H
