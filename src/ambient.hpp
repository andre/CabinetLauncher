#pragma once

#include <SDL3/SDL.h>

#include <memory>

#include "config.hpp"
#include "playlist.hpp"
#include "renderer.hpp"

// The ambient windows, for as long as this object lives. They fade in from
// black, rotate images, and can fade back to black to cover a launch.
class AmbientScreen {
public:
    // Null if the windows cannot be opened.
    static std::unique_ptr<AmbientScreen> open(const Config& config);

    void advance();       // start the next image, unless already changing
    void fadeOut();       // fade to black and stay there
    bool fadedOut() const;

    // Handles window events and draws if needed. False if asked to quit.
    bool update();
    // How long the caller may sleep before calling update() again.
    int idleMs() const { return animating() || dirty_ ? 0 : 100; }

private:
    // Declared first so that SDL shuts down after everything using it.
    struct Video {
        bool ready = false;
        ~Video() {
            if (ready) SDL_Quit();
        }
    };
    struct Slide {
        Texture main, marquee;
        explicit operator bool() const { return static_cast<bool>(main); }
    };
    enum class Phase { FadeIn, Hold, Crossfade, FadeOut, Black };

    explicit AmbientScreen(const Config& config);
    Slide loadNext();
    void begin(Phase phase);
    bool animating() const {
        return phase_ == Phase::FadeIn || phase_ == Phase::Crossfade || phase_ == Phase::FadeOut;
    }

    Video video_;
    Renderer renderer_;
    Playlist playlist_;
    Slide current_, next_;
    Uint64 fadeMs_, holdMs_;
    Phase phase_ = Phase::FadeIn;
    Uint64 phaseStarted_ = 0;
    bool dirty_ = true;
};
