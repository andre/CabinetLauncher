#pragma once

#include <linux/input.h>

#include <map>
#include <set>
#include <string>
#include <vector>

enum class Action {
    Advance,  // a stick was pushed left or right
    Launch,   // a button was pressed and released
};

// Turns the raw events of one control panel device into actions.
class PanelDecoder {
public:
    // Call for each direction axis the device has, with its current position, so
    // that a stick already held over does not count as a new push.
    void setAxis(int code, int minimum, int maximum, int value);

    void feed(const input_event& event, std::vector<Action>& actions);
    // Ignore the release of anything held now.
    void forgetHeld() { pressed_.clear(); }

private:
    struct Axis {
        int centre = 0;
        int engage = 1;   // distance from centre that counts as pushed
        int release = 0;  // distance below which it counts as centred again
        int direction = 0;
    };
    static int direction(const Axis& axis, int value);

    std::map<int, Axis> axes_;
    // Buttons seen going down. A release without a press (for example the exit
    // combo still held when RetroFE quits) is ignored.
    std::set<int> pressed_;
    bool dropped_ = false;
};

// Reads every event device whose /dev/input/by-id name contains `name`, directly
// from evdev, so that it works without window focus. Devices are not grabbed.
class Panel {
public:
    explicit Panel(std::string name);
    ~Panel();
    Panel(const Panel&) = delete;
    Panel& operator=(const Panel&) = delete;

    // Waits up to timeoutMs for input. Also picks up devices plugged in later.
    std::vector<Action> poll(int timeoutMs);
    // Discards pending input and ignores the release of anything held now.
    void forgetHeld();

private:
    struct Device {
        std::string path;
        PanelDecoder decoder;
    };
    void scan();

    std::string name_;
    std::map<int, Device> devices_;  // by file descriptor
    long long nextScanMs_ = 0;
};
