#include "dns.h"
#include <unistd.h>
#include <iostream>
#include <sstream>
#include <cstring>
#include <arpa/inet.h>
#include <random>

namespace applet::network::dns
{
    std::string ResolveResult::toString() const
    {
        std::stringstream result;
        result << "Server:\t\t" << server << "\n";
        result << "Address:\t" << address << "\n\n";

        if (answers.empty())
        {
            result << "*** No valid answers found ***\n";
        }
        else
        {
            result << "Non-authoritative answer:\n";
            for (const auto& [name, addr] : answers)
            {
                result << "Name:\t" << name << "\n";
                result << "Address:\t" << addr << "\n";
            }
        }
        return result.str();
    }

    ResolveResult Dns::nslookup() const
    {
        sockaddr_in dest{};
        const int fd = createSocket(dest);
        if (fd < 0)
        {
            perror("Socket creation failed");
            return {};
        }

        const auto packet = buildPacket(domain);
        constexpr socklen_t destLen = sizeof(dest);

        const ssize_t sendSize = sendto(fd, packet.data(), packet.size(), 0,
                                        reinterpret_cast<sockaddr*>(&dest), destLen);
        if (sendSize < 0)
        {
            perror("Sendto failed");
            close(fd);
            return {};
        }

        // 接收响应
        uint8_t buffer[DNS_RESPONSE_MAX_SIZE];
        const ssize_t recvSize = recvfrom(fd, buffer, sizeof(buffer), 0, nullptr, nullptr);

        close(fd);

        if (recvSize < 0)
        {
            // 超时或错误
            return {};
        }

        // 解析响应
        return parseResponse(buffer, static_cast<size_t>(recvSize));
    }

    std::vector<uint8_t> Dns::buildPacket(const std::string_view domain)
    {
        std::vector<uint8_t> packet;

        // 构建 DNS Header
        DnsHeader dns_header{};
        buildDnsHeader(dns_header);
        packet.insert(packet.end(),
                      reinterpret_cast<uint8_t*>(&dns_header),
                      reinterpret_cast<uint8_t*>(&dns_header) + sizeof(DnsHeader));

        // 构建 Question Section
        auto formatted_domain = formatDomainName(domain);
        packet.insert(packet.end(), formatted_domain.begin(), formatted_domain.end());

        // 查询类型和类
        uint16_t qtype = htons(DNS_QUERY_TYPE_A);
        uint16_t qclass = htons(DNS_QUERY_CLASS_IN);

        packet.insert(packet.end(), reinterpret_cast<uint8_t*>(&qtype), reinterpret_cast<uint8_t*>(&qtype) + 2);
        packet.insert(packet.end(), reinterpret_cast<uint8_t*>(&qclass), reinterpret_cast<uint8_t*>(&qclass) + 2);

        return packet;
    }

    void Dns::buildDnsHeader(DnsHeader& dns_header)
    {
        dns_header.id = htons(generateRandomDnsID());
        dns_header.flags = htons(DNS_FLAG_QUERY);
        dns_header.qd_count = htons(1);
        dns_header.an_count = 0;
        dns_header.ns_count = 0;
        dns_header.ar_count = 0;
    }

