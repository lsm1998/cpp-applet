#include "icmp.h"

#include <iomanip>
#include <iostream>
#include <netdb.h>
#include <arpa/inet.h>
#include <thread>
#include <unistd.h>
#include <netinet/ip.h>

namespace applet::network::icmp
{
    void Icmp::ping()
    {
        // 解析域名
        auto [ip,err] = resolveFristHost(host);
        if (!err.empty())
        {
            std::cerr << err << std::endl;
            return;
        }

        // 创建socket
        fd = createSocket();
        if (fd < 0)
        {
            perror("Socket creation failed (Root privileges required?)");
            return;
        }

        std::cout << "PING " << host << " (" << ip << "): " << 32 << " data bytes" << std::endl;

        const auto pid = getpid();

        sockaddr_in destAddr{};
        destAddr.sin_family = AF_INET;
        destAddr.sin_port = 0;
        if (inet_pton(AF_INET, ip.data(), &destAddr.sin_addr) <= 0)
        {
            std::cerr << "Invalid IP format: " << ip << std::endl;
            return;
        }

        while (true)
        {
            // 发送icmp数据包
            if (sendPing(pid, destAddr) <= 0)
            {
                perror("Send failed");
                break;
            }
            // 接收icmp数据包
            if (recvPing(pid, ip) <= 0)
            {
                if (errno == EAGAIN || errno == EWOULDBLOCK)
                {
                    std::cerr << "错误: 请求超时 (Timeout)" << std::endl;
                    continue;
                }
                perror("Recv failed");
                break;
            }
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
    }

    Icmp::~Icmp()
    {
        if (fd > 0)
        {
            close(fd);
            fd = -1;
        }
    }

    ssize_t Icmp::sendPing(pid_t pid, const sockaddr_in& destAddr)
    {
        char packet[64]{};
        memset(packet, 0, sizeof(packet));

        auto* icmp = reinterpret_cast<IcmpHeader*>(packet);
        icmp->type = ICMP_ECHO_REQUEST;
        icmp->code = 0;
        icmp->id = htons(pid);
        icmp->sequence = htons(++sequence);
        icmp->checksum = 0;

        const auto data = "HelloPing";
        const size_t dataLen = strlen(data);
        memcpy(packet + sizeof(IcmpHeader), data, dataLen);

        // 计算校验和 (Header + Data)
        icmp->checksum = calculateChecksum(packet, sizeof(IcmpHeader) + dataLen);

        // 记录发送时间
        lastSendTime = std::chrono::high_resolution_clock::now();

        return sendto(fd, packet, sizeof(IcmpHeader) + dataLen, 0,
                      reinterpret_cast<const sockaddr*>(&destAddr), sizeof(destAddr));
    }

    ssize_t Icmp::recvPing(pid_t pid, const std::string_view ip)
    {
        char buffer[1024];
        sockaddr_in from_addr{};
        socklen_t addr_len = sizeof(from_addr);

        const ssize_t n = recvfrom(fd, buffer, sizeof(buffer), 0,
                                   reinterpret_cast<struct sockaddr*>(&from_addr), &addr_len);
        if (n <= 0)
        {
            return n;
        }
        lastRecvTime = std::chrono::high_resolution_clock::now();

        // 获取IP头部长度
        const auto* ipHdr = reinterpret_cast<struct ip*>(buffer);
        const int ipHeaderLen = ipHdr->ip_hl * 4;

        // 定位ICMP头部
        if (auto* icmp = reinterpret_cast<IcmpHeader*>(buffer + ipHeaderLen); icmp->type == ICMP_ECHO_REPLY && icmp->id
            == htons(pid))
        {
            // 计算 RTT
            const auto duration = std::chrono::duration_cast<std::chrono::microseconds>(lastRecvTime - lastSendTime);
            const double rttMs = static_cast<double>(duration.count()) / 1000.0;

            std::cout << n - ipHeaderLen << " bytes from "
                << ip << ": icmp_seq=" << ntohs(icmp->sequence)
                << " ttl=" << static_cast<int>(ipHdr->ip_ttl)
                << " time=" << std::fixed << std::setprecision(2) << rttMs << " ms"
                << std::endl;
        }
        return n;
    }

    std::tuple<std::string, std::string> Icmp::resolveFristHost(const std::string& host)
    {
        constexpr addrinfo hints{
            .ai_family = AF_UNSPEC,
            .ai_socktype = SOCK_STREAM,
        };

        addrinfo* resRaw = nullptr;
        if (const int result = getaddrinfo(host.c_str(), nullptr, &hints, &resRaw); result != 0)
        {
            return {"", std::format("ping: cannot resolve {}: {}", host, gai_strerror(result))};
        }

        // 自动管理资源
        const std::unique_ptr<addrinfo, void(*)(addrinfo*)> resPtr(resRaw, freeaddrinfo);

        char ipStr[INET6_ADDRSTRLEN];

        for (const addrinfo* ptr = resPtr.get(); ptr != nullptr; ptr = ptr->ai_next)
        {
            const void* addrPtr = nullptr;

            if (ptr->ai_family == AF_INET)
            {
                const auto* ipv4 = reinterpret_cast<struct sockaddr_in*>(ptr->ai_addr);
                addrPtr = &ipv4->sin_addr;
            }
            else if (ptr->ai_family == AF_INET6)
            {
                const auto* ipv6 = reinterpret_cast<struct sockaddr_in6*>(ptr->ai_addr);
                addrPtr = &ipv6->sin6_addr;
            }

            if (addrPtr)
            {
                if (inet_ntop(ptr->ai_family, addrPtr, ipStr, sizeof(ipStr)))
                {
                    return {ipStr, ""};
                }
            }
        }

        return {"", std::format("ping: cannot resolve {}: No address associated with name", host)};
    }

    uint16_t Icmp::calculateChecksum(void* buffer, size_t len)
    {
        auto* buf = static_cast<uint16_t*>(buffer);
        uint32_t sum = 0;

        while (len > 1)
        {
            sum += *buf++;
            len -= 2;
        }

        if (len == 1)
        {
            sum += *static_cast<uint8_t*>(static_cast<void*>(buf));
        }

        sum = (sum >> 16) + (sum & 0xFFFF);
        sum += sum >> 16;
        return static_cast<uint16_t>(~sum);
    }

    int Icmp::createSocket()
    {
        // 创建SOCK_RAW类型
        const int fd = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP);
        if (fd < 0)
        {
            return -1;
        }

        // 设置1秒超时
        timeval tv{};
        tv.tv_sec = 1;
        tv.tv_usec = 0;
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        return fd;
    }
}
