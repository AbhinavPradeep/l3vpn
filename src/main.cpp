#include <iostream>
#include "tunnel.h"

int main(int argc, char* argv[]) {
    if (argc == 2) {
        try {
            Tunnel TUN(argv[1]);
            std::cout << "Created TUN" << "\n";
            TUN.up();
            for(;;) {};
        } catch (const TunnelNotCreated &err) {
            std::cerr << err.what() << "\n";
            return -1;
        }
        // Now just dump all network traffic
        return 0;
    }
    std::cerr << "Usage: ./l3vpn [device name]\n";
    return -1;
}