    std::vector<uint8_t> Dns::formatDomainName(std::string_view domain)
    {
        std::vector<uint8_t> buffer;
        size_t start = 0;
        size_t end = 0;

        // 分割域名并添加长度前缀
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

    int Dns::createSocket(sockaddr_in& dest)
    {
        const int fd = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (fd < 0) return -1;

        // 设置 2 秒接收超时
        constexpr timeval tv{2, 0};
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

        std::memset(&dest, 0, sizeof(dest));
        dest.sin_family = AF_INET;
        dest.sin_port = htons(DNS_PORT);
        inet_pton(AF_INET, DNS_SERVER_IP, &dest.sin_addr);
        return fd;
    }

    uint16_t Dns::readU16(const uint8_t* ptr)
    {
        uint16_t val;
        std::memcpy(&val, ptr, sizeof(uint16_t));
        return ntohs(val);
    }

    // 核心解码函数：处理 DNS 压缩指针 (0xC0)
    std::string Dns::decodeDomainName(const uint8_t* buffer, const size_t size, size_t& offset)
    {
        std::string name;
        bool jumped = false;
        size_t original_offset = 0;
        size_t current_offset = offset;
        int jump_count = 0; // 防止无限循环

        while (true)
        {
            if (current_offset >= size) return "";

            const uint8_t len = buffer[current_offset];

            // 1. 压缩指针
            if ((len & 0xC0) == 0xC0)
            {
                if (current_offset + 1 >= size) return "";

                // 计算跳转位置
                const uint16_t ptr_val = readU16(buffer + current_offset);
                const size_t target_offset = ptr_val & 0x3FFF;

                if (!jumped)
                {
                    // 只有第一次跳转时记录原始位置，用于解析完后返回
                    original_offset = current_offset + 2;
                    jumped = true;
                }

                current_offset = target_offset;

                if (++jump_count > 10) return ""; // 防御攻击
                continue;
            }

            // 2. 结束符
            if (len == 0)
            {
                if (!jumped) original_offset = current_offset + 1;
                break;
            }

            // 3. 普通标签
            current_offset++;
            if (current_offset + len > size) return "";

            if (!name.empty()) name += ".";
            name.append(reinterpret_cast<const char*>(buffer + current_offset), len);
            current_offset += len;
        }

        // 更新外部 offset
        offset = original_offset;
        return name;
    }

    ResolveResult Dns::parseResponse(const uint8_t* buffer, const size_t size)
    {
        ResolveResult result;
        size_t offset = 0;

        if (size < sizeof(DnsHeader)) return result;

        // 1. 解析 Header
        DnsHeader dns_header{};
        std::memcpy(&dns_header, buffer, sizeof(DnsHeader));
        offset += sizeof(DnsHeader);

        int qd_count = ntohs(dns_header.qd_count);
        int an_count = ntohs(dns_header.an_count);

        // 2. 跳过 Question Section
        for (int i = 0; i < qd_count; ++i)
        {
            decodeDomainName(buffer, size, offset);
            offset += 4;
        }

        // 3. 解析 Answer Section
        for (int i = 0; i < an_count; ++i)
        {
            if (offset >= size) break;

            // 解析记录名 (例如 www.baidu.com)
            std::string record_name = decodeDomainName(buffer, size, offset);

            if (offset + 10 > size) break; // 头部长度不足

            uint16_t type = readU16(buffer + offset);
            offset += 2;
            // uint16_t clazz = readU16(buffer + offset);
            offset += 2;
            offset += 4; // TTL (跳过)
            uint16_t data_len = readU16(buffer + offset);
            offset += 2;

            if (offset + data_len > size) break;

            // 记录 RDATA 开始位置，确保最后强制对其
            size_t rdata_start = offset;

            if (type == DNS_QUERY_TYPE_A && data_len == 4)
            {
                char ip_str[INET_ADDRSTRLEN];
                inet_ntop(AF_INET, buffer + offset, ip_str, sizeof(ip_str));
                result.answers.emplace_back(record_name, std::string(ip_str));
            }
            else if (type == DNS_QUERY_TYPE_CNAME)
            {
                // CNAME 的数据部分也是域名，需要解码
                size_t temp_offset = offset;
                std::string cname = decodeDomainName(buffer, size, temp_offset);
                result.answers.emplace_back(record_name, cname);
            }

            // 强制跳到下一条记录的开始 (无论 RDATA 解析是否消耗了字节)
            offset = rdata_start + data_len;
        }

        result.server = DNS_SERVER_IP;
        result.address = DNS_SERVER_IP + std::string("#") + std::to_string(DNS_PORT);
        return result;
    }
}
