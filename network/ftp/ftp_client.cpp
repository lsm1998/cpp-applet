#include "socket.h"
#include <iostream>
#include <unistd.h>
#include <sstream>
#include <filesystem>
#include <algorithm>

using namespace applet::network::ftp;

// 登陆成功前缀
constexpr auto LOGIN_OK_PREFIX = "230";

// 传输完成前缀
constexpr auto TRANSFER_COMPLETE_PREFIX = "226";

// 数据连接成功前缀
constexpr auto DARA_CONNECTION_OK_PREFIX = "150";

void require(const bool condition)
{
    if (!condition)
    {
        perror("断言失败，程序终止。");
        std::exit(EXIT_FAILURE);
    }
}

class ClientSession
{
public:
    explicit ClientSession() = default;

    ~ClientSession() = default;

    [[nodiscard]] int connectToServer(const std::string& serverIp, const uint16_t serverPort) const
    {
        return socket.connect(serverIp, serverPort);
    }

    [[nodiscard]] ssize_t sendData(const std::string_view data) const
    {
        std::string sendData;
        sendData.reserve(data.length() + 2);
        sendData.append(data);
        sendData.append("\r\n");
        const ssize_t bytesSent = socket.send(sendData.data(), sendData.size(), 0);
        if (bytesSent < 0)
        {
            perror("发送数据失败");
            return -1;
        }
        return bytesSent;
    }

    ssize_t receiveData(std::string& buffer) const
    {
        buffer.clear();
        char tempBuffer[BUFFER_SIZE];
        const ssize_t bytesRead = socket.recv(tempBuffer, sizeof(tempBuffer), 0);
        if (bytesRead < 0)
        {
            perror("接收数据失败");
            return -1;
        }
        buffer.append(tempBuffer, bytesRead);
        // 去除末尾的\r\n
        if (buffer.size() >= 2 && buffer.substr(buffer.size() - 2) == "\r\n")
        {
            buffer.erase(buffer.size() - 2);
        }
        return bytesRead;
    }

    void welcomeMessage() const
    {
        std::string welcome;
        require(receiveData(welcome) > 0);
        std::cout << "服务器欢迎消息: " << welcome << std::endl;
    }

    [[nodiscard]] bool login() const
    {
        std::string response;
        std::string username;
        std::cout << "请输入用户名: ";
        std::getline(std::cin, username);
        require(sendData("USER " + username) > 0);
        require(receiveData(response) > 0);
        std::cout << response << std::endl;
        if (response.starts_with(LOGIN_OK_PREFIX))
        {
            return true;
        }

        std::string password;
        std::cout << "请输入密码: ";
        std::getline(std::cin, password);
        require(sendData("PASS " + password) > 0);
        require(receiveData(response) > 0);
        std::cout << response << std::endl;
        if (response.starts_with(LOGIN_OK_PREFIX))
        {
            return true;
        }
        return false;
    }

    void loop() const
    {
        while (true)
        {
            std::cout << "----------------------------------------------------" << std::endl;
            std::cout << "----------------------------------------------------" << std::endl;
            std::cout << "----------------------------------------------------" << std::endl;
            std::cout << "请输入FTP命令（输入QUIT退出）:" << std::endl;
            showCommandHelp();
            std::cout << "> ";
            std::string command;
            std::getline(std::cin, command);
            std::string response;
            if (command == "QUIT")
            {
                require(sendData("QUIT") > 0);
                if (receiveData(response) < 0)
                {
                    break;
                }
                std::cout << response << std::endl;
                break;
            }
            if (command == "list" || command == "LIST")
            {
                handleListCommand();
            }
            else if (command.starts_with("RETR ") || command.starts_with("retr "))
            {
                handleRetrCommand(command.substr(5));
            }
            else if (command.starts_with("UPLOAD ") || command.starts_with("upload "))
            {
                handleUploadCommand(command.substr(7));
            }
            else
            {
                // 把命令转为大写
                std::string upperCommand;
                for (const char c : command)
                {
                    if (c == ' ')
                    {
                        upperCommand += ' ' + command.substr(upperCommand.size() + 1);
                        break;
                    }
                    upperCommand += static_cast<char>(std::toupper(c));
                }

                require(sendData(upperCommand) > 0);
                if (receiveData(response) < 0)
                {
                    break;
                }
                std::cout << response << std::endl;
            }
        }
    }

private:
    static void showCommandHelp()
    {
        std::cout << "快捷指令列表：" << std::endl;
        std::cout << "  PWD               - 显示当前目录" << std::endl;
        std::cout << "  CWD <directory>   - 切换目录" << std::endl;
        std::cout << "  LIST              - 列出目录内容" << std::endl;
        std::cout << "  UPLOAD <filename>  - 上传文件" << std::endl;
        std::cout << "  RETR <filename>    - 下载文件" << std::endl;
        std::cout << "  QUIT             - 退出连接" << std::endl;
    }

