#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/file.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

#include "activity.hpp"
#include "ambient.hpp"
#include "config.hpp"
#include "leds.hpp"
#include "panel.hpp"
#include "sway.hpp"
#include "target.hpp"

namespace {

// Ignore launch buttons just after RetroFE quits, while the player is still
// letting go of the panel.
constexpr Uint64 kArmMs = 1000;
constexpr Uint64 kRetryMs = 2000;

volatile sig_atomic_t quitRequested = 0;
volatile sig_atomic_t launchRequested = 0;

void onSignal(int signal) {
    if (signal == SIGUSR1) {
        launchRequested = 1;
    } else {
        quitRequested = 1;
    }
}

void handleSignals() {
    struct sigaction action {};
    action.sa_handler = onSignal;
    for (const int signal : {SIGINT, SIGTERM, SIGHUP, SIGUSR1}) {
        sigaction(signal, &action, nullptr);
    }
}

constexpr const char* kUsage =
    "usage: CabinetLauncher [--config FILE]\n"
    "  --config FILE     default launcher.conf beside this program\n"
    "Send SIGUSR1 to launch from ambient mode, as a panel button does.\n";

// Two launchers would both launch on one button press.
bool onlyInstance() {
    const char* runtime = std::getenv("XDG_RUNTIME_DIR");
    if (!runtime) return true;
    const std::string path = std::string(runtime) + "/cabinetlauncher.lock";
    const int fd = open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    return fd < 0 || flock(fd, LOCK_EX | LOCK_NB) == 0;  // held until exit
}

// The directory holding this program, where its config and images live.
std::filesystem::path programDirectory() {
    std::error_code error;
    const auto program = std::filesystem::read_symlink("/proc/self/exe", error);
    return error ? std::filesystem::path(".") : program.parent_path();
}

void loadConfig(const std::filesystem::path& path, Config& config) {
    std::ifstream file(path);
    if (!file) {
        std::fprintf(stderr, "config: cannot read %s\n", path.c_str());
    } else {
        std::ostringstream text;
        text << file.rdbuf();
        for (const std::string& error : parseConfig(text.str(), config)) {
            std::fprintf(stderr, "config: %s\n", error.c_str());
        }
    }
    // A relative images directory is relative to the config file.
    if (config.images.is_relative()) config.images = path.parent_path() / config.images;
}

void runAll(const std::vector<std::string>& commands) {
    for (const std::string& command : commands) {
        if (std::system(command.c_str()) != 0) {
            std::fprintf(stderr, "launch: \"%s\" failed\n", command.c_str());
        }
    }
}

// Starts at once with the frontend. Ambient mode is what is left when it exits.
void run(const Config& config) {
    enum class State { Ambient, Launching, Running };

    Panel panel(config.panel);
    Target target;
    ActivityMonitor activity;
    Leds leds(config.ledCommand);
    const double glowAfter = config.idleGlowSeconds > 0
                                 ? config.idleGlowSeconds
                                 : attractSeconds(config.workingDir / "settings.conf", 90);
    IdleGlow idleGlow(static_cast<long long>(glowAfter * 1000));
    std::unique_ptr<AmbientScreen> screen;
    State state = State::Ambient;
    Uint64 ambientSince = 0, launchedAt = 0, readyAt = 0, nextCheck = 0, nextOpen = 0;

    const auto enterAmbient = [&] {
        state = State::Ambient;
        ambientSince = SDL_GetTicks();
        nextOpen = 0;
        launchRequested = 0;
        panel.forgetHeld();  // such as the exit combo, pressed while it was running
        runAll(config.afterReady);  // in case it exited before getting on screen
        leds.send("reset");
        leds.send("attract");  // glow at once, for as long as ambient mode lasts
    };
    const auto launch = [&] {
        leds.send("reset");  // before anything it starts can set the LEDs
        if (!target.start(config)) return false;
        state = State::Launching;
        launchedAt = SDL_GetTicks();
        readyAt = 0;
        if (screen) screen->fadeOut();
        return true;
    };

    if (!launch()) enterAmbient();

    while (!quitRequested) {
        const std::vector<Action> actions =
            panel.poll(screen ? screen->idleMs() : 100);  // always read, to keep up
        const Uint64 now = SDL_GetTicks();
        const bool active = activity.poll();
        leds.update();

        switch (state) {
            case State::Ambient: {
                if (!screen && now >= nextOpen) {
                    screen = AmbientScreen::open(config);
                    nextOpen = now + kRetryMs;
                }
                bool wanted = launchRequested;
                launchRequested = 0;
                for (const Action action : actions) {
                    if (action == Action::Launch) wanted = wanted || now - ambientSince >= kArmMs;
                    if (action == Action::Advance && screen) screen->advance();
                }
                if (wanted && !launch()) {
                    leds.send("attract");
                }
                break;
            }
            case State::Launching: {
                if (!target.running()) {
                    screen.reset();  // start over, fading in again
                    enterAmbient();
                    break;
                }
                if (!readyAt && now >= nextCheck) {
                    nextCheck = now + 100;
                    if (swayHasWindows(config.readyWindows)) {
                        readyAt = now;
                        std::fprintf(stderr, "launch: on screen after %llu ms\n",
                                     static_cast<unsigned long long>(now - launchedAt));
                    }
                }
                const bool ready = readyAt && now - readyAt >= config.settleSeconds * 1000;
                if ((ready && (!screen || screen->fadedOut())) ||
                    now - launchedAt >= config.readyTimeoutSeconds * 1000) {
                    runAll(config.afterReady);
                    idleGlow.restart(static_cast<long long>(now));
                    screen.reset();
                    state = State::Running;
                }
                break;
            }
            case State::Running:
                if (!target.running()) {
                    enterAmbient();
                } else if (!config.ledCommand.empty() && !leds.busy()) {
                    const char* change = idleGlow.update(static_cast<long long>(now), active,
                                                         ledState(), emulatorRunning);
                    if (change) leds.send(change);
                }
                break;
        }

        if (screen && !screen->update()) break;
    }
    target.stop();
    leds.send("reset");  // do not leave the buttons glowing
}

}  // namespace

int main(int argc, char** argv) {
    std::filesystem::path configPath = programDirectory() / "launcher.conf";
    for (int i = 1; i < argc; i += 2) {
        const std::string flag = argv[i];
        if (i + 1 < argc && flag == "--config") {
            configPath = argv[i + 1];
        } else {
            std::fputs(kUsage, stderr);
            return 2;
        }
    }

    handleSignals();
    if (!onlyInstance()) {
        std::fputs("CabinetLauncher is already running\n", stderr);
        return 1;
    }
    Config config;
    loadConfig(configPath, config);
    run(config);
    return 0;
}
