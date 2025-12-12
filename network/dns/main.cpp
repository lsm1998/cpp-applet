#include "dns.h"
#include <iostream>

int main(const int argc, char* argv[])
{
    if (argc < 2)
    {
        std::cerr << "Usage: " << argv[0] << " <domain>" << std::endl;
        return 1;
    }

    const applet::network::dns::Dns dns(argv[1]);
    const auto res = dns.nslookup();
    std::cout << res.toString() << std::endl;
}