    void handleListCommand() const
    {
        require(sendData("PASV") > 0);
        std::string response;
        require(receiveData(response) > 0);
        // 解析 PASV 响应获取数据连接信息
        size_t p1, p2;
        const size_t start = response.find('(');
        const size_t end = response.find(')');
        std::string pasvData = response.substr(start + 1, end - start - 1);
        std::ranges::replace(pasvData, ',', ' ');
        std::istringstream iss(pasvData);
        int h1, h2, h3, h4;
        iss >> h1 >> h2 >> h3 >> h4 >> p1 >> p2;
        const std::string dataIp = std::to_string(h1) + "." + std::to_string(h2) + "." +
            std::to_string(h3) + "." + std::to_string(h4);
        const auto dataPort = static_cast<uint16_t>(p1 * 256 + p2);

        // 建立数据连接
        Socket dataSocket;
        std::cout << "连接数据端口 " << dataIp << ":" << dataPort << std::endl;
        require(dataSocket.connect(dataIp, dataPort) > 0);

        // 发送 LIST 命令
        require(sendData("LIST") > 0);
        require(receiveData(response) > 0);
        std::cout << "服务器响应：" << response << std::endl;

        // 接收目录列表数据
        std::string listData;
        char buffer[BUFFER_SIZE];
        ssize_t bytesRead;
        while ((bytesRead = dataSocket.recv(buffer, sizeof(buffer), 0)) > 0)
        {
            listData.append(buffer, bytesRead);
        }
        std::cout << "目录列表数据:\n" << listData << std::endl;

        // 接收传输完成消息
        require(receiveData(response) > 0);
        std::cout << "服务器响应：" << response << std::endl;
    }

    void handleRetrCommand(std::string_view filepath) const
    {
        require(sendData("PASV") > 0);
        std::string response;
        require(receiveData(response) > 0);
        // 解析 PASV 响应获取数据连接信息
        size_t p1, p2;
        const size_t start = response.find('(');
        const size_t end = response.find(')');
        std::string pasvData = response.substr(start + 1, end - start - 1);
        std::ranges::replace(pasvData, ',', ' ');
        std::istringstream iss(pasvData);
        int h1, h2, h3, h4;
        iss >> h1 >> h2 >> h3 >> h4 >> p1 >> p2;
        const std::string dataIp = std::to_string(h1) + "." + std::to_string(h2) + "." +
            std::to_string(h3) + "." + std::to_string(h4);
        const auto dataPort = static_cast<uint16_t>(p1 * 256 + p2);

        // 建立数据连接
        Socket dataSocket;
        std::cout << "连接数据端口 " << dataIp << ":" << dataPort << std::endl;
        require(dataSocket.connect(dataIp, dataPort) > 0);

        // 发送 RETR 命令
        require(sendData("RETR " + std::string(filepath)) > 0);
        require(receiveData(response) > 0);
        std::cout << "服务器响应：" << response << std::endl;
        require(response.starts_with(DARA_CONNECTION_OK_PREFIX));

        // 创建本地文件保存接收到的数据
        std::filesystem::path path(filepath);
        auto* f = fopen(path.filename().string().c_str(), "wb");
        require(f != nullptr);

        // 接收文件数据
        char buffer[BUFFER_SIZE];
        ssize_t bytesRead;
        while ((bytesRead = dataSocket.recv(buffer, sizeof(buffer), 0)) > 0)
        {
            fwrite(buffer, 1, bytesRead, f);
        }
        std::cout << "接收到文件数据完毕" << std::endl;

        // 接收传输完成消息
        require(receiveData(response) > 0);
        std::cout << "服务器响应：" << response << std::endl;
        fclose(f);
    }

