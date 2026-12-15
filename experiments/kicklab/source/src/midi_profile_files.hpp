// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <windows.h>
#include <shlobj.h>
#include <sddl.h>
#include <algorithm>
#include <cwchar>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

namespace lab::midi_files {
using std::filesystem::path;

inline path sidecar(const path& profile, const wchar_t* extension) {
    path result = profile;
    result += extension;
    return result;
}

inline std::string read(const path& file) {
    std::error_code error;
    if (std::filesystem::file_size(file, error) > 65536 || error)
        return {};
    std::ifstream input(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

inline bool hasSettings(const std::string& contents) {
    std::istringstream input(contents);
    std::string format;
    int version = 0;
    if (!(input >> format >> version))
        return false;
    const bool lpd = format == "KICKLPD8" && (version == 1 || version == 2);
    if (!lpd && (format != "KICKMIDI" || version < 1 || version > 8))
        return false;
    std::string line;
    while (std::getline(input, line)) {
        std::istringstream record(line);
        char type = 'Q';
        int index = 0, channel = -1, number = -1, kind = 1, slot = -1;
        if (lpd || version >= 2)
            record >> type;
        if (!lpd && type == 'R') {
            int kind = 0;
            if (record >> channel >> number >> kind)
                if (channel >= 0 && channel <= 15 && number >= 0 && number <= 127 && (kind == 2 || kind == 3))
                    return true;
            continue;
        }
        record >> index;
        if (!lpd && type == 'C')
            record >> kind;
        if (!(record >> channel >> number))
            continue;
        if (!lpd) {
            if (kind > 0 && channel >= 0 && number >= 0)
                return true;
        } else if (type == 'P') {
            if (channel != 0 || number != 36 + index)
                return true;
        } else if (type == 'C') {
            if (channel >= 0 && number >= 0)
                return true;
        } else if (type == 'K' && record >> slot) {
            if (channel != 0 || number != 1 + index || slot >= 0)
                return true;
        }
    }
    return false;
}

inline bool install(const path& temporary, const path& destination) {
    const auto previous = read(destination);
    std::error_code error;
    if (!previous.empty() && previous == read(temporary)) {
        std::filesystem::remove(temporary, error);
        return true;
    }
    if (hasSettings(previous)) {
        const auto backup = sidecar(destination, L".bak");
        const auto stagedBackup = sidecar(backup, L".tmp");
        if (!CopyFileW(destination.c_str(), stagedBackup.c_str(), FALSE) ||
            !MoveFileExW(stagedBackup.c_str(), backup.c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            return false;
    }
    return MoveFileExW(temporary.c_str(), destination.c_str(),
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
}

class Candidates {
public:
    void add(const path& file) {
        std::error_code error;
        if (!std::filesystem::is_regular_file(file, error))
            return;
        if (std::any_of(files.begin(), files.end(), [&](const auto& entry) { return entry.file == file; }))
            return;
        const auto modified = std::filesystem::last_write_time(file, error);
        if (!error)
            files.push_back({file, modified});
    }
    void addProfiles(const path& folder) {
        for (const auto* name : {L"MaschinePlus.kickmidi", L"LPD8.kickmidi"}) {
            const auto file = folder / name;
            add(file);
            add(sidecar(file, L".bak"));
            add(sidecar(file, L".tmp"));
        }
    }
    void addPortableFolders(const path& root, int depth) {
        if (root.empty())
            return;
        addProfiles(root);
        addProfiles(root / L"profiles");
        if (depth <= 0)
            return;
        forEach(root, [&](const auto& entry) {
            if (!directory(entry))
                return;
            auto name = entry.path().filename().wstring();
            std::transform(name.begin(), name.end(), name.begin(),
                           [](wchar_t c) { return wchar_t(std::towlower(c)); });
            if (name.find(L"kick") != std::wstring::npos)
                addPortableFolders(entry.path(), depth - 1);
        });
    }
    void addDeletedProfiles() {
        const auto userSid = currentUserSid();
        if (userSid.empty())
            return;
        wchar_t drives[256]{};
        const auto length = GetLogicalDriveStringsW(DWORD(std::size(drives)), drives);
        if (!length || length >= std::size(drives))
            return;
        for (const auto* drive = drives; *drive; drive += std::wcslen(drive) + 1) {
            const auto type = GetDriveTypeW(drive);
            if (type != DRIVE_FIXED && type != DRIVE_REMOVABLE)
                continue;
            forEach(path(drive) / L"$Recycle.Bin" / userSid, [&](const auto& entry) {
                const auto name = entry.path().filename().wstring();
                if (name.rfind(L"$R", 0) != 0)
                    return;
                if (directory(entry))
                    addPortableFolders(entry.path(), 2);
                else if (name.find(L".kickmidi") != std::wstring::npos)
                    add(entry.path());
            });
        }
    }
    static path knownFolder(REFKNOWNFOLDERID id) {
        wchar_t* value = nullptr;
        if (FAILED(SHGetKnownFolderPath(id, KF_FLAG_DONT_VERIFY, nullptr, &value)))
            return {};
        const path result(value);
        CoTaskMemFree(value);
        return result;
    }
    std::vector<path> newestFirst() {
        std::stable_sort(files.begin(), files.end(),
                         [](const auto& left, const auto& right) { return left.modified > right.modified; });
        std::vector<path> ordered;
        ordered.reserve(files.size());
        for (const auto& entry : files)
            ordered.push_back(entry.file);
        return ordered;
    }

private:
    struct Entry {
        path file;
        std::filesystem::file_time_type modified;
    };
    std::vector<Entry> files;
    template <class Visitor> static void forEach(const path& folder, Visitor visit) {
        std::error_code error;
        for (std::filesystem::directory_iterator
                 it(folder, std::filesystem::directory_options::skip_permission_denied, error),
             end;
             !error && it != end; it.increment(error))
            visit(*it);
    }
    static bool directory(const std::filesystem::directory_entry& entry) {
        const auto attr = GetFileAttributesW(entry.path().c_str());
        return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) &&
               !(attr & FILE_ATTRIBUTE_REPARSE_POINT);
    }
    static std::wstring currentUserSid() {
        HANDLE token{};
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
            return {};
        DWORD size = 0;
        GetTokenInformation(token, TokenUser, nullptr, 0, &size);
        std::vector<BYTE> bytes(size);
        bool read = size && GetTokenInformation(token, TokenUser, bytes.data(), size, &size) != FALSE;
        CloseHandle(token);
        if (!read)
            return {};
        wchar_t* value = nullptr;
        if (!ConvertSidToStringSidW(reinterpret_cast<const TOKEN_USER*>(bytes.data())->User.Sid, &value))
            return {};
        std::wstring result(value);
        LocalFree(value);
        return result;
    }
};
} // namespace lab::midi_files
