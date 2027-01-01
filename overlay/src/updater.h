#pragma once

#include <string>

// Looks for a new release on GitHub and installs it
namespace Updater
{
    enum class State
    {
        Idle,
        Checking,
        Available,
        Downloading,
        Installing,
        Installed,
        ReloadNeeded, // Installed, but the plugin didn't restart
        Failed,
    };

    // Goes online at most every 12 hours
    void Start();
    void Stop();

    void Install();
    void Cancel();

    State GetState();
    std::string GetVersion();
    std::string GetNotes(); // What is new in it
    int GetPercent();
}
