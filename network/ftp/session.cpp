#include "session.h"
#include <filesystem>
#include <unistd.h>
#include <iostream>
#include <arpa/inet.h>
#include <netdb.h>

namespace applet::network::ftp
{
    std::string FtpSession::dispatch(const std::string& cmd, const std::string_view arg)
    {
        if (handlers.contains(cmd))
        {
            const auto func = handlers.at(cmd);
            return func(*this, arg);
        }
        return COMMAND_NOT_IMPLEMENTED_MESSAGE;
    }

    std::string FtpSession::handleUser(const std::string_view arg)
    {
        this->username_ = arg;
        // 搜索用户名
        for (auto& [username, password, permissions] : ConfigManager::GetInstance().users)
        {
            if (username != arg)
            {
                continue;
            }
            if (password.empty())
            {
                this->isLoggedIn_ = true;
                this->permissions_ = permissions;
                return LOGIN_SUCCESS_MESSAGE;
            }
            return USERNAME_PROMPT;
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
        char response[BUFFER_SIZE];
        snprintf(response, sizeof(response), CURRENT_DIRECTORY_MESSAGE, currentDirectory_.c_str());
        return {response};
    }

    std::string FtpSession::handleType(std::string_view arg)
    {
        if (arg == "A" || arg == "I")
        {
            return TYPE_SET_MESSAGE;
        }
        return INVALID_TYPE_MESSAGE;
    }

    std::string FtpSession::handlePasv(std::string_view arg)
    {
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
        if (serverIp.empty() || serverIp == "0.0.0.0")
        {
            serverIp = getLocalIp(fd_);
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

    std::string FtpSession::handleCwd(const std::string_view arg)
    {
        auto newPath = std::string(arg);
        if (newPath.front() != '/')
        {
            newPath = "/" + newPath;
        }

        // 获取配置的根目录
        const std::string rootDir = ConfigManager::GetInstance().rootDirectory;

        try
        {
            const std::filesystem::path rootPath = std::filesystem::absolute(rootDir);
            if (const std::filesystem::path targetPath = std::filesystem::absolute(rootPath / newPath.substr(1));
                std::filesystem::is_directory(targetPath))
            {
                currentDirectory_ = newPath;
                std::cout << "目录切换成功 当前用户目录" << currentDirectory_ << ",";
                std::cout << "绝对路径: " << targetPath << std::endl;
                return CHANGE_DIRECTORY_SUCCESS_MESSAGE;
            }
            return DIRECTORY_NOT_FOUND_MESSAGE;
        }
        catch (const std::filesystem::filesystem_error&)
        {
            return DIRECTORY_NOT_FOUND_MESSAGE;
        }
    }

    std::string FtpSession::handleRetr(const std::string_view arg)
    {
        auto filePath = getCurrentAbsolutePath();
        if (arg[0] == '/')
        {
            filePath += arg;
        }
        else
        {
            if (currentDirectory_.back() != '/')
            {
                filePath += "/";
            }
            filePath += std::string(arg);
        }
        // 打开文件
        FILE* file = fopen(filePath.c_str(), "rb");
        if (file == nullptr)
        {
            return FILE_NOT_FOUND_MESSAGE;
        }
        const int clientFd = createDataConnection();
        if (clientFd < 0)
        {
            fclose(file);
            return CANT_OPEN_DATA_CONNECTION_MESSAGE;
        }
        // 发送开始传输消息
        write(fd_, FILE_TRANSFER_START_MESSAGE, strlen(FILE_TRANSFER_START_MESSAGE));
        // 传输文件内容
        char buffer[BUFFER_SIZE];
        size_t bytesRead;
        while ((bytesRead = fread(buffer, 1, sizeof(buffer), file)) > 0)
        {
            write(clientFd, buffer, bytesRead);
        }
        fclose(file);
        // 关闭数据连接
        close(clientFd);
        transferMode = TransferMode::NONE;
        // 发送完成消息
        return FILE_TRANSFER_COMPLETE_MESSAGE;
    }

    std::string FtpSession::handleStor(const std::string_view arg)
    {
        auto filePath = getCurrentAbsolutePath();
        if (arg[0] == '/')
        {
            filePath += arg;
        }
        else
        {
            if (currentDirectory_.back() != '/')
            {
                filePath += "/";
            }
            filePath += std::string(arg);
        }
        // 打开文件
        FILE* file = fopen(filePath.c_str(), "wb");
        if (file == nullptr)
        {
            return "550 Failed to open file.\r\n";
        }
        const int clientFd = createDataConnection();
        if (clientFd < 0)
        {
            fclose(file);
            return CANT_OPEN_DATA_CONNECTION_MESSAGE;
        }
        // 发送开始传输消息
        write(fd_, FILE_TRANSFER_START_MESSAGE, strlen(FILE_TRANSFER_START_MESSAGE));
        // 接收文件内容
        char buffer[BUFFER_SIZE];
        ssize_t bytesRead;
        while ((bytesRead = read(clientFd, buffer, sizeof(buffer))) > 0)
        {
            fwrite(buffer, 1, bytesRead, file);
        }
        fclose(file);
        // 关闭数据连接
        close(clientFd);
        transferMode = TransferMode::NONE;
        // 发送完成消息
        return FILE_TRANSFER_COMPLETE_MESSAGE;
    }

    std::string FtpSession::getLocalIp(const int fd)
    {
        sockaddr_in addr{};
        socklen_t len = sizeof(addr);
        if (getsockname(fd, reinterpret_cast<sockaddr*>(&addr), &len) == -1) return "127.0.0.1";
        char buf[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &addr.sin_addr, buf, sizeof(buf));
        return {buf};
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

    std::string FtpSession::getCurrentAbsolutePath() const
    {
        if (currentDirectory_ == "/")
        {
            return ConfigManager::GetInstance().rootDirectory;
        }
        return ConfigManager::GetInstance().rootDirectory + currentDirectory_;
    }
}
