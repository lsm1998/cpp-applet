#ifndef CPP_APPLET_SESSION_H
#define CPP_APPLET_SESSION_H

#include "common.h"
#include "hook.h"
#include <string>
#include <unordered_map>
#include <set>
#include <filesystem>

namespace applet::network::ftp
{
    class FtpSession
    {
    public:
        explicit FtpSession(const int fd) : fd_(fd)
        {
        }

        std::string dispatch(const std::string& cmd, std::string_view arg);

        std::string handleUser(std::string_view arg);

        std::string handleCwd(std::string_view arg);

        std::string handleRetr(std::string_view arg);

        std::string handleStor(std::string_view arg);

        static std::string handleAuth(std::string_view arg);

        std::string handleRoot(std::string_view arg);

        std::string handlePass(std::string_view arg);

        std::string handleFeat(std::string_view arg);

        static std::string handleSyst(std::string_view arg);

        std::string handlePwd(std::string_view arg);

        std::string handleType(std::string_view arg);

        std::string handlePasv(std::string_view arg);

        std::string handlePort(std::string_view arg);

        std::string handleList(std::string_view arg);

    private:
        static std::string getLocalIp(int fd);

        // 创建数据连接
        int createDataConnection();

        // 获取当前绝对路径
        [[nodiscard]] std::string getCurrentAbsolutePath() const;

        // 构建文件条目信息
        static std::string buildFileEntryInfo(const std::filesystem::directory_entry& entry);

        // 命令处理函数映射表
        static const std::unordered_map<std::string, FtpCommandHandler> handler;

        std::string commandBuffer_; // 命令缓冲区
        std::string currentDirectory_ = "/"; // 当前目录
        std::string username_; // 用户名
        std::set<std::string> permissions_; // 用户权限
        int fd_{-1}; // 客户端文件描述符
        int pasvFd{-1}; // 被动模式下的数据连接文件描述符
        int dataFd{-1}; // 主动模式下的数据连接文件描述符
        int activePort_{-1}; // 主动模式下客户端开放的端口
        std::string activeIp_; // 主动模式下客户端开放的 IP 地址
        TransferMode transferMode{TransferMode::NONE}; // 传输模式

    public:
        bool isLoggedIn_ = false; // 是否已登录
        bool quitFlag_{false}; // 是否退出
    };
}

#endif //CPP_APPLET_SESSION_H
