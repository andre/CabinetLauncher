#include "activity.hpp"

#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <filesystem>

namespace {

// Not player input: system buttons, audio jacks, the beeper.
constexpr const char* kIgnored[] = {"Power Button", "Sleep Button", "Video Bus", "PC Speaker",
                                    "HD-Audio", "HDA "};
constexpr int kStickThreshold = 16000;  // only a deliberate push of a stick
constexpr long long kRescanMs = 10000;

long long nowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

}  // namespace

bool isActivity(const input_event& event) {
    switch (event.type) {
        case EV_KEY: return event.value == 1;  // a press, not release or autorepeat
        case EV_REL: return event.value != 0;  // trackball, spinner, mouse
        case EV_ABS:
            if (event.code == ABS_HAT0X || event.code == ABS_HAT0Y) return event.value != 0;
            if (event.code == ABS_X || event.code == ABS_Y || event.code == ABS_RX ||
                event.code == ABS_RY) {
                return std::abs(event.value) >= kStickThreshold;
            }
            return false;
        default: return false;
    }
}

ActivityMonitor::~ActivityMonitor() {
    for (const auto& [fd, path] : devices_) close(fd);
}

void ActivityMonitor::scan() {
    nextScanMs_ = nowMs() + kRescanMs;
    std::error_code error;
    for (std::filesystem::directory_iterator it("/dev/input", error), end; !error && it != end;
         it.increment(error)) {
        const std::string path = it->path().string();
        if (!it->path().filename().string().starts_with("event")) continue;

        bool known = false;
        for (const auto& [fd, open] : devices_) known = known || open == path;
        if (known) continue;

        const int fd = ::open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        char name[256] = {};
        ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name);
        bool ignored = false;
        for (const char* part : kIgnored) {
            ignored = ignored || std::string(name).find(part) != std::string::npos;
        }
        if (ignored) {
            close(fd);
            continue;
        }
        devices_.emplace(fd, path);
    }
}

bool ActivityMonitor::poll() {
    if (nowMs() >= nextScanMs_) scan();

    bool active = false;
    for (auto it = devices_.begin(); it != devices_.end();) {
        input_event events[64];
        ssize_t bytes;
        while ((bytes = read(it->first, events, sizeof(events))) > 0) {
            for (std::size_t i = 0; i < bytes / sizeof(input_event); ++i) {
                active = active || isActivity(events[i]);
            }
        }
        if (bytes == 0 || (errno != EAGAIN && errno != EINTR)) {  // unplugged
            close(it->first);
            it = devices_.erase(it);
        } else {
            ++it;
        }
    }
    return active;
}
