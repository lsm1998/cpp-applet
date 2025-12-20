#include "session.h"

#include <charconv>
#include <filesystem>
#include <unistd.h>
#include <iostream>
#include <arpa/inet.h>
#include <netdb.h>
#include <sys/stat.h>
#include <pwd.h>
#include <grp.h>

namespace applet::network::ftp
{
    const std::unordered_map<std::string, FtpCommandHandler> handlers = {
        {"USER", executeCommand(&FtpSession::handleUser, ftpNonEmptyArgHook, ftpRepeatLoginHook)},
        {"ROOT", executeCommand(&FtpSession::handleRoot, ftpNonEmptyArgHook, ftpRepeatLoginHook)},
        {"PASS", executeCommand(&FtpSession::handlePass, ftpNonEmptyArgHook, ftpRepeatLoginHook)},
        {"FEAT", executeCommand(&FtpSession::handleFeat, ftpAuthHook)},
        {"PASV", executeCommand(&FtpSession::handlePasv, ftpAuthHook)},
        {"PWD", executeCommand(&FtpSession::handlePwd, ftpAuthHook)},
        {"PORT", executeCommand(&FtpSession::handlePort, ftpAuthHook, ftpNonEmptyArgHook)},
        {"LIST", executeCommand(&FtpSession::handleList, ftpAuthHook)},
        {"TYPE", executeCommand(&FtpSession::handleType, ftpAuthHook)},
        {"RETR", executeCommand(&FtpSession::handleRetr, ftpAuthHook, ftpNonEmptyArgHook)},
        {"STOR", executeCommand(&FtpSession::handleStor, ftpAuthHook, ftpNonEmptyArgHook)},
        {"CWD", executeCommand(&FtpSession::handleCwd, ftpAuthHook)},
        {
            "AUTH", executeCommand([](FtpSession&, const std::string_view arg)
            {
                return FtpSession::handleAuth(arg);
            })
        },
        {
            "SYST", executeCommand([](FtpSession&, const std::string_view arg)
            {
                return FtpSession::handleSyst(arg);
            }, ftpAuthHook)
        },
    };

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

    std::string FtpSession::handleFeat(std::string_view arg)
    {
        return FEATURE_LIST_MESSAGE;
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

    std::string FtpSession::handleType(const std::string_view arg)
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
            close(pasvFd);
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

        std::ranges::replace(serverIp, '.', ',');
        const int p1 = port / 256;
        const int p2 = port % 256;
        char buf[128];
        snprintf(buf, sizeof(buf), ENTERING_PASSIVE_MODE_MESSAGE, serverIp.c_str(), p1, p2);
        transferMode = TransferMode::PASSIVE;
        return {buf};
    }

