#include "handler.h"
#include "session.h"
#include <arpa/inet.h>
#include <unistd.h>
#include <iostream>

namespace applet::network::ftp
{
    // 处理一条 FTP 命令
    std::string processFtpCommand(FtpSession& session, const std::string_view command)
    {
        const auto spacePos = command.find(' ');

        std::string_view cmd;
        std::string_view arg;
        if (spacePos == std::string_view::npos)
        {
            cmd = command;
            arg = "";
        }
        else
        {
            cmd = command.substr(0, spacePos);
            arg = command.substr(spacePos + 1);
        }

        // 处理 QUIT 命令
        if (cmd == QUIT_COMMAND)
        {
            session.isLoggedIn_ = true;
            return "";
        }
        return session.dispatch(std::string(cmd), arg);
    }

    void ftpServerHandler(sockaddr_in addr, const int fd)
    {
        using namespace applet::network::ftp;
        FtpSession session(fd);
        write(fd, WELCOME_MESSAGE, strlen(WELCOME_MESSAGE));

        std::string data;
        data.reserve(BUFFER_SIZE);
        while (true)
        {
            char buffer[BUFFER_SIZE];
            const ssize_t n = read(fd, buffer, sizeof(buffer) - 1);
            if (n <= 0)
            {
                std::cout << "Connection closed by client "
                    << inet_ntoa(addr.sin_addr) << ":"
                    << ntohs(addr.sin_port) << std::endl;
                break;
            }
            data.append(buffer, n);

            while (true)
            {
                const auto lineEndPos = data.find("\r\n");
                // 是否存在完整命令行
                if (lineEndPos == std::string_view::npos)
                {
                    if (data.size() > BUFFER_SIZE * 10) // 防止命令过长
                    {
                        write(fd, QUIT_RESPONSE, strlen(QUIT_RESPONSE));
                        close(fd);
                        return;
                    }
                    break;
                }
                std::string command = data.substr(0, lineEndPos);
                data.erase(0, lineEndPos + 2);

                // 处理命令
                auto result = processFtpCommand(session, command);
                if (session.quitFlag_) // 处理退出
                {
                    write(fd, QUIT_RESPONSE, strlen(QUIT_RESPONSE));
                    close(fd);
                    return;
                }
                // 发送响应
                write(fd, result.c_str(), result.size());
            }
        }
        close(fd);
    }
}
