#ifndef CPP_APPLET_COMMON_H
#define CPP_APPLET_COMMON_H

#include <string>
#include <unordered_map>
#include <functional>
#include <vector>
#include <set>

namespace applet::network::ftp
{
    // FTP 默认端口号 (非特权端口)
    constexpr auto FTP_PORT = 2121;

    // FTP 服务器主机地址
    constexpr auto FTP_HOST = "127.0.0.1";

    // 缓存区大小
    constexpr auto BUFFER_SIZE = 4096;

    // 退出命令
    constexpr auto QUIT_COMMAND = "QUIT";

    // 欢迎消息
    constexpr auto WELCOME_MESSAGE = "220 Welcome to the FTP server\r\n";

    // 退出响应消息
    constexpr auto QUIT_RESPONSE = "221 Goodbye\r\n";

    // 登录成功消息
    constexpr auto LOGIN_SUCCESS_MESSAGE = "230 Login successful\r\n";

    // 命令未实现消息
    constexpr auto COMMAND_NOT_IMPLEMENTED_MESSAGE = "502 Command not implemented\r\n";

    // 登录失败消息
    constexpr auto LOGIN_FAILURE_MESSAGE = "530 Login incorrect\r\n";

    // 功能列表消息
    constexpr auto FEATURE_LIST_MESSAGE = "211-Features:\r\n UTF8\r\n211 End\r\n";

    // 需要登录消息
    constexpr auto LOGIN_REQUIRED_MESSAGE = "530 Please login with USER and PASS\r\n";

    // 用户名提示消息
    constexpr auto USERNAME_PROMPT = "331 Username ok, need password\r\n";

    // 用户名不存在消息
    constexpr auto USERNAME_NOT_FOUND_MESSAGE = "530 Username not found\r\n";

    // 密码提示消息
    constexpr auto PASSWORD_PROMPT = "332 Need account for login\r\n";

    // 当前目录提示消息
    constexpr auto CURRENT_DIRECTORY_MESSAGE = "257 \"%s\" is the current directory\r\n";

    // 文件操作成功消息
    constexpr auto FILE_OPERATION_SUCCESS_MESSAGE = "250 Requested file action okay, completed\r\n";

    // 文件操作失败消息
    constexpr auto FILE_OPERATION_FAILURE_MESSAGE = "550 Requested action not taken\r\n";

    // 文件未找到消息
    constexpr auto FILE_NOT_FOUND_MESSAGE = "550 File not found\r\n";

    // 无法打开被动连接消息
    constexpr auto CANT_OPEN_PASSIVE_CONNECTION_MESSAGE = "425 Can't open passive connection.\r\n";

    // 进入被动模式消息
    constexpr auto ENTERING_PASSIVE_MODE_MESSAGE = "227 Entering Passive Mode (%s,%d,%d)\r\n";

    // 目录未找到消息
    constexpr auto DIRECTORY_NOT_FOUND_MESSAGE = "550 Directory not found\r\n";

    // 目录列表完成消息
    constexpr auto DIRECTORY_LISTING_COMPLETE_MESSAGE = "226 Directory send OK.\r\n";

    // 目录列表开始消息
    constexpr auto DIRECTORY_LISTING_START_MESSAGE = "150 Here comes the directory listing.\r\n";

    // SYST 命令响应消息
    constexpr auto SYSTEM_TYPE_MESSAGE = "215 UNIX Type: L8\r\n";

    // 无效的 TYPE 消息
    constexpr auto INVALID_TYPE_MESSAGE = "504 Command not implemented for that parameter\r\n";

    // TYPE 设置成功消息
    constexpr auto TYPE_SET_MESSAGE = "200 Type set ok\r\n";

    // 参数语法错误消息
    constexpr auto SYNTAX_ERROR_IN_PARAMETERS_MESSAGE = "501 Syntax error in parameters or arguments\r\n";

    // 无法打开数据连接消息
    constexpr auto CANT_OPEN_DATA_CONNECTION_MESSAGE = "425 Can't open data connection.\r\n";

    // 无法打开文件消息
    constexpr auto FAILED_TO_OPEN_FILE_MESSAGE = "550 Failed to open file.\r\n";

    // 改变目录成功消息
    constexpr auto CHANGE_DIRECTORY_SUCCESS_MESSAGE = "250 Directory successfully changed.\r\n";

    // 文件传输开始消息
    constexpr auto FILE_TRANSFER_START_MESSAGE = "150 Opening data connection.\r\n";

    // 文件传输完成消息
    constexpr auto FILE_TRANSFER_COMPLETE_MESSAGE = "226 Transfer complete.\r\n";

    // PORT 命令成功消息
    constexpr auto PORT_COMMAND_SUCCESS_MESSAGE = "200 PORT command successful\r\n";

    struct FtpUser
    {
        std::string username;
        std::string password;
        std::set<std::string> permissions;
    };

    struct FtpConfig
    {
        bool enableAnonymousLogin{};
        std::string host;
        int port{};
        std::vector<FtpUser> users;
        std::string rootDirectory{};
    };

    class ConfigManager
    {
    public:
        // 获取唯一实例
        static FtpConfig& GetInstance()
        {
            static FtpConfig instance{
                .enableAnonymousLogin = true,
                .host = FTP_HOST,
                .port = FTP_PORT,
                .users = {},
                .rootDirectory = "./"
            };
            return instance;
        }
    };

    enum class TransferMode
    {
        NONE, // 0: 默认状态
        PASSIVE, // 1: 被动模式 (等待 accept)
        ACTIVE // 2: 主动模式 (准备 connect)
    };

    void parseFtpConfig(std::string_view content);
}

#endif //CPP_APPLET_COMMON_H
