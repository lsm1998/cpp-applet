#ifndef CPP_APPLET_HOOK_H
#define CPP_APPLET_HOOK_H

#include "common.h"
#include <string>
#include <tuple>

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

            auto runHook = [&](auto& hook)
            {
                if (!isAllowed) return;
                auto [ok, message] = hook(session, arg);
                if (!ok)
                {
                    isAllowed = false;
                    errorMessage = message;
                }
            };

            (runHook(hooks), ...);

            // 拦截失败，返回错误信息
            if (!isAllowed)
            {
                return errorMessage;
            }

            // 只有通过所有检查才执行业务逻辑
            return handler(session, arg);
        };
    }
}

#endif //CPP_APPLET_HOOK_H
