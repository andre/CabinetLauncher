#pragma once

#include <linux/input.h>

#include <map>
#include <string>

// Whether an input event means somebody is using the cabinet.
bool isActivity(const input_event& event);

// Watches every player input device (panel, trackball, keyboard), unlike Panel,
// which reads only what can control the launcher. Devices are not grabbed.
class ActivityMonitor {
public:
    ActivityMonitor() = default;
    ~ActivityMonitor();
    ActivityMonitor(const ActivityMonitor&) = delete;
    ActivityMonitor& operator=(const ActivityMonitor&) = delete;

    // True if there was any input since the last call. Does not wait.
    bool poll();

private:
    void scan();

    std::map<int, std::string> devices_;  // path by file descriptor
    long long nextScanMs_ = 0;
};
