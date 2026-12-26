#include "ambient.hpp"

#include <algorithm>
#include <cstdio>
#include <random>

namespace {
constexpr Uint64 kFadeOutMs = 400;
}

AmbientScreen::AmbientScreen(const Config& config)
    : playlist_(config.images, std::random_device{}()),
      fadeMs_(static_cast<Uint64>(config.fadeSeconds * 1000)),
      holdMs_(static_cast<Uint64>(config.secondsPerImage * 1000)) {}

std::unique_ptr<AmbientScreen> AmbientScreen::open(const Config& config) {
    std::unique_ptr<AmbientScreen> screen(new AmbientScreen(config));

    // Hints are cleared by SDL_Quit, so set them every time.
    SDL_SetAppMetadata("CabinetLauncher", nullptr, "cabinetlauncher");
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "wayland");
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "ambient: cannot start video: %s\n", SDL_GetError());
        return nullptr;
    }
    screen->video_.ready = true;
    if (!screen->renderer_.open()) return nullptr;

    std::fprintf(stderr, "ambient: %zu images and %zu marquee images in %s\n",
                 screen->playlist_.size(), screen->playlist_.marqueeCount(), config.images.c_str());
    screen->current_ = screen->loadNext();
    screen->next_ = screen->loadNext();  // ahead of time, so a fade starts at once
    screen->begin(Phase::FadeIn);
    return screen;
}

// The next slide that loads; empty if none of them do.
AmbientScreen::Slide AmbientScreen::loadNext() {
    for (std::size_t tries = 0; tries < playlist_.size(); ++tries) {
        const Playlist::Slide files = playlist_.next();
        Slide slide;
        slide.main = renderer_.load(files.main);
        if (!slide) continue;
        if (renderer_.screenCount() > 1) {
            slide.marquee = renderer_.load(files.marquee);
            // The marquee must not go blank because of one bad file.
            if (!slide.marquee) slide.marquee = renderer_.load(files.main);
        }
        std::fprintf(stderr, "ambient: loaded %s, %s\n", files.main.filename().c_str(),
                     files.marquee.filename().c_str());
        return slide;
    }
    return {};
}

void AmbientScreen::begin(Phase phase) {
    phase_ = phase;
    phaseStarted_ = SDL_GetTicks();
    dirty_ = true;
}

void AmbientScreen::advance() {
    if (phase_ == Phase::Hold && next_) begin(Phase::Crossfade);
}

void AmbientScreen::fadeOut() {
    if (phase_ == Phase::FadeOut || phase_ == Phase::Black) return;
    begin(Phase::FadeOut);
}

bool AmbientScreen::fadedOut() const { return phase_ == Phase::Black; }

bool AmbientScreen::update() {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_QUIT) return false;
        if (event.type >= SDL_EVENT_WINDOW_FIRST && event.type <= SDL_EVENT_WINDOW_LAST) {
            dirty_ = true;
        }
    }
    if (phase_ == Phase::Hold && SDL_GetTicks() - phaseStarted_ >= holdMs_) advance();
    if (!dirty_ && !animating()) return true;

    const Uint64 frameStarted = SDL_GetTicks();
    const Uint64 duration = phase_ == Phase::FadeOut ? kFadeOutMs : fadeMs_;
    const float mix =
        animating() ? std::min(1.0f, static_cast<float>(frameStarted - phaseStarted_) / duration)
                    : 0.0f;

    const Slide black;  // no textures
    const Slide* from = &current_;
    const Slide* to = &current_;
    switch (phase_) {
        case Phase::FadeIn: from = &black; break;
        case Phase::Crossfade: to = &next_; break;
        case Phase::FadeOut: to = &black; break;
        case Phase::Black: from = to = &black; break;
        case Phase::Hold: break;
    }
    renderer_.draw(0, &from->main, &to->main, mix, Renderer::Scaling::Stretch);
    if (renderer_.screenCount() > 1) {
        renderer_.draw(1, &from->marquee, &to->marquee, mix, Renderer::Scaling::Fit);
    }
    dirty_ = false;

    if (!animating()) return true;
    if (mix >= 1.0f) {
        if (phase_ == Phase::FadeOut) {
            phase_ = Phase::Black;
        } else {
            if (phase_ == Phase::Crossfade) {
                current_ = std::move(next_);
                next_ = loadNext();
            }
            phase_ = Phase::Hold;
            phaseStarted_ = SDL_GetTicks();
        }
    } else {
        const Uint64 spent = SDL_GetTicks() - frameStarted;
        if (spent < 16) SDL_Delay(static_cast<Uint32>(16 - spent));
    }
    return true;
}
