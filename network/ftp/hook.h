#ifndef CPP_APPLET_HOOK_H
#define CPP_APPLET_HOOK_H

#include "common.h"
#include <string>
#include <tuple>
#include <iostream>

namespace applet::network::ftp
{
    class FtpSession;

    using FtpCommandHook = std::function<bool(FtpSession&, std::string_view)>;

    using FtpCommandHandler = std::function<std::string(FtpSession&, std::string_view)>;

    // 认证钩子函数
    std::tuple<bool, std::string> ftpAuthHook(const FtpSession& session, std::string_view arg);

    // 参数非空钩子函数
    std::tuple<bool, std::string> ftpNonEmptyArgHook(const FtpSession& session, std::string_view arg);

    // 重复登录钩子函数
    std::tuple<bool, std::string> ftpRepeatLoginHook(const FtpSession& session, std::string_view arg);

    // 注册钩子函数到命令处理函数
    template <typename... FtpCommandHook>
    FtpCommandHandler executeCommand(const FtpCommandHandler& handler, FtpCommandHook... hooks)
    {
        return [handler, hooks...](FtpSession& session, std::string_view arg) -> std::string
        {
            std::string errorMessage;
            bool isAllowed = true;
            (([&]
            {
                // 执行每个钩子函数
                auto [ok, message] = hooks(session, arg);
                if (!ok)
                {
                    isAllowed = false;
                    errorMessage = message;
                }
            }()), ...);
            // 所有钩子函数通过，执行实际的命令处理函数
            if (!isAllowed)
            {
                return errorMessage;
            }
            return handler(session, arg);
        };
    }
}

#endif //CPP_APPLET_HOOK_H
