#include "config.hpp"

#include <cstdlib>
#include <sstream>

namespace {

std::string trim(const std::string& s) {
    const auto first = s.find_first_not_of(" \t\r");
    if (first == std::string::npos) return "";
    return s.substr(first, s.find_last_not_of(" \t\r") - first + 1);
}

bool number(const std::string& value, double minimum, double& out) {
    char* end = nullptr;
    const double parsed = std::strtod(value.c_str(), &end);
    if (value.empty() || *end || !(parsed >= minimum)) return false;
    out = parsed;
    return true;
}

}  // namespace

std::vector<std::string> parseConfig(const std::string& text, Config& config) {
    std::vector<std::string> errors;
    std::istringstream lines(text);
    std::string line;
    for (int n = 1; std::getline(lines, line); ++n) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        const auto equals = line.find('=');
        const std::string key = trim(line.substr(0, equals));
        const std::string value = equals == std::string::npos ? "" : trim(line.substr(equals + 1));

        bool ok = equals != std::string::npos;
        if (!ok) {
        } else if (key == "images_dir") {
            config.images = value;
        } else if (key == "seconds_per_image") {
            ok = number(value, 1, config.secondsPerImage);
        } else if (key == "fade_seconds") {
            ok = number(value, 0.05, config.fadeSeconds);
        } else if (key == "panel") {
            config.panel = value;
        } else if (key == "led_command") {
            config.ledCommand = value;
        } else if (key == "idle_glow_seconds") {
            ok = number(value, 0, config.idleGlowSeconds);
        } else if (key == "command") {
            config.command = value;
        } else if (key == "working_dir") {
            config.workingDir = value;
        } else if (key.starts_with("env.") && key.size() > 4) {
            config.environment.emplace_back(key.substr(4), value);
        } else if (key == "before") {
            config.before.push_back(value);
        } else if (key == "after_ready") {
            config.afterReady.push_back(value);
        } else if (key == "ready_window") {
            config.readyWindows.push_back(value);
        } else if (key == "settle_seconds") {
            ok = number(value, 0, config.settleSeconds);
        } else if (key == "ready_timeout_seconds") {
            ok = number(value, 0, config.readyTimeoutSeconds);
        } else {
            ok = false;
        }
        if (!ok) errors.push_back("line " + std::to_string(n) + ": cannot use \"" + line + "\"");
    }
    return errors;
}