    void handleUploadCommand(std::string_view filepath) const
    {
        // 文件存在性检查
        std::filesystem::path path(filepath);
        if (!std::filesystem::exists(path))
        {
            std::cerr << "本地文件 " << filepath << " 不存在，无法上传。" << std::endl;
            return;
        }

        auto* f = fopen(path.string().c_str(), "rb");
        require(f != nullptr);

        require(sendData("PASV") > 0);
        std::string response;
        require(receiveData(response) > 0);
        // 解析 PASV 响应获取数据连接信息
        size_t p1, p2;
        const size_t start = response.find('(');
        const size_t end = response.find(')');
        std::string pasvData = response.substr(start + 1, end - start - 1);
        std::ranges::replace(pasvData, ',', ' ');
        std::istringstream iss(pasvData);
        int h1, h2, h3, h4;
        iss >> h1 >> h2 >> h3 >> h4 >> p1 >> p2;

        {
            const std::string serverIp = std::to_string(h1) + "." + std::to_string(h2) + "." +
                std::to_string(h3) + "." + std::to_string(h4);
            const auto serverPort = static_cast<uint16_t>(p1 * 256 + p2);
            // 建立数据连接
            Socket dataSocket;
            std::cout << "连接数据端口 " << serverIp << ":" << serverPort << std::endl;
            require(dataSocket.connect(serverIp, serverPort) > 0);
            // 发送 STOR 命令
            require(sendData("STOR " + path.filename().string()) > 0);
            require(receiveData(response) > 0);
            std::cout << "服务器响应：" << response << std::endl;
            require(response.starts_with(DARA_CONNECTION_OK_PREFIX) || response.starts_with("125"));

            // 读取并发送文件数据
            while (true)
            {
                char buffer[BUFFER_SIZE];
                const size_t bytesRead = fread(buffer, 1, sizeof(buffer), f);
                if (bytesRead > 0)
                {
                    ssize_t bytesSent = dataSocket.send(buffer, bytesRead, 0);
                    require(bytesSent >= 0);
                }
                if (bytesRead < sizeof(buffer))
                {
                    if (feof(f))
                    {
                        break;
                    }
                    perror("读取文件数据失败");
                    fclose(f);
                    return;
                }
            }
            std::cout << "发送文件数据完毕 " << std::endl;
        }

        // 接收传输完成消息
        require(receiveData(response) > 0);
        require(response.starts_with(TRANSFER_COMPLETE_PREFIX));
        std::cout << "服务器响应：" << response << std::endl;
        fclose(f);
    }

    Socket socket;
};


int main(const int argc, char* argv[])
{
    std::string serverIp = "127.0.0.1";
    std::uint16_t serverPort = 21;
    if (argc == 2)
    {
        std::string arg = argv[1];
        if (const size_t pos = arg.find(':'); pos != std::string::npos)
        {
            serverIp = arg.substr(0, pos);
            serverPort = std::stoi(arg.substr(pos + 1));
        }
    }
    else if (argc >= 3)
    {
        serverIp = argv[1];
        serverPort = std::stoi(argv[2]);
    }

    const ClientSession session;
    if (session.connectToServer(serverIp, serverPort) < 0)
    {
        std::cerr << "无法连接到FTP服务器 " << serverIp << ":" << serverPort << std::endl;
        return -1;
    }
    session.welcomeMessage();

    if (!session.login())
    {
        std::cerr << "登录失败" << std::endl;
        return -1;
    }

    session.loop();
}
