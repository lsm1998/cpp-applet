#ifndef CPP_APPLET_HANDLER_H
#define CPP_APPLET_HANDLER_H

#include "common.h"
#include <netinet/in.h>

namespace applet::network::ftp
{
    class FtpSession
    {
    public:
        using HandlerFunc = std::function<std::string(FtpSession*, std::string_view)>;

        explicit FtpSession(const int fd) : fd_(fd)
        {
        }

        std::string dispatch(const std::string& cmd, std::string_view arg);

        std::string handleUser(std::string_view arg);

        static std::string handleAuth(std::string_view arg);

        std::string handleRoot(std::string_view arg);

        std::string handlePass(std::string_view arg);

        static std::string handleSyst(std::string_view arg);

        std::string handlePwd(std::string_view arg);

        std::string handleType(std::string_view arg);

        std::string handlePasv(std::string_view arg);

        std::string handlePort(std::string_view arg);

        std::string handleList(std::string_view arg);

        std::string handleCwd(std::string_view arg);

    private:
        static std::string getLocalIp();

        int createDataConnection();

        static const std::unordered_map<std::string, HandlerFunc> handler;

        bool isLoggedIn_ = false; // 是否已登录
        std::string currentDirectory_ = "/"; // 当前目录
        std::string username_; // 用户名
        std::set<std::string> permissions_; // 用户权限
        int fd_{-1}; // 客户端文件描述符
        int pasvFd{-1}; // 被动模式下的数据连接文件描述符
        int dataFd{-1}; // 主动模式下的数据连接文件描述符
        int activePort_; // 主动模式下客户端开放的端口
        std::string activeIp_; // 主动模式下客户端开放的 IP 地址
        TransferMode transferMode{TransferMode::NONE}; // 传输模式
    };

    // FTP 服务器处理函数
    void ftpServerHandler(sockaddr_in addr, int fd);

    const std::unordered_map<std::string, FtpSession::HandlerFunc> handlers = {
        {"USER", &FtpSession::handleUser},
        {"ROOT", &FtpSession::handleRoot},
        {"PASS", &FtpSession::handlePass},
        {"PASV", &FtpSession::handlePasv},
        {"PWD", &FtpSession::handlePwd},
        {"PORT", &FtpSession::handlePort},
        {"LIST", &FtpSession::handleList},
        {"TYPE", &FtpSession::handleType},
        {"CWD", &FtpSession::handleCwd},
        {
            "AUTH", [](FtpSession* _, const std::string_view arg)
            {
                return FtpSession::handleAuth(arg);
            }
        },
        {
            "SYST", [](FtpSession* _, const std::string_view arg)
            {
                return FtpSession::handleSyst(arg);
            }
        },
    };
} // namespace applet::network::ftp

#endif //CPP_APPLET_HANDLER_H
