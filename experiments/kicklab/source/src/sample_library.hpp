// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <atomic>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace lab {
bool isLibraryWave(const std::filesystem::path& path);
bool isLibraryInternal(const std::filesystem::path& filename);
bool validLibraryName(const std::filesystem::path& name);
std::filesystem::path pathAfterLibraryMove(const std::filesystem::path& path,
                                           const std::filesystem::path& from, const std::filesystem::path& to,
                                           bool directory);

class SampleLibrary {
public:
    explicit SampleLibrary(std::filesystem::path root);
    bool contains(const std::filesystem::path& path) const;
    std::filesystem::path createFolder(const std::filesystem::path& parent,
                                       const std::filesystem::path& name) const;
    std::filesystem::path copyWave(const std::filesystem::path& source,
                                   const std::filesystem::path& folder) const;
    std::filesystem::path importFolder(const std::filesystem::path& source,
                                       const std::filesystem::path& parent, int& copied, int& failed,
                                       const std::atomic<bool>* cancelled = nullptr) const;
    std::filesystem::path sortFolder(const std::filesystem::path& source,
                                     const std::filesystem::path& parent) const;
    void move(const std::filesystem::path& from, const std::filesystem::path& to, bool directory) const;
    std::filesystem::path trashWave(const std::filesystem::path& path) const;
    std::pair<std::filesystem::path, std::filesystem::path> restoreLastWave();
    static std::filesystem::path trashName();

    // Load once per project or kit. The normal path wins if it exists again.
    void readMoves();
    std::string resolve(const std::string& path) const;

private:
    struct Move {
        std::filesystem::path from, to;
        bool directory = false;
    };
    std::filesystem::path root;
    std::vector<Move> moves;
};
} // namespace lab
