#ifndef CPP_APPLET_ICMO_H
#define CPP_APPLET_ICMO_H

#include <string>
#include <functional>
#include <tuple>
#include <unistd.h>
#include <arpa/inet.h>

namespace applet::network::icmp
{
    constexpr uint8_t ICMP_ECHO_REQUEST = 8;
    constexpr uint8_t ICMP_ECHO_REPLY = 0;

    // ICMP 头部结构
#pragma pack(push, 1)
    struct IcmpHeader
    {
        // 类型
        uint8_t type;
        // 代码
        uint8_t code;
        // 校验和
        uint16_t checksum;
        // 标识符 (用于区分进程)
        uint16_t id;
        // 序列号
        uint16_t sequence;
    };
#pragma pack(pop)

    class Icmp
    {
    public:
        explicit Icmp(std::string host) : host(std::move(host))
        {
        }

        void ping();

        ~Icmp();

    private:
        ssize_t sendPing(pid_t pid, const sockaddr_in& destAddr);

        ssize_t recvPing(pid_t pid, std::string_view ip);

        static std::tuple<std::string, std::string> resolveFristHost(const std::string& host);

        static uint16_t calculateChecksum(void* buffer, size_t len);

        static int createSocket();

        std::string host;
        int fd{};
        int sequence{};
        std::chrono::steady_clock::time_point lastSendTime{};
        std::chrono::steady_clock::time_point lastRecvTime{};
    };
}


#endif //CPP_APPLET_ICMO_H
