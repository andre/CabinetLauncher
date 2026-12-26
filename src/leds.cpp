#include "leds.hpp"

#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>

extern char** environ;

void Leds::send(const std::string& argument) {
    if (command_.empty()) return;
    queue_.push_back(argument);
    update();
}

void Leds::update() {
    if (pid_ > 0) {
        int status = 0;
        const pid_t result = waitpid(pid_, &status, WNOHANG);
        if (result == 0) return;
        if (result == pid_ && status != 0) std::fprintf(stderr, "leds: command failed\n");
        pid_ = -1;
    }
    if (queue_.empty()) return;

    const std::string argument = queue_.front();
    queue_.pop_front();
    char* const argv[] = {const_cast<char*>(command_.c_str()), const_cast<char*>(argument.c_str()),
                          nullptr};
    // Its own process group, so that Ctrl-C on the launcher does not cut it off.
    posix_spawnattr_t attributes;
    posix_spawnattr_init(&attributes);
    posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETPGROUP);
    const int error = posix_spawn(&pid_, argv[0], nullptr, &attributes, argv, environ);
    posix_spawnattr_destroy(&attributes);
    if (error != 0) {
        std::fprintf(stderr, "leds: cannot run %s: %s\n", argv[0], std::strerror(error));
        pid_ = -1;
    }
}

void Leds::flush(int timeoutMs) {
    for (int waited = 0; busy() && waited < timeoutMs; waited += 20) {
        update();
        usleep(20000);
    }
}

const char* IdleGlow::update(long long nowMs, bool active, const std::string& state,
                             bool (*emulatorRunning)()) {
    // Back from a game: restart the idle clock.
    if (state != previous_ && state != "attract") lastInputMs_ = nowMs;
    previous_ = state;

    if (active) {
        lastInputMs_ = nowMs;
        return state == "attract" ? "frontend" : nullptr;
    }
    if (state == "frontend" && nowMs - lastInputMs_ >= timeoutMs_ && !emulatorRunning()) {
        return "attract";
    }
    return nullptr;
}

std::string ledState() {
    const char* runtime = std::getenv("XDG_RUNTIME_DIR");
    std::ifstream file(std::string(runtime ? runtime : "") + "/coinops-led/state");
    std::string state;
    return std::getline(file, state) && !state.empty() ? state : "frontend";
}

bool emulatorRunning() {
    std::error_code error;
    for (std::filesystem::directory_iterator it("/proc", error), end; !error && it != end;
         it.increment(error)) {
        std::ifstream file(it->path() / "comm");
        std::string name;
        if (std::getline(file, name) &&
            (name == "mame" || name == "hypseus.bin" || name == "supermodel")) {
            return true;
        }
    }
    return false;
}

double attractSeconds(const std::filesystem::path& settings, double otherwise) {
    std::ifstream file(settings);
    std::string line;
    double seconds = otherwise;
    while (std::getline(file, line)) {
        const auto equals = line.find('=');
        const auto first = line.find_first_not_of(" \t");
        if (equals == std::string::npos || line.compare(first, 15, "attractModeTime") != 0) continue;
        if (line.find_first_not_of(" \t", first + 15) != equals) continue;
        const double value = std::strtod(line.c_str() + equals + 1, nullptr);
        if (value >= 1) seconds = value;
    }
    return seconds;
}
