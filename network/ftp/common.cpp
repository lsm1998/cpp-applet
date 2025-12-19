#include "common.h"
#include <iostream>
#include <map>

namespace applet::network::ftp
{
    void parseFtpConfig(std::string_view content)
    {
        std::map<std::string, std::string> configMap;

        // 分割为行
        size_t start = 0;
        size_t end = content.find('\n');
        while (end != std::string_view::npos)
        {
            auto line = std::string(content.substr(start, end - start));
            start = end + 1;
            end = content.find('\n', start);

            // 忽略空行和注释
            if (line.empty() || line[0] == '#')
                continue;

            // 寻找=符号
            const size_t eqPos = line.find('=');
            if (eqPos == std::string_view::npos)
                continue;
            configMap[line.substr(0, eqPos)] = line.substr(eqPos + 1);
        }

        // 处理配置项
        if (configMap.contains("enableAnonymousLogin"))
        {
            ConfigManager::GetInstance().enableAnonymousLogin = configMap["enableAnonymousLogin"] == "true" || configMap
            [
                "enableAnonymousLogin"] == "1";
        }
        if (configMap.contains("host"))
        {
            ConfigManager::GetInstance().host = std::string(configMap["host"]);
        }
        if (configMap.contains("port"))
        {
            ConfigManager::GetInstance().port = std::stoi(std::string(configMap["port"]));
        }
        if (configMap.contains("rootDirectory"))
        {
            ConfigManager::GetInstance().rootDirectory = std::string(configMap["rootDirectory"]);
        }

        int count = 1;
        while (true)
        {
            std::string key = "users." + std::to_string(count) + ".username";
            if (!configMap.contains(key))
            {
                break;
            }
            FtpUser user;
            user.username = std::string(configMap[key]);
            key = "users." + std::to_string(count) + ".password";
            if (configMap.contains(key))
            {
                user.password = std::string(configMap[key]);
            }
            key = "users." + std::to_string(count) + ".permissions";
            if (configMap.contains(key))
            {
                std::string_view perms = configMap[key];
                size_t permStart = 0;
                size_t permEnd = perms.find(',');
                while (permEnd != std::string_view::npos)
                {
                    user.permissions.insert(std::string(perms.substr(permStart, permEnd - permStart)));
                    permStart = permEnd + 1;
                    permEnd = perms.find(',', permStart);
                }
                // 插入最后一个权限
                user.permissions.insert(std::string(perms.substr(permStart)));
            }
            ConfigManager::GetInstance().users.push_back(std::move(user));
            ++count;
        }
    }
}
