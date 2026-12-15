// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "engine.hpp"
#include <filesystem>

namespace lab {
inline int loadDemoKit(Engine& engine, const std::filesystem::path& directory) {
    constexpr std::array<const char*, Pads> files{
        "01-Kick.wav",   "02-Snare.wav",   "03-Closed-Hat.wav", "04-Open-Hat.wav",
        "05-Clap.wav",   "06-Low-Tom.wav", "07-Mid-Tom.wav",    "08-High-Tom.wav",
        "09-Rim.wav",    "10-Shaker.wav",  "11-Claves.wav",     "12-Cowbell.wav",
        "13-Bass-C.wav", "14-Bass-E.wav",  "15-Bass-G.wav",     "16-Chime.wav"};
    int loaded = 0;
    std::string error;
    for (int pad = 0; pad < Pads; ++pad)
        if (engine.load(pad, (directory / files[pad]).u8string(), error))
            ++loaded;
    return loaded;
}
} // namespace lab
