#pragma once

#include <cstddef>
#include <stdexcept>

inline void check(bool condition, const char* description)
{
    if (! condition)
        throw std::runtime_error(description);
}

extern thread_local bool countAllocations;
extern thread_local std::size_t allocations;
void testAudioBuffers();
void testPluginChain();
void testRealtimeState();
