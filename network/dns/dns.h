#ifndef CPP_APPLET_DNS_H
#define CPP_APPLET_DNS_H

#include <cstdint>
#include <random>
#include <string_view>
#include <arpa/inet.h>

namespace applet::network::dns
{
    // 标准查询
    constexpr auto DNS_FLAG_QUERY = 0x0100;

    // 查询类型 A
    constexpr auto DNS_QUERY_TYPE_A = 1;

    // 查询类 IN
    constexpr auto DNS_QUERY_CLASS_IN = 1;

    // 查询类型 CNAME
    constexpr uint16_t DNS_QUERY_TYPE_CNAME = 5;

    // DNS 端口号
    constexpr auto DNS_PORT = 53;

    // Google 公共 DNS 服务器 IP 地址
    constexpr auto DNS_SERVER_IP = "8.8.8.8";

    // DNS 回复报文最大长度
    constexpr auto DNS_RESPONSE_MAX_SIZE = 512;

#pragma pack(push, 1)
    struct DnsHeader
    {
        // 事务 ID，由客户端生成，服务器原样返回，用于匹配请求和响应
        uint16_t id;
        // 标志字段，包含查询/响应标志、操作码、授权回答等信息
        uint16_t flags;
        // 问题数，表示查询部分包含的问题数量
        uint16_t qd_count;
        // 回答数，表示回答部分包含的资源记录数量
        uint16_t an_count;
        // 授权记录数，表示授权部分包含的资源记录数量
        uint16_t ns_count;
        // 附加记录数，表示附加部分包含的资源记录数量
        uint16_t ar_count;
    };

    struct DnsQuestion
    {
        // 查询类型，例如 A、AAAA、CNAME 等
        uint16_t qtype;
        // 查询类，通常为 IN（互联网）
        uint16_t qclass;
    };
#pragma pack(pop)

    struct ResolveResult
    {
        std::string server;
        std::string address;
        std::vector<std::pair<std::string, std::string>> answers;

        [[nodiscard]] std::string toString() const;
    };

    class Dns
    {
    public:
        explicit Dns(const std::string_view domain) : domain(domain)
        {
        }

        virtual ~Dns() = default;

        [[nodiscard]] ResolveResult nslookup() const;

    private:
        // 构建 DNS 查询包
        static std::vector<uint8_t> buildPacket(std::string_view domain);

        // 构建 DNS 查询 Header
        static void buildDnsHeader(DnsHeader& dns_header);

        // 格式化域名为 DNS 查询格式
        static std::vector<uint8_t> formatDomainName(std::string_view domain);

        // 生成随机的 DNS 事务 ID
        static uint16_t generateRandomDnsID();

        // 创建 UDP 套接字并设置目标地址
        static int createSocket(sockaddr_in& dest);

        // 读取网络字节序的 16 位整数
        static uint16_t readU16(const uint8_t* ptr);

        // 解码域名
        static std::string decodeDomainName(const uint8_t* buffer, size_t size, size_t& offset);

        // 解析 DNS 响应包
        static ResolveResult parseResponse(const uint8_t* buffer, size_t size);

        std::string_view domain;
    };
}

#endif //CPP_APPLET_DNS_H
