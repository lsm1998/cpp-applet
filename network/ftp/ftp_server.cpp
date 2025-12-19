#include "handler.h"
#include "socket.h"
#include <iostream>
#include <fstream>
#include <thread>

int main(const int argc, char* argv[])
{
    using namespace applet::network::ftp;

    if (argc > 1) // 指定配置文件
    {
        std::cout << "Using config file: " << argv[1] << std::endl;
        std::fstream configFile(argv[1]);
        if (!configFile.is_open())
        {
            std::cerr << "Failed to open config file." << std::endl;
            return -1;
        }
        std::stringstream buffer;
        buffer << configFile.rdbuf();
        configFile.close();
        parseFtpConfig(buffer.str());
    }

    const Socket socket;

    auto config = ConfigManager::GetInstance();

    if (socket.bind(config.host, config.port) < 0)
    {
        std::cerr << "Failed to bind socket: " << strerror(errno) << " (Code: " << errno << ")" << std::endl;
        return -1;
    }

    if (socket.listen() < 0)
    {
        std::cerr << "Failed to listen on socket." << std::endl;
        return -1;
    }

    std::cout << "FTP Server is listening on " <<
        config.host << ":" <<
        config.port << std::endl;

    while (true)
    {
        sockaddr_in addr{};
        socklen_t len = sizeof(sockaddr_in);
        int client_fd;
        if ((client_fd = socket.accept(addr, &len)) < 0)
        {
            std::cerr << "Failed to accept connection." << std::endl;
            continue;
        }
        std::thread th(ftpServerHandler, addr, client_fd);
        th.detach();
    }
}
