#pragma once

#include <cstdint>

// Runs one thread at a time, in an order that only depends on the seed. The time jumps to whatever happens next.
namespace Simulation
{
    constexpr std::uint64_t Us = 1000ULL;
    constexpr std::uint64_t Ms = 1000ULL * Us;
    constexpr std::uint64_t Sec = 1000ULL * Ms;

    void Start(std::uint32_t seed);
    std::uint64_t Now();
    std::uint32_t Random(std::uint32_t max);

    void Sleep(std::uint64_t ns);
    bool Wait(const void* object, std::uint64_t timeoutNs);
    void Wake(const void* object);

    void Call();

    int GetThreadCount();
}
