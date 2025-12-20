#ifndef CPP_APPLET_SESSION_H
#define CPP_APPLET_SESSION_H

#include "common.h"
#include <string>
#include <unordered_map>
#include <set>

#include "hook.h"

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

        static std::string handleSyst(std::string_view arg);

        std::string handlePwd(std::string_view arg);

        std::string handleType(std::string_view arg);

        std::string handlePasv(std::string_view arg);

        std::string handlePort(std::string_view arg);

        std::string handleList(std::string_view arg);

    private:
        static std::string getLocalIp(int fd);

        int createDataConnection();

        [[nodiscard]] std::string getCurrentAbsolutePath() const;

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

    const std::unordered_map<std::string, FtpCommandHandler> handlers = {
        {"USER", executeCommand(&FtpSession::handleUser, ftpNonEmptyArgHook, ftpRepeatLoginHook)},
        {"ROOT", executeCommand(&FtpSession::handleRoot, ftpNonEmptyArgHook, ftpRepeatLoginHook)},
        {"PASS", executeCommand(&FtpSession::handlePass, ftpNonEmptyArgHook, ftpRepeatLoginHook)},
        {"PASV", executeCommand(&FtpSession::handlePasv, ftpAuthHook)},
        {"PWD", executeCommand(&FtpSession::handlePwd, ftpAuthHook)},
        {"PORT", executeCommand(&FtpSession::handlePort, ftpAuthHook, ftpNonEmptyArgHook)},
        {"LIST", executeCommand(&FtpSession::handleList, ftpAuthHook)},
        {"TYPE", executeCommand(&FtpSession::handleType, ftpAuthHook)},
        {"RETR", executeCommand(&FtpSession::handleRetr, ftpAuthHook, ftpNonEmptyArgHook)},
        {"STOR", executeCommand(&FtpSession::handleStor, ftpAuthHook, ftpNonEmptyArgHook)},
        {"CWD", executeCommand(&FtpSession::handleCwd, ftpAuthHook, ftpNonEmptyArgHook)},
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
}

#endif //CPP_APPLET_SESSION_H
