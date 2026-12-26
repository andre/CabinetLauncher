#include "playlist.hpp"

#include <algorithm>
#include <cctype>
#include <string>

namespace fs = std::filesystem;

namespace {

bool isImage(const fs::path& path) {
    std::string ext = path.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext == ".png" || ext == ".jpg" || ext == ".jpeg";
}

}  // namespace

Playlist::Playlist(const Path& directory, unsigned seed) : rng_(seed) {
    std::error_code error;
    for (fs::directory_iterator it(directory, error), end; !error && it != end; it.increment(error)) {
        const fs::path& path = it->path();
        std::error_code ignored;
        if (!it->is_regular_file(ignored) || !isImage(path)) continue;
        (path.stem().string().ends_with("_marquee") ? marquees_ : mains_).push_back(path);
    }
    // Directory order is arbitrary; sort so that the seed alone decides the order.
    std::sort(mains_.begin(), mains_.end());
    std::sort(marquees_.begin(), marquees_.end());
    std::shuffle(mains_.begin(), mains_.end(), rng_);
}

Playlist::Slide Playlist::next() {
    const Path& main = mains_[position_];
    position_ = (position_ + 1) % mains_.size();
    return {main, marqueeFor(main)};
}

Playlist::Path Playlist::marqueeFor(const Path& main) {
    if (marquees_.empty()) return main;

    const std::string wanted = main.stem().string() + "_marquee";
    const Path* match = nullptr;
    for (const Path& marquee : marquees_) {
        if (marquee.stem().string() != wanted) continue;
        if (marquee.extension() == main.extension()) return marquee;
        match = &marquee;
    }
    if (match) return *match;

    std::uniform_int_distribution<std::size_t> pick(0, marquees_.size() - 1);
    return marquees_[pick(rng_)];
}
