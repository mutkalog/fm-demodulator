#include "receiver.h"
#include <iostream>

int main()
{
    // Receiver recv(20e6, 89.3e6);
    Receiver recv(20e6, 2412e6);
    auto buf = recv.Receive();
    for (const auto& v : buf) {
        std::cout << v << std::endl;
    }

}
