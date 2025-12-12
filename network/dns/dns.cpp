#include "dns.h"
#include <unistd.h>
#include <iostream>
#include <sstream>

namespace applet::network::dns
{
    std::string ResolveResult::toString() const
    {
        // Server:         fe80::1%14
        // Address:        fe80::1%14#53
        // Non-authoritative answer:
        // Name:   www.lsm1998.com
        // Address: 124.223.1.93
        std::stringstream result;
        result << "Server:\t\t" + server + "\n";
        result << "Address:\t" + address + "\n";
        result << "Non-authoritative answer:\n";
        for (const auto& answer : answers)
        {
            result << "Address:\t" + answer + "\n";
        }
        return result.str();
    }

    ResolveResult Dns::nslookup() const
    {
        sockaddr_in dest{};
        const int fd = socket(dest);
        if (fd < 0)
        {
            return {};
        }
        const auto packet = buidlPacket(domain);
        const ssize_t sendSize = sendto(fd, packet.data(), packet.size(), 0,
                                        reinterpret_cast<sockaddr*>(&dest), sizeof(dest));
        if (sendSize < 0)
        {
            close(fd);
            return {};
        }

        // 接收响应
        uint8_t buffer[DNS_RESPONSE_MAX_SIZE];
        const ssize_t recvSize = recvfrom(fd, buffer, sizeof(buffer), 0, nullptr, nullptr);
        if (recvSize < 0)
        {
            close(fd);
            return {};
        }
        buffer[recvSize] = '\0';
        close(fd);

        // 解析响应
        return parseResponse(buffer, static_cast<size_t>(recvSize));
    }

    std::vector<uint8_t> Dns::buidlPacket(const std::string_view domain)
    {
        // 构建DNS 查询包
        std::vector<uint8_t> packet;

        // 构建DNS 查询Header
        DnsHeader dns_header{};
        buildDnsHeader(dns_header);

        auto formatted_domain = formatDomainName(domain);

        // 构建DNS 查询问题部分
        DnsQuestion dns_question{};
        dns_question.qtype = htons(DNS_QUERY_TYPE_A);
        dns_question.qclass = htons(DNS_QUERY_CLASS_IN);

        // 将DNS Header 添加到包中
        packet.insert(packet.end(),
                      reinterpret_cast<uint8_t*>(&dns_header),
                      reinterpret_cast<uint8_t*>(&dns_header) + sizeof(DnsHeader));

        // 将格式化后的域名添加到包中
        packet.insert(packet.end(),
                      formatted_domain.begin(),
                      formatted_domain.end());

        // 将DNS 查询问题部分添加到包中
        packet.insert(packet.end(),
                      reinterpret_cast<uint8_t*>(&dns_question),
                      reinterpret_cast<uint8_t*>(&dns_question) + sizeof(DnsQuestion));
        return packet;
    }

    void Dns::buildDnsHeader(DnsHeader& dns_header)
    {
        // 设置事务ID
        dns_header.id = generateRandomDnsID();
        // 标准查询
        dns_header.flags = htons(DNS_FLAG_QUERY);
        // 问题数为1
        dns_header.qd_count = htons(1);
        // 回答数、授权记录数和附加记录数为0
        dns_header.an_count = 0;
        dns_header.ns_count = 0;
        dns_header.ar_count = 0;
    }

    std::vector<uint8_t> Dns::formatDomainName(std::string_view domain)
    {
        std::vector<uint8_t> buffer;
        size_t start = 0;
        size_t end = 0;

        while ((end = domain.find('.', start)) != std::string::npos)
        {
            auto len = static_cast<uint8_t>(end - start);
            buffer.push_back(len);
            for (size_t i = start; i < end; ++i)
            {
                buffer.push_back(domain[i]);
            }
            start = end + 1;
        }

        if (start < domain.length())
        {
            const auto len = static_cast<uint8_t>(domain.length() - start);
            buffer.push_back(len);
            for (size_t i = start; i < domain.length(); ++i)
            {
                buffer.push_back(domain[i]);
            }
        }
        buffer.push_back(0x00);
        return buffer;
    }

    uint16_t Dns::generateRandomDnsID()
    {
        thread_local std::random_device rd;

        thread_local std::mt19937 gen(rd());

        std::uniform_int_distribution<uint16_t> dis(0, 65535);
        return dis(gen);
    }

    int Dns::socket(sockaddr_in& dest)
    {
        const int fd = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (fd < 0)
        {
            return -1;
        }
        dest.sin_family = AF_INET;
        dest.sin_port = htons(DNS_PORT);
        inet_pton(AF_INET, DNS_SERVER_IP, &dest.sin_addr);
        return fd;
    }

    ResolveResult Dns::parseResponse(const uint8_t* buffer, const size_t size)
    {
        ResolveResult result;
        size_t offset = 0;

        if (size < sizeof(DnsHeader))
        {
            return result;
        }

        // 解析DNS Header
        const DnsHeader* dns_header = reinterpret_cast<const DnsHeader*>(buffer);
        offset += sizeof(DnsHeader);

        // 跳过查询部分
        for (int i = 0; i < ntohs(dns_header->qd_count); ++i)
        {
            while (offset < size && buffer[offset] != 0)
            {
                offset += buffer[offset] + 1;
            }
            offset += 5; // 跳过 null byte, qtype 和 qclass
        }

        // 解析回答部分
        for (int i = 0; i < ntohs(dns_header->an_count); ++i)
        {
            if (offset + 12 > size)
            {
                return result;
            }

            offset += 2;
            const uint16_t type = ntohs(*reinterpret_cast<const uint16_t*>(buffer + offset));
            offset += 2;
            offset += 2;
            offset += 4;
            const uint16_t data_len = ntohs(*reinterpret_cast<const uint16_t*>(buffer + offset));
            offset += 2;

            if (type == DNS_QUERY_TYPE_A && data_len == 4)
            {
                char ip_str[INET_ADDRSTRLEN];
                inet_ntop(AF_INET, buffer + offset, ip_str, sizeof(ip_str));
                result.answers.emplace_back(ip_str);
            }
            offset += data_len;
        }

        result.server = DNS_SERVER_IP;
        result.address = DNS_SERVER_IP + std::string("#") + std::to_string(DNS_PORT);
        return result;
    }
}
