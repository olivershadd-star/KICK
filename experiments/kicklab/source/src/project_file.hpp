// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "engine.hpp"

namespace lab {
struct ProjectFile {
    Snapshot state;
    using LayerPaths = std::array<std::array<std::array<std::string, PadLayers>, Pads>, Programs>;
    LayerPaths paths;
    std::array<std::array<PadEdit, Pads>, Programs> edits{};
    std::array<std::array<KeyZone, Pads>, Programs> zones{};
    std::array<std::array<std::array<int, PadLayers>, Pads>, Programs> velocityStart{}, velocityEnd{};
    std::array<std::array<std::array<bool, PadLayers>, Pads>, Programs> reverse{};
    struct Trim {
        int first = 0, last = 0, layer = -1;
    }; // Source frames, exclusive end.
    std::array<std::array<Trim, Pads>, Programs> trims{};

    ProjectFile() {
        for (auto& program : velocityStart)
            for (auto& pad : program)
                pad.fill(1);
        for (auto& program : velocityEnd)
            for (auto& pad : program)
                pad.fill(127);
        for (int index = 0; index < Programs; ++index) {
            state.programs[index].name = index < Groups ? "Drum Program " + std::string(1, char('A' + index))
                                                        : "Program " + std::to_string(index + 1);
            state.programs[index].used = index < Groups;
        }
        for (int index = 0; index < Sequences; ++index) {
            state.sequences[index].name = "Sequence " + std::to_string(index + 1);
            state.sequences[index].program = index < Groups ? index : 0;
        }
    }
};

bool readKickProject(const std::string& path, const std::string& sampleRoot, ProjectFile& project,
                     std::vector<std::string>& warnings, std::string& error);
} // namespace lab
