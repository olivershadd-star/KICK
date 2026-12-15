// SPDX-License-Identifier: AGPL-3.0-or-later
#include "sample_library.hpp"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace lab {
namespace fs = std::filesystem;
namespace {
const fs::path moveFileName = ".kick-library-moves";
std::string lowercase(std::string text) {
    for (auto& c : text)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    return text;
}
bool equalPart(const fs::path& a, const fs::path& b) {
#ifdef _WIN32
    return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_EQUAL;
#else
    return a == b;
#endif
}
bool prefix(const fs::path& path, const fs::path& base, fs::path& suffix) {
    auto part = path.begin();
    for (const auto& expected : base) {
        if (part == path.end() || !equalPart(*part, expected))
            return false;
        ++part;
    }
    suffix.clear();
    for (; part != path.end(); ++part)
        suffix /= *part;
    return true;
}
bool safeRelative(const fs::path& path) {
    return !path.empty() && !path.has_root_path() &&
           std::all_of(path.begin(), path.end(),
                       [](const auto& part) { return part != ".." && part != "."; });
}
bool internalPath(const fs::path& path) {
    return std::any_of(path.begin(), path.end(), isLibraryInternal);
}
void moveWithoutReplacing(const fs::path& from, const fs::path& to) {
#ifdef _WIN32
    if (!MoveFileW(from.c_str(), to.c_str()))
        throw fs::filesystem_error("Déplacement", from, to,
                                   std::error_code(int(GetLastError()), std::system_category()));
#else
    if (fs::exists(fs::symlink_status(to)))
        throw std::runtime_error("Ce nom est déjà utilisé.");
    fs::rename(from, to);
#endif
}
fs::path withNumber(const fs::path& name, int number, bool directory) {
    if (number == 1)
        return name;
    auto result = directory ? name : name.stem();
    result += fs::path(" (" + std::to_string(number) + ")");
    if (!directory)
        result += name.extension();
    return result;
}
} // namespace

