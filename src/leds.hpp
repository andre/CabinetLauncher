#pragma once

#include <sys/types.h>

#include <deque>
#include <filesystem>
#include <string>

// Runs `<command> <argument>` (coinops-led), one at a time and in order, without
// waiting: it can block for seconds on a busy LED daemon.
class Leds {
public:
    explicit Leds(std::string command) : command_(std::move(command)) {}
    ~Leds() { flush(2000); }
    Leds(const Leds&) = delete;
    Leds& operator=(const Leds&) = delete;

    void send(const std::string& argument);
    void update();  // call often: starts the next command when one finishes
    bool busy() const { return pid_ > 0 || !queue_.empty(); }
    void flush(int timeoutMs);

private:
    std::string command_;  // empty: no LEDs
    std::deque<std::string> queue_;
    pid_t pid_ = -1;
};

// When to glow while the frontend sits idle. The state is what coinops-led
// records: "frontend", "attract" or "game ...".
class IdleGlow {
public:
    explicit IdleGlow(long long timeoutMs) : timeoutMs_(timeoutMs) {}

    void restart(long long nowMs) { lastInputMs_ = nowMs; }

    // The argument to send to coinops-led, or null. emulatorRunning is asked only
    // when about to glow.
    const char* update(long long nowMs, bool active, const std::string& state,
                       bool (*emulatorRunning)());

private:
    long long timeoutMs_;
    long long lastInputMs_ = 0;
    std::string previous_ = "frontend";
};

// coinops-led's state file, "frontend" if there is none.
std::string ledState();
// MAME, Hypseus or Supermodel is running; a backup in case the state is stale.
bool emulatorRunning();
// RetroFE's attractModeTime from its settings.conf, or `otherwise`.
double attractSeconds(const std::filesystem::path& settings, double otherwise);
