#include <cstdlib>
#include <cstring>
#include <string>
#include <map>
#include <sched.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include "simulation.h"
#include "test.h"

Test* Test::first = nullptr;
int g_failedChecks = 0;

// tests [part of a name] [number of seeds] [first seed]
int main(int argc, char** argv)
{
    const char* const filter = argc > 1 ? argv[1] : "";
    const int seedCount = argc > 2 ? std::atoi(argv[2]) : 10;
    const int firstSeed = argc > 3 ? std::atoi(argv[3]) : 1;
    const int maxRunning = static_cast<int>(std::max(1U, std::thread::hardware_concurrency()));

    std::map<pid_t, std::string> running;
    int count = 0;
    int failedCount = 0;
    const auto waitForOne = [&]
    {
        int status = 0;
        const pid_t pid = wait(&status);
        if(!WIFEXITED(status) || WEXITSTATUS(status))
        {
            std::printf("FAILED %s%s\n", running[pid].c_str(), WIFSIGNALED(status) ? " (crashed, or took too long)" : "");
            failedCount++;
        }
        running.erase(pid);
    };

    for(const Test* test = Test::first; test; test = test->next)
    {
        for(int seed = firstSeed; std::strstr(test->name, filter) && seed < firstSeed + seedCount; seed++)
        {
            if(static_cast<int>(running.size()) == maxRunning)
            {
                waitForOne();
            }
            std::fflush(nullptr);
            const pid_t pid = fork();
            if(!pid)
            {
                alarm(60);
                cpu_set_t cores;
                CPU_ZERO(&cores);
                CPU_SET(count % maxRunning, &cores);
                sched_setaffinity(0, sizeof(cores), &cores);
                Simulation::Start(static_cast<std::uint32_t>(seed));
                test->run();
                std::fflush(nullptr);
                std::_Exit(g_failedChecks ? 1 : 0);
            }
            running[pid] = std::string(test->name) + ", seed " + std::to_string(seed);
            count++;
        }
    }
    while(!running.empty())
    {
        waitForOne();
    }

    std::printf("%d of %d runs failed\n", failedCount, count);
    return failedCount ? 1 : 0;
}
