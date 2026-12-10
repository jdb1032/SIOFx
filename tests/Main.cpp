#include "Test.h"
#include <iostream>

int main()
{
    try
    {
        testAudioBuffers();
        testPluginChain();
        testRealtimeState();
        std::cout << "Mono routing, serial processing, fault recovery and real-time stress passed.\n";
    }
    catch (const std::exception& failure)
    {
        std::cerr << failure.what() << '\n';
        return 1;
    }
}
