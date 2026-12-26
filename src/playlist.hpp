#pragma once

#include <filesystem>
#include <random>
#include <vector>

// The ambient images in one directory: `name.ext` for the main screen, optionally
// paired with `name_marquee.ext` for the marquee.
class Playlist {
public:
    using Path = std::filesystem::path;

    struct Slide {
        Path main;
        Path marquee;  // the main image again if there are no marquee images
    };

    Playlist(const Path& directory, unsigned seed);

    bool empty() const { return mains_.empty(); }
    std::size_t size() const { return mains_.size(); }
    std::size_t marqueeCount() const { return marquees_.size(); }

    // The next slide in shuffled order, wrapping around. Must not be empty().
    Slide next();

private:
    Path marqueeFor(const Path& main);

    std::vector<Path> mains_;
    std::vector<Path> marquees_;
    std::size_t position_ = 0;
    std::mt19937 rng_;
};
