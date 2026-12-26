#pragma once

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

struct Config {
    // Ambient mode
    std::filesystem::path images = "images";  // relative to the config file
    double secondsPerImage = 120;
    double fadeSeconds = 2;
    std::string panel = "PactoTech";

    // Button LEDs
    std::string ledCommand;             // coinops-led; empty leaves the LEDs alone
    double idleGlowSeconds = 0;         // 0: attractModeTime from working_dir/settings.conf

    // The frontend to launch
    std::string command;                // run with /bin/sh -c
    std::filesystem::path workingDir;
    std::vector<std::pair<std::string, std::string>> environment;
    std::vector<std::string> before;    // shell commands run before each launch
    std::vector<std::string> afterReady;  // and once it is on screen, or has exited
    std::vector<std::string> readyWindows;  // titles that show it is on screen
    double settleSeconds = 0.5;         // extra wait once they exist
    double readyTimeoutSeconds = 20;
};

// Applies `key = value` lines to config. Returns a message for each bad line;
// the good lines still apply, so one typo does not stop the cabinet.
std::vector<std::string> parseConfig(const std::string& text, Config& config);
