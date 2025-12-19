#include "handler.h"

#include <filesystem>
#include <arpa/inet.h>
#include <unistd.h>
#include <iostream>
#include <netdb.h>

namespace applet::network::ftp
{
    std::string FtpSession::dispatch(const std::string& cmd, const std::string_view arg)
    {
        // 查找静态 map
        if (handlers.contains(cmd))
        {
            const HandlerFunc func = handlers.at(cmd);
            return func(this, arg);
        }
        return COMMAND_NOT_IMPLEMENTED_MESSAGE;
    }

    std::string FtpSession::handleUser(const std::string_view arg)
    {
        if (isLoggedIn_)
        {
            return LOGIN_SUCCESS_MESSAGE;
        }
        this->username_ = arg;
        // 搜索用户名
        for (auto& [username, password, permissions] : ConfigManager::GetInstance().users)
        {
            if (username == arg)
            {
                if (password.empty())
                {
                    this->isLoggedIn_ = true;
                    this->permissions_ = permissions;
                    return LOGIN_SUCCESS_MESSAGE;
                }
                return USERNAME_PROMPT;
            }
        }
        return USERNAME_NOT_FOUND_MESSAGE;
    }

    std::string FtpSession::handleAuth(const std::string_view arg)
    {
        // 不支持 AUTH 命令 需要依赖 TLS/SSL
        return COMMAND_NOT_IMPLEMENTED_MESSAGE;
    }

    std::string FtpSession::handleRoot(const std::string_view arg)
    {
        if (isLoggedIn_)
        {
            return LOGIN_SUCCESS_MESSAGE;
        }
        // 搜索用户名
        for (auto& [username, password, permissions] : ConfigManager::GetInstance().users)
        {
            if (username == this->username_ && password == arg)
            {
                this->isLoggedIn_ = true;
                this->permissions_ = permissions;
                return LOGIN_SUCCESS_MESSAGE;
            }
        }
        return LOGIN_FAILURE_MESSAGE;
    }

    std::string FtpSession::handlePass(const std::string_view arg)
    {
        if (isLoggedIn_)
        {
            return LOGIN_SUCCESS_MESSAGE;
        }
        // 搜索用户名
        for (auto& [username, password, permissions] : ConfigManager::GetInstance().users)
        {
            if (username == this->username_ && password == arg)
            {
                this->isLoggedIn_ = true;
                this->permissions_ = permissions;
                return LOGIN_SUCCESS_MESSAGE;
            }
        }
        return LOGIN_FAILURE_MESSAGE;
    }

    std::string FtpSession::handleSyst(std::string_view arg)
    {
        return SYSTEM_TYPE_MESSAGE;
    }

    std::string FtpSession::handlePwd(std::string_view arg)
    {
        if (!isLoggedIn_)
        {
            return LOGIN_REQUIRED_MESSAGE;
        }
        char response[BUFFER_SIZE];
        snprintf(response, sizeof(response), CURRENT_DIRECTORY_MESSAGE, currentDirectory_.c_str());
        return {response};
    }

    std::string FtpSession::handleType(std::string_view arg)
    {
        if (!isLoggedIn_)
        {
            return LOGIN_REQUIRED_MESSAGE;
        }
        if (arg == "A" || arg == "I")
        {
            return TYPE_SET_MESSAGE;
        }
        return INVALID_TYPE_MESSAGE;
    }

