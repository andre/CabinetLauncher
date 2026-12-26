#include "panel.hpp"

#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <filesystem>

namespace {

// Left/right on the hat and on both analog sticks. Triggers are not directions.
constexpr int kDirectionAxes[] = {ABS_HAT0X, ABS_X, ABS_RX};
constexpr long long kRescanMs = 2000;

long long nowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

}  // namespace

int PanelDecoder::direction(const Axis& axis, int value) {
    const int offset = value - axis.centre;
    const int distance = offset < 0 ? -offset : offset;
    if (distance >= axis.engage) return offset < 0 ? -1 : 1;
    if (distance <= axis.release) return 0;
    return axis.direction;  // in between: unchanged, so a noisy stick does not repeat
}

void PanelDecoder::setAxis(int code, int minimum, int maximum, int value) {
    Axis axis;
    axis.centre = (minimum + maximum + 1) / 2;
    const int half = (maximum - minimum) / 2;
    axis.engage = half / 2 > 0 ? half / 2 : 1;
    axis.release = half / 4;
    axis.direction = direction(axis, value);
    axes_[code] = axis;
}

void PanelDecoder::feed(const input_event& event, std::vector<Action>& actions) {
    // After the kernel drops events, ignore the rest of the packet and forget
    // held buttons, whose releases may be lost.
    if (event.type == EV_SYN) {
        if (event.code == SYN_DROPPED) {
            dropped_ = true;
            pressed_.clear();
        } else if (event.code == SYN_REPORT) {
            dropped_ = false;
        }
        return;
    }
    if (dropped_) return;

    if (event.type == EV_KEY) {
        if (event.value == 1) {
            pressed_.insert(event.code);
        } else if (event.value == 0 && pressed_.erase(event.code) > 0) {
            actions.push_back(Action::Launch);
        }
    } else if (event.type == EV_ABS) {
        const auto found = axes_.find(event.code);
        if (found == axes_.end()) return;
        Axis& axis = found->second;
        const int now = direction(axis, event.value);
        if (now != 0 && now != axis.direction) actions.push_back(Action::Advance);
        axis.direction = now;
    }
}

Panel::Panel(std::string name) : name_(std::move(name)) {
    scan();
    if (devices_.empty()) {
        std::fprintf(stderr, "panel: no input device matching \"%s\" yet\n", name_.c_str());
    }
}

Panel::~Panel() {
    for (const auto& [fd, device] : devices_) close(fd);
}

void Panel::scan() {
    nextScanMs_ = nowMs() + kRescanMs;
    std::error_code error;
    // Match on the /dev/input/by-id links, which carry the USB product name. The
    // kernel's own name for the panel is just "Microsoft X-Box 360 pad".
    for (std::filesystem::directory_iterator it("/dev/input/by-id", error), end;
         !error && it != end; it.increment(error)) {
        const std::string link = it->path().filename().string();
        if (link.find(name_) == std::string::npos || link.find("-event-") == std::string::npos) {
            continue;
        }
        std::error_code unresolved;
        const std::string path = std::filesystem::canonical(it->path(), unresolved).string();
        if (unresolved) continue;

        bool known = false;
        for (const auto& [fd, device] : devices_) known = known || device.path == path;
        if (known) continue;

        const int fd = open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        Device device{path, {}};
        for (const int code : kDirectionAxes) {
            input_absinfo info{};
            if (ioctl(fd, EVIOCGABS(code), &info) == 0 && info.maximum > info.minimum) {
                device.decoder.setAxis(code, info.minimum, info.maximum, info.value);
            }
        }
        std::fprintf(stderr, "panel: reading %s (%s)\n", path.c_str(), link.c_str());
        devices_.emplace(fd, std::move(device));
    }
}

void Panel::forgetHeld() {
    poll(0);
    for (auto& [fd, device] : devices_) device.decoder.forgetHeld();
}

std::vector<Action> Panel::poll(int timeoutMs) {
    if (nowMs() >= nextScanMs_) scan();

    std::vector<pollfd> fds;
    for (const auto& [fd, device] : devices_) fds.push_back({fd, POLLIN, 0});

    std::vector<Action> actions;
    if (::poll(fds.data(), fds.size(), timeoutMs) <= 0) return actions;

    for (const pollfd& ready : fds) {
        if (!ready.revents) continue;
        Device& device = devices_.at(ready.fd);
        input_event events[64];
        ssize_t bytes;
        while ((bytes = read(ready.fd, events, sizeof(events))) > 0) {
            for (std::size_t i = 0; i < bytes / sizeof(input_event); ++i) {
                device.decoder.feed(events[i], actions);
            }
        }
        if (bytes == 0 || (bytes < 0 && errno != EAGAIN && errno != EINTR)) {  // unplugged
            std::fprintf(stderr, "panel: lost %s\n", device.path.c_str());
            close(ready.fd);
            devices_.erase(ready.fd);
        }
    }
    return actions;
}
