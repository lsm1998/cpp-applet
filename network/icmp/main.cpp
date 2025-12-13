#include "icmp.h"
#include <iostream>

int main(const int argc, char* argv[])
{
    if (argc < 2)
    {
        std::cerr << "Usage: " << argv[0] << " <ip>" << std::endl;
        return 1;
    }

    applet::network::icmp::Icmp icmp(argv[1]);
    icmp.ping();
}