    std::string FtpSession::handlePort(const std::string_view arg)
    {
        int nums[6];
        const char* ptr = arg.data();
        const char* end = arg.data() + arg.size();

        for (int i = 0; i < 6; ++i)
        {
            auto [next_ptr, ec] = std::from_chars(ptr, end, nums[i]);
            if (ec != std::errc())
            {
                return SYNTAX_ERROR_IN_PARAMETERS_MESSAGE;
            }
            ptr = next_ptr;

            if (i < 5)
            {
                if (ptr >= end || *ptr != ',')
                {
                    return SYNTAX_ERROR_IN_PARAMETERS_MESSAGE;
                }
                ptr++;
            }
        }

        for (const int n : nums)
        {
            if (n < 0 || n > 255) return SYNTAX_ERROR_IN_PARAMETERS_MESSAGE;
        }

        const int h1 = nums[0];
        const int h2 = nums[1];
        const int h3 = nums[2];
        const int h4 = nums[3];
        const int p1 = nums[4];
        const int p2 = nums[5];

        activeIp_ = std::to_string(h1) + "." +
            std::to_string(h2) + "." +
            std::to_string(h3) + "." +
            std::to_string(h4);
        activePort_ = p1 * 256 + p2;
        transferMode = TransferMode::ACTIVE;
        return PORT_COMMAND_SUCCESS_MESSAGE;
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

            std::cout << "操作目录: " << targetPath << std::endl;
            std::cout << "arg: " << arg << std::endl;
            for (const auto& entry : std::filesystem::directory_iterator(targetPath))
            {
                listData += buildFileEntryInfo(entry);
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
        std::filesystem::path newPath;

        if (arg.empty()) // 回到根目录
        {
            newPath = "/";
        }
        else if (arg[0] == '/')
        {
            newPath = arg;
        }
        else // 相对路径
        {
            std::filesystem::path current(currentDirectory_);
            newPath = current / arg;
        }

        newPath = newPath.lexically_normal();
        std::string cleanPath = newPath.generic_string();
        if (cleanPath.find("..") != std::string::npos)
        {
            cleanPath = "/"; // 遇到上级目录，直接回到根目录
        }

        if (cleanPath.empty()) cleanPath = "/";
        if (cleanPath.back() == '/' && cleanPath.size() > 1) cleanPath.pop_back();

        try
        {
            // 获取配置的根目录
            const std::string rootDir = ConfigManager::GetInstance().rootDirectory;
            const std::filesystem::path rootPath = std::filesystem::absolute(rootDir);
            std::filesystem::path targetPath;
            if (cleanPath == "/")
                targetPath = rootPath;
            else
                targetPath = rootPath / cleanPath.substr(1);

            if (std::filesystem::exists(targetPath) && std::filesystem::is_directory(targetPath))
            {
                currentDirectory_ = cleanPath;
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
            return FAILED_TO_OPEN_FILE_MESSAGE;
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

    std::string getPermissions(const mode_t mode)
    {
        std::string perms = "---------";
        // User
        if (mode & S_IRUSR) perms[0] = 'r';
        if (mode & S_IWUSR) perms[1] = 'w';
        if (mode & S_IXUSR) perms[2] = 'x';
        // Group
        if (mode & S_IRGRP) perms[3] = 'r';
        if (mode & S_IWGRP) perms[4] = 'w';
        if (mode & S_IXGRP) perms[5] = 'x';
        // Others
        if (mode & S_IROTH) perms[6] = 'r';
        if (mode & S_IWOTH) perms[7] = 'w';
        if (mode & S_IXOTH) perms[8] = 'x';
        return perms;
    }

    std::string getTimeString(const time_t mtime)
    {
        struct tm* tm_info = localtime(&mtime);
        char buffer[32];

        time_t now = time(nullptr);
        double diff = difftime(now, mtime);
        // 半年大约是 6 * 30 * 24 * 3600 秒
        const double six_months = 15552000.0;

        if (diff > six_months || diff < 0)
        {
            // 超过半年，显示年份
            strftime(buffer, sizeof(buffer), "%b %d  %Y", tm_info);
        }
        else
        {
            // 半年内，显示时间
            strftime(buffer, sizeof(buffer), "%b %d %H:%M", tm_info);
        }
        return {buffer};
    }

    std::string FtpSession::buildFileEntryInfo(const std::filesystem::directory_entry& entry)
    {
        struct stat sb{};
        if (stat(entry.path().c_str(), &sb) == -1)
        {
            return "";
        }

        // 1. 文件类型
        char fileType = '-';
        if (entry.is_directory())
        {
            fileType = 'd';
        }
        else if (entry.is_symlink()) fileType = 'l';

        // 2. 权限字符串
        std::string permsStr = getPermissions(sb.st_mode);

        // 3. 硬链接数 (sb.st_nlink)

        // 4. 所有者 (User)
        std::string owner = std::to_string(sb.st_uid);
        if (passwd* pw = getpwuid(sb.st_uid)) owner = pw->pw_name;

        // 5. 所属组 (Group)
        std::string group = std::to_string(sb.st_gid);
        if (struct group* gr = getgrgid(sb.st_gid)) group = gr->gr_name;

        // 6. 大小 (sb.st_size)
        long long size = sb.st_size;

        // 7. 时间 (sb.st_mtime)
        std::string timeStr = getTimeString(sb.st_mtime);

        // 8. 格式化输出
        // 格式: [d/-][perms] [links] [owner] [group] [size] [date] [name]
        char line[512];
        snprintf(line, sizeof(line), "%c%s %4d %-8s %-8s %8lld %s %s\r\n",
                 fileType,
                 permsStr.c_str(),
                 static_cast<int>(sb.st_nlink),
                 owner.c_str(),
                 group.c_str(),
                 size,
                 timeStr.c_str(),
                 entry.path().filename().c_str());
        return line;
    }
}
