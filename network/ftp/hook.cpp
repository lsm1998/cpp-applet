#include "hook.h"

#include "session.h"

namespace applet::network::ftp
{
    std::tuple<bool, std::string> ftpAuthHook(const FtpSession& session, std::string_view arg)
    {
        if (!session.isLoggedIn_)
        {
            return {false, LOGIN_REQUIRED_MESSAGE};
        }
        return {true, ""};
    }

    std::tuple<bool, std::string> ftpNonEmptyArgHook(const FtpSession& session, std::string_view arg)
    {
        if (arg.empty())
        {
            return {false, SYNTAX_ERROR_IN_PARAMETERS_MESSAGE};
        }
        return {true, ""};
    }

    std::tuple<bool, std::string> ftpRepeatLoginHook(const FtpSession& session, std::string_view arg)
    {
        if (session.isLoggedIn_)
        {
            return {false, LOGIN_SUCCESS_MESSAGE};
        }
        return {true, ""};
    }
}
