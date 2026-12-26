#pragma once

#include <sys/types.h>

#include "config.hpp"

// The launched frontend: one child process, leading its own process group so
// that whatever it starts (emulators, hooks) can be stopped along with it.
class Target {
public:
    Target() = default;
    ~Target() { stop(); }
    Target(const Target&) = delete;
    Target& operator=(const Target&) = delete;

    bool start(const Config& config);
    // True while the child is running; reaps it and logs why it ended.
    bool running();
    // SIGTERM to the group, then SIGKILL if it has not exited after two seconds.
    void stop();

private:
    pid_t pid_ = -1;
};