bool isLibraryWave(const fs::path& path) {
    return lowercase(path.extension().u8string()) == ".wav";
}
fs::path SampleLibrary::trashName() {
    return ".kick-trash";
}
bool isLibraryInternal(const fs::path& filename) {
    return equalPart(filename, SampleLibrary::trashName()) || equalPart(filename, moveFileName) ||
           lowercase(filename.u8string()).rfind(".kick-import-", 0) == 0;
}
bool validLibraryName(const fs::path& name) {
    if (name.empty() || name != name.filename() || name == "." || name == ".." || isLibraryInternal(name))
        return false;
    const auto text = name.u8string();
    if (text.back() == '.' || text.back() == ' ' || text.find_first_of("<>:\"/\\|?*") != std::string::npos ||
        std::any_of(text.begin(), text.end(), [](unsigned char c) { return c < 32; }))
        return false;
    auto device = lowercase(text.substr(0, text.find('.')));
    while (!device.empty() && device.back() == ' ')
        device.pop_back();
    if (device == "con" || device == "prn" || device == "aux" || device == "nul")
        return false;
    if (device.rfind("com", 0) == 0 || device.rfind("lpt", 0) == 0) {
        const auto digit = device.substr(3);
        if ((digit.size() == 1 && digit[0] >= '1' && digit[0] <= '9') || digit == u8"¹" || digit == u8"²" ||
            digit == u8"³")
            return false;
    }
    return true;
}
fs::path pathAfterLibraryMove(const fs::path& path, const fs::path& from, const fs::path& to,
                              bool directory) {
    if (path.empty())
        return {};
    fs::path suffix;
    if (!prefix(path.lexically_normal(), from.lexically_normal(), suffix) || (!directory && !suffix.empty()))
        return {};
    return suffix.empty() ? to : to / suffix;
}
SampleLibrary::SampleLibrary(fs::path root) : root(fs::absolute(root).lexically_normal()) {}
bool SampleLibrary::contains(const fs::path& path) const {
    if (path.empty())
        return false;
    std::error_code error;
    const auto normalized = fs::weakly_canonical(path, error);
    if (error)
        return false;
    const auto base = fs::weakly_canonical(root, error);
    fs::path suffix;
    return !error && prefix(normalized, base, suffix);
}
fs::path SampleLibrary::createFolder(const fs::path& parent, const fs::path& name) const {
    if (!contains(parent) || !fs::is_directory(parent) || !validLibraryName(name))
        throw std::runtime_error("Nom ou emplacement de dossier invalide.");
    const auto target = parent / name;
    if (!fs::create_directory(target))
        throw std::runtime_error("Ce dossier existe déjà.");
    return target;
}
fs::path SampleLibrary::copyWave(const fs::path& source, const fs::path& folder) const {
    if (!isLibraryWave(source) || !fs::is_regular_file(source) || !validLibraryName(source.filename()))
        throw std::runtime_error("Choisis un fichier WAV.");
    if (!contains(folder) || !fs::is_directory(folder))
        throw std::runtime_error("Choisis un dossier de la bibliothèque.");
    const auto originalName = folder / source.filename();
    std::error_code error;
    if (fs::equivalent(source, originalName, error) && !error && contains(originalName))
        return originalName;
    std::filesystem::path staging;
    for (int index = 1; index <= 10000; ++index) {
        const auto candidate = folder / (".kick-import-" + std::to_string(index));
        if (fs::create_directory(candidate, error)) {
            staging = candidate;
            break;
        }
        if (error && error != std::errc::file_exists)
            throw fs::filesystem_error("Préparation de la copie", candidate, error);
    }
    if (staging.empty())
        throw std::runtime_error("Impossible de préparer la copie du WAV.");
    const auto partial = staging / "sample";
    try {
        fs::copy_file(source, partial);
        for (int index = 1; index <= 10000; ++index) {
            const auto dest = folder / withNumber(source.filename(), index, false);
            if (fs::exists(fs::symlink_status(dest)))
                continue;
            try {
                moveWithoutReplacing(partial, dest);
            } catch (const std::exception&) {
                if (fs::exists(fs::symlink_status(dest)))
                    continue;
                throw;
            }
            fs::remove(staging, error);
            return dest;
        }
        throw std::runtime_error("Trop de fichiers portent ce nom.");
    } catch (...) {
        fs::remove(partial, error);
        fs::remove(staging, error);
        throw;
    }
}
fs::path SampleLibrary::importFolder(const fs::path& source, const fs::path& parent, int& copied, int& failed,
                                     const std::atomic<bool>* cancelled) const {
    if (!contains(parent) || !fs::is_directory(parent) || !fs::is_directory(source) ||
        !validLibraryName(source.filename()))
        throw std::runtime_error("Dossier d’import invalide.");
    const auto origin = fs::canonical(source);
    fs::path suffix;
    if (contains(source) || prefix(fs::canonical(parent), origin, suffix))
        throw std::runtime_error("Choisis un dossier situé en dehors de la bibliothèque.");
    fs::path target;
    for (int index = 1; index <= 10000; ++index) {
        const auto candidate = parent / withNumber(source.filename(), index, true);
        std::error_code error;
        if (fs::create_directory(candidate, error)) {
            target = candidate;
            break;
        }
        if (error && error != std::errc::file_exists)
            throw fs::filesystem_error("Création du dossier", candidate, error);
    }
    if (target.empty())
        throw std::runtime_error("Impossible de créer le dossier d’import.");
    std::error_code error;
    for (fs::recursive_directory_iterator it(origin, error), end; !error && it != end; it.increment(error)) {
        if (cancelled && *cancelled)
            break;
        const auto relative = it->path().lexically_relative(origin);
        const auto type = it->symlink_status(error);
        if (error)
            break;
        if (internalPath(relative) || fs::is_symlink(type) || !validLibraryName(relative.filename())) {
            it.disable_recursion_pending();
            continue;
        }
        try {
            if (fs::is_directory(type))
                fs::create_directories(target / relative);
            else if (fs::is_regular_file(type) && isLibraryWave(relative)) {
                fs::create_directories((target / relative).parent_path());
                copyWave(it->path(), (target / relative).parent_path());
                ++copied;
            }
        } catch (const std::exception&) {
            ++failed;
        }
    }
    if (error)
        ++failed;
    return target;
}
fs::path SampleLibrary::sortFolder(const fs::path& source, const fs::path& parent) const {
    if (!contains(parent) || !fs::is_directory(parent))
        throw std::runtime_error("Dossier de tri invalide.");
    auto name = lowercase(source.stem().u8string());
    for (auto& c : name)
        if (!std::isalpha(static_cast<unsigned char>(c)))
            c = ' ';
    name = " " + name + " ";
    const auto has = [&](std::initializer_list<const char*> words) {
        return std::any_of(words.begin(), words.end(), [&](const char* word) {
            return name.find(std::string(" ") + word + " ") != std::string::npos;
        });
    };
    const char* category = "Autres";
    if (has({"loop", "loops", "boucle", "boucles"}))
        category = "XloopsX";
    else if (has({"kick", "kicks", "bd"}))
        category = "Kicks";
    else if (has({"snare", "snares", "sd"}))
        category = "Snares";
    else if (has({"clap", "claps", "snap", "snaps"}))
        category = "Claps";
    else if (has({"hat", "hats", "hihat", "hh", "ch", "oh"}))
        category = "Hats";
    else if (has({"bass", "basses", "sub"}))
        category = "Basses";
    else if (has({"lead", "leads"}))
        category = "Leads";
    else if (has({"pad", "pads", "string", "strings"}))
        category = "Pads";
    else if (has({"perc", "percussion", "percussions", "tom", "toms", "rim", "shaker", "cymbal", "crash"}))
        category = "Percussions";
    else if (has({"fx", "sfx", "riser", "impact", "sweep"}))
        category = "FX";
    else if (has({"vox", "voice", "vocal", "vocals"}))
        category = "Vox";
    else if (has({"synth", "synths", "piano", "keys", "organ"}))
        category = "Synths";
    const auto folder = parent / category;
    if (!contains(folder))
        throw std::runtime_error("La catégorie pointe en dehors de la bibliothèque.");
    fs::create_directories(folder);
    return folder;
}
void SampleLibrary::move(const fs::path& from, const fs::path& to, bool directory) const {
    const auto kit = [](const fs::path& path) {
        return lowercase(path.extension().string()) == ".kickkit";
    };
    fs::path oldRelative, newRelative, suffix;
    if (!prefix(fs::absolute(from).lexically_normal(), root, oldRelative) || !safeRelative(oldRelative) ||
        !prefix(fs::absolute(to).lexically_normal(), root, newRelative) || !safeRelative(newRelative) ||
        !contains(from) || !contains(to.parent_path()) || !fs::is_directory(to.parent_path()) ||
        !validLibraryName(to.filename()) || fs::is_symlink(fs::symlink_status(from)) ||
        (directory ? !fs::is_directory(from)
                   : !fs::is_regular_file(from) ||
                         !((isLibraryWave(from) && isLibraryWave(to)) || (kit(from) && kit(to)))))
        throw std::runtime_error(
            "Renommage ou déplacement limité aux WAV, kits et dossiers de la bibliothèque.");
    if (from == to)
        return;
    if (directory && prefix(newRelative, oldRelative, suffix) && !suffix.empty())
        throw std::runtime_error("Un dossier ne peut pas être déplacé dans lui-même.");
    if (fs::exists(fs::symlink_status(to))) {
        // An existing destination is only safe if this is a Windows case-only rename.
        if (!prefix(newRelative, oldRelative, suffix) || !suffix.empty())
            throw std::runtime_error("Ce nom est déjà utilisé.");
    }
    const auto index = root / moveFileName;
    if (fs::is_symlink(fs::symlink_status(index)))
        throw std::runtime_error("Historique de la bibliothèque invalide.");
    moveWithoutReplacing(from, to);
    std::ofstream file(index, std::ios::app);
    file << directory << ' ' << std::quoted(oldRelative.generic_u8string()) << ' '
         << std::quoted(newRelative.generic_u8string()) << '\n';
    file.close();
    if (!file) {
        moveWithoutReplacing(to, from);
        throw std::runtime_error(
            "Impossible d’enregistrer le déplacement. Le fichier a été remis à sa place.");
    }
}
fs::path SampleLibrary::trashWave(const fs::path& path) const {
    const auto folder = root / trashName();
    if (!contains(folder) || fs::is_symlink(fs::symlink_status(folder)))
        throw std::runtime_error("Corbeille de la bibliothèque invalide.");
    fs::create_directories(folder);
    for (int index = 1; index <= 10000; ++index) {
        const auto dest = folder / withNumber(path.filename(), index, false);
        if (fs::exists(fs::symlink_status(dest)))
            continue;
        move(path, dest, false);
        return dest;
    }
    throw std::runtime_error("Impossible de trouver un nom libre dans la corbeille.");
}
std::pair<fs::path, fs::path> SampleLibrary::restoreLastWave() {
    readMoves();
    for (auto it = moves.rbegin(); it != moves.rend(); ++it) {
        if (it->directory || it->to.parent_path() != trashName())
            continue;
        const auto source = root / it->to;
        if (!fs::is_regular_file(source))
            continue;
        auto relative = it->from;
        for (auto next = it.base(); next != moves.end(); ++next)
            if (next->directory) {
                const auto mapped = pathAfterLibraryMove(relative, next->from, next->to, true);
                if (!mapped.empty())
                    relative = mapped;
            }
        const auto target = root / relative;
        move(source, target, false);
        return {source, target};
    }
    return {};
}
void SampleLibrary::readMoves() {
    moves.clear();
    const auto index = root / moveFileName;
    if (!contains(index) || !fs::is_regular_file(index))
        return;
    std::ifstream file(index);
    std::string line;
    while (std::getline(file, line)) {
        std::istringstream input(line);
        bool directory = false;
        std::string from, to;
        if (!(input >> directory >> std::quoted(from) >> std::quoted(to)))
            continue;
        auto source = fs::u8path(from), destination = fs::u8path(to);
        if (safeRelative(source) && safeRelative(destination))
            moves.push_back({std::move(source), std::move(destination), directory});
    }
}
std::string SampleLibrary::resolve(const std::string& path) const {
    if (path.empty() || moves.empty())
        return path;
    const auto absolute = fs::absolute(fs::u8path(path)).lexically_normal();
    fs::path relative;
    if (!prefix(absolute, root, relative))
        return path;
    std::error_code error;
    if (fs::is_regular_file(absolute, error))
        return path;
    for (const auto& move : moves) {
        const auto next = pathAfterLibraryMove(relative, move.from, move.to, move.directory);
        if (!next.empty())
            relative = next;
    }
    const auto updated = root / relative;
    return contains(updated) && fs::is_regular_file(updated, error) ? updated.u8string() : path;
}
} // namespace lab
