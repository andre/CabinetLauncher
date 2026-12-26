#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <set>
#include <string>

#include "activity.hpp"
#include "config.hpp"
#include "leds.hpp"
#include "panel.hpp"
#include "playlist.hpp"

namespace fs = std::filesystem;

namespace {

int failures = 0;

#define CHECK(condition)                                                        \
    do {                                                                        \
        if (!(condition)) {                                                     \
            std::printf("%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); \
            ++failures;                                                         \
        }                                                                       \
    } while (0)

input_event event(int type, int code, int value) {
    input_event e{};
    e.type = static_cast<__u16>(type);
    e.code = static_cast<__u16>(code);
    e.value = value;
    return e;
}

std::vector<Action> feed(PanelDecoder& decoder, int type, int code, int value) {
    std::vector<Action> actions;
    decoder.feed(event(type, code, value), actions);
    return actions;
}

const std::vector<Action> kNone{}, kAdvance{Action::Advance}, kLaunch{Action::Launch};

void testButtons() {
    PanelDecoder d;
    CHECK(feed(d, EV_KEY, BTN_SOUTH, 1) == kNone);  // nothing until release
    CHECK(feed(d, EV_KEY, BTN_SOUTH, 2) == kNone);
    CHECK(feed(d, EV_KEY, BTN_SOUTH, 0) == kLaunch);
    CHECK(feed(d, EV_KEY, BTN_SOUTH, 0) == kNone);
    // Held since before we were listening, like the exit combo
    CHECK(feed(d, EV_KEY, BTN_SELECT, 0) == kNone);
}

void testForgetHeld() {
    PanelDecoder d;
    feed(d, EV_KEY, BTN_SOUTH, 1);
    d.forgetHeld();
    CHECK(feed(d, EV_KEY, BTN_SOUTH, 0) == kNone);
}

void testActivity() {
    CHECK(isActivity(event(EV_KEY, BTN_SOUTH, 1)));
    CHECK(!isActivity(event(EV_KEY, BTN_SOUTH, 0)));
    CHECK(!isActivity(event(EV_KEY, KEY_A, 2)));
    CHECK(isActivity(event(EV_REL, REL_X, -3)));
    CHECK(isActivity(event(EV_ABS, ABS_HAT0Y, 1)));
    CHECK(!isActivity(event(EV_ABS, ABS_Y, -1)));  // the resting panel reports this
    CHECK(isActivity(event(EV_ABS, ABS_Y, -20000)));
    CHECK(!isActivity(event(EV_SYN, SYN_REPORT, 0)));
}

bool noEmulator() { return false; }
bool anEmulator() { return true; }

void testIdleGlow() {
    const auto is = [](const char* got, const char* want) {
        return got ? want && std::string(got) == want : !want;
    };
    IdleGlow glow(90000);
    glow.restart(0);
    CHECK(is(glow.update(89999, false, "frontend", noEmulator), nullptr));
    CHECK(is(glow.update(90000, false, "frontend", anEmulator), nullptr));
    CHECK(is(glow.update(90000, false, "frontend", noEmulator), "attract"));
    CHECK(is(glow.update(91000, false, "attract", noEmulator), nullptr));
    CHECK(is(glow.update(92000, true, "attract", noEmulator), "frontend"));
    // A long game, then the clock starts again
    CHECK(is(glow.update(93000, false, "game arcade/x", noEmulator), nullptr));
    CHECK(is(glow.update(900000, false, "game arcade/x", noEmulator), nullptr));
    CHECK(is(glow.update(901000, false, "frontend", noEmulator), nullptr));
    CHECK(is(glow.update(991000, false, "frontend", noEmulator), "attract"));
}

void testAttractSeconds(const fs::path& root) {
    const fs::path file = root / "settings.conf";
    std::ofstream{file} << "# attractModeTime = 1\n attractModeTime    = 45\n"
                           "attractModeTimeOther = 7\n\nattractModeNextTime = 8\n";
    CHECK(attractSeconds(file, 90) == 45);
    CHECK(attractSeconds(root / "missing", 90) == 90);
}

void testConfig() {
    Config c;
    const auto errors = parseConfig(
        "# comment\n\n command = exec ./x --a=b \nenv.A = 1\nready_window = W 0\n"
        "ready_window = W 1\nfade_seconds = soon\nnonsense\nwhat = 1\n",
        c);
    CHECK(c.command == "exec ./x --a=b");
    CHECK(c.environment.size() == 1 && c.environment[0].first == "A");
    CHECK(c.readyWindows.size() == 2 && c.readyWindows[1] == "W 1");
    CHECK(c.fadeSeconds == 2);  // the bad value is not applied
    CHECK(errors.size() == 3);
}

void testDroppedEvents() {
    PanelDecoder d;
    feed(d, EV_KEY, BTN_SOUTH, 1);
    feed(d, EV_SYN, SYN_DROPPED, 0);
    CHECK(feed(d, EV_KEY, BTN_SOUTH, 0) == kNone);
    feed(d, EV_SYN, SYN_REPORT, 0);
    CHECK(feed(d, EV_KEY, BTN_SOUTH, 0) == kNone);
    feed(d, EV_KEY, BTN_SOUTH, 1);
    CHECK(feed(d, EV_KEY, BTN_SOUTH, 0) == kLaunch);
}

void testDirections() {
    PanelDecoder d;
    d.setAxis(ABS_HAT0X, -1, 1, 0);
    d.setAxis(ABS_X, -32768, 32767, 0);
    CHECK(feed(d, EV_ABS, ABS_HAT0X, -1) == kAdvance);
    CHECK(feed(d, EV_ABS, ABS_HAT0X, 0) == kNone);
    CHECK(feed(d, EV_ABS, ABS_HAT0X, 1) == kAdvance);

    CHECK(feed(d, EV_ABS, ABS_X, 3000) == kNone);    // drift
    CHECK(feed(d, EV_ABS, ABS_X, 20000) == kAdvance);
    CHECK(feed(d, EV_ABS, ABS_X, 12000) == kNone);   // wobble
    CHECK(feed(d, EV_ABS, ABS_X, 30000) == kNone);
    CHECK(feed(d, EV_ABS, ABS_X, -30000) == kAdvance);
    CHECK(feed(d, EV_ABS, ABS_X, 0) == kNone);
    CHECK(feed(d, EV_ABS, ABS_Z, 255) == kNone);     // not a direction axis

    PanelDecoder held;
    held.setAxis(ABS_HAT0X, -1, 1, 1);
    CHECK(feed(held, EV_ABS, ABS_HAT0X, 1) == kNone);
}

void touch(const fs::path& path) { std::ofstream{path} << "x"; }

void testPlaylist(const fs::path& root) {
    const fs::path dir = root / "images";
    fs::create_directories(dir / "subdirectory");
    for (const char* name : {"a.png", "a_marquee.png", "b.JPG", "b_marquee.png", "c.jpeg",
                             "spare_marquee.jpg", "notes.txt"}) {
        touch(dir / name);
    }

    Playlist playlist(dir, 1);
    CHECK(playlist.size() == 3);
    CHECK(playlist.marqueeCount() == 3);
    std::set<std::string> seen;
    std::vector<std::string> order;
    for (int i = 0; i < 6; ++i) {
        const auto slide = playlist.next();
        const std::string main = slide.main.filename().string();
        const std::string marquee = slide.marquee.filename().string();
        order.push_back(main);
        seen.insert(main);
        if (main == "a.png") CHECK(marquee == "a_marquee.png");
        if (main == "b.JPG") CHECK(marquee == "b_marquee.png");  // extensions differ
        if (main == "c.jpeg") CHECK(marquee.find("_marquee") != std::string::npos);
    }
    CHECK(seen.size() == 3);
    CHECK(order[0] == order[3] && order[1] == order[4] && order[2] == order[5]);

    const fs::path plain = root / "plain";
    fs::create_directories(plain);
    touch(plain / "only.png");
    Playlist noMarquees(plain, 1);
    const auto slide = noMarquees.next();
    CHECK(slide.marquee == slide.main);

    CHECK(Playlist(root / "missing", 1).empty());
}

}  // namespace

int main() {
    char pattern[] = "/tmp/cabinetlauncher-test-XXXXXX";
    const char* made = mkdtemp(pattern);
    if (!made) return 1;

    testButtons();
    testDroppedEvents();
    testForgetHeld();
    testConfig();
    testActivity();
    testIdleGlow();
    testDirections();
    testPlaylist(made);
    testAttractSeconds(made);

    fs::remove_all(made);
    std::printf(failures ? "%d check(s) failed\n" : "all checks passed\n", failures);
    return failures ? 1 : 0;
}