    std::string FtpSession::handlePasv(std::string_view arg)
    {
        if (!isLoggedIn_)
        {
            return LOGIN_REQUIRED_MESSAGE;
        }
        // 被动模式
        if (pasvFd != -1) // 已经处于被动模式
        {
            close(pasvFd);
        }

        pasvFd = socket(AF_INET, SOCK_STREAM, 0);
        if (pasvFd < 0)
        {
            return CANT_OPEN_PASSIVE_CONNECTION_MESSAGE;
        }
        constexpr int opt = 1;
        setsockopt(pasvFd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = INADDR_ANY;
        addr.sin_port = 0;

        if (bind(pasvFd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0)
        {
            return CANT_OPEN_PASSIVE_CONNECTION_MESSAGE;
        }

        listen(pasvFd, 1);

        socklen_t len = sizeof(addr);
        getsockname(pasvFd, reinterpret_cast<sockaddr*>(&addr), &len);
        const int port = ntohs(addr.sin_port);

        auto serverIp = ConfigManager::GetInstance().host;
        if (serverIp.empty())
        {
            serverIp = getLocalIp();
        }

        const int p1 = port / 256;
        const int p2 = port % 256;
        char buf[128];
        snprintf(buf, sizeof(buf), ENTERING_PASSIVE_MODE_MESSAGE, serverIp.c_str(), p1, p2);
        transferMode = TransferMode::PASSIVE;
        return {buf};
    }

    std::string FtpSession::handlePort(const std::string_view arg)
    {
        if (!isLoggedIn_)
        {
            return LOGIN_REQUIRED_MESSAGE;
        }
        // 主动模式
        int h1, h2, h3, h4, p1, p2;
        if (sscanf(arg.data(), "%d,%d,%d,%d,%d,%d", &h1, &h2, &h3, &h4, &p1, &p2) != 6)
        {
            return "501 Syntax error in parameters or arguments\r\n";
        }
        activeIp_ = std::to_string(h1) + "." +
            std::to_string(h2) + "." +
            std::to_string(h3) + "." +
            std::to_string(h4);
        activePort_ = p1 * 256 + p2;
        transferMode = TransferMode::ACTIVE;
        return "200 PORT command successful\r\n";
    }

    std::string FtpSession::handleList(std::string_view arg)
    {
        if (!isLoggedIn_)
        {
            return LOGIN_REQUIRED_MESSAGE;
        }
        const int clientFd = createDataConnection();
        if (clientFd < 0)
        {
            return CANT_OPEN_DATA_CONNECTION_MESSAGE;
        }

        // 获取配置的根目录
        const std::string rootDir = ConfigManager::GetInstance().rootDirectory;

        std::string listData;
        std::string dirToList = currentDirectory_;
        if (!arg.empty())
        {
            if (arg[0] == '/')
            {
                dirToList = std::string(arg);
            }
            else
            {
                if (currentDirectory_.back() != '/')
                {
                    dirToList += "/";
                }
                dirToList += std::string(arg);
            }
        }
        try
        {
            std::filesystem::path rootPath = std::filesystem::absolute(rootDir);
            std::filesystem::path targetPath = std::filesystem::absolute(rootPath / dirToList.substr(1));
            std::cout << "Listing directory: " << targetPath << std::endl;
            for (const auto& entry : std::filesystem::directory_iterator(targetPath))
            {
                const auto filename = entry.path().filename().string();
                const auto file_size = entry.is_directory() ? 0 : std::filesystem::file_size(entry.path());
                const auto is_dir = entry.is_directory() ? 'd' : '-';
                char line[BUFFER_SIZE];
                // 生成类似于 Unix `ls -l` 的格式
                snprintf(line, sizeof(line), "%c--------- 1 user group %10lld Jan 01 00:00 %s\r\n",
                         is_dir, static_cast<long long>(file_size), filename.c_str());
                listData += line;
            }
        }
        catch (const std::filesystem::filesystem_error&)
        {
            close(clientFd);
            return DIRECTORY_NOT_FOUND_MESSAGE;
        }

        // 发送开始传输消息
        write(fd_, DIRECTORY_LISTING_START_MESSAGE, strlen(DIRECTORY_LISTING_START_MESSAGE));

        // 发送目录列表数据
        write(clientFd, listData.c_str(), listData.size());

        // 发送完毕关闭数据连接
        close(clientFd);

        transferMode = TransferMode::NONE;

        // 发送完成消息
        return {DIRECTORY_LISTING_COMPLETE_MESSAGE};
    }

    std::string FtpSession::handleCwd(std::string_view arg)
    {
    }

    std::string FtpSession::getLocalIp()
    {
        // 获取本机 IP 地址
        char hostBuffer[256];
        if (gethostname(hostBuffer, sizeof(hostBuffer)) == -1)
        {
            return "";
        }
        const hostent* host_entry = gethostbyname(hostBuffer);
        if (host_entry == nullptr)
        {
            return "";
        }
        char* ip = inet_ntoa(*reinterpret_cast<in_addr*>(host_entry->h_addr_list[0]));
        return {ip};
    }

    int FtpSession::createDataConnection()
    {
        int fd = -1;
        switch (transferMode)
        {
        case TransferMode::NONE:
            return -1;
        case TransferMode::PASSIVE:
            if (pasvFd != -1)
            {
                sockaddr_in client_addr{};
                socklen_t len = sizeof(client_addr);
                fd = accept(pasvFd, reinterpret_cast<sockaddr*>(&client_addr), &len);
            }
            break;
        case TransferMode::ACTIVE:
            fd = socket(AF_INET, SOCK_STREAM, 0);
            if (fd >= 0)
            {
                sockaddr_in addr{};
                addr.sin_family = AF_INET;
                addr.sin_port = htons(activePort_);
                inet_pton(AF_INET, activeIp_.c_str(), &addr.sin_addr);

                if (connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0)
                {
                    close(fd);
                    fd = -1;
                }
            }
            break;
        }
        return fd;
    }

    void ftpServerHandler(sockaddr_in addr, const int fd)
    {
        using namespace applet::network::ftp;
        FtpSession session(fd);
        write(fd, WELCOME_MESSAGE, strlen(WELCOME_MESSAGE));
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
            buffer[n] = '\0';
            std::cout << "收到数据: " << buffer << std::endl;
            std::string_view command_line(buffer);

            // 是否以换行结尾
            if (command_line.size() < 2 || command_line.substr(command_line.size() - 2) != "\r\n")
            {
                const auto error_msg = "500 Syntax error, command unrecognized\r\n";
                write(fd, error_msg, strlen(error_msg));
                continue;
            }

            // 去掉结尾的换行符
            command_line = command_line.substr(0, command_line.size() - 2);

            const auto spacePos = command_line.find(' ');

            std::string_view command;
            std::string_view arg;
            if (spacePos == std::string_view::npos)
            {
                command = command_line;
                arg = "";
            }
            else
            {
                command = command_line.substr(0, spacePos);
                arg = command_line.substr(spacePos + 1);
            }

            // 处理 QUIT 命令
            if (command == QUIT_COMMAND)
            {
                write(fd, QUIT_RESPONSE, strlen(QUIT_RESPONSE));
                break;
            }

            auto result = session.dispatch(std::string(command), arg);
            write(fd, result.c_str(), result.size());
            std::cout << "响应: " << result << std::endl;
        }
        close(fd);
    }
}
