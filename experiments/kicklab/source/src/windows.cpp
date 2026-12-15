// SPDX-License-Identifier: AGPL-3.0-or-later
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <mmsystem.h>
#include <avrt.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <objidl.h>
#include <gdiplus.h>
#include <array>
#include <thread>
#include <atomic>
#include <filesystem>
#include <vector>
#include <string>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <cwchar>
#include <cwctype>
#include <fstream>
#include <future>
#include <iomanip>
#include <memory>
#include <unordered_map>
#include <utility>
#include "engine.hpp"
#include "audio_queue.hpp"
#include "control_surface.hpp"
#include "sample_library.hpp"
#include "wave_input.hpp"
#include "hosted_editor.hpp"
#include "demo_kit.hpp"
#include "midi_profile_files.hpp"

namespace {
std::wstring wide(const std::string& s) {
    if (s.empty())
        return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring r(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), r.data(), n);
    return r;
}
std::string utf8(const std::wstring& s) {
    if (s.empty())
        return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0, nullptr, nullptr);
    std::string r(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), r.data(), n, nullptr, nullptr);
    return r;
}
struct Box {
    int x, y, w, h;
    bool contains(int a, int b) const { return a >= x && a < x + w && b >= y && b < y + h; }
    RECT rect() const { return {x, y, x + w, y + h}; }
};
constexpr COLORREF bg = RGB(14, 17, 23), panel = RGB(23, 28, 37), muted = RGB(144, 158, 178),
                   ink = RGB(233, 239, 248), accent = RGB(76, 217, 184), line = RGB(43, 53, 68);
constexpr int DesignWidth = 1600, DesignHeight = 900;
COLORREF padColor(int i) {
    constexpr COLORREF colors[] = {RGB(255, 133, 103), RGB(241, 184, 88), RGB(76, 217, 184),
                                   RGB(132, 161, 250)};
    return colors[i / 4];
}
COLORREF programPadColor(int i) {
    static constexpr std::array<COLORREF, lab::PadColors> colors = {
        RGB(255, 95, 90),   RGB(255, 133, 103), RGB(241, 184, 88),  RGB(246, 220, 93),  RGB(147, 213, 102),
        RGB(76, 217, 184),  RGB(68, 194, 214),  RGB(73, 153, 235),  RGB(132, 161, 250), RGB(151, 113, 230),
        RGB(205, 112, 220), RGB(242, 111, 170), RGB(235, 235, 235), RGB(180, 190, 205), RGB(116, 129, 149),
        RGB(178, 112, 72),  RGB(40, 194, 146),  RGB(239, 149, 57)};
    return colors[std::clamp(i, 0, lab::PadColors - 1)];
}
COLORREF dimColor(COLORREF color, double amount = .3) {
    amount = std::clamp(amount, 0., 1.);
    return RGB(int(GetRValue(color) * amount), int(GetGValue(color) * amount),
               int(GetBValue(color) * amount));
}
std::wstring number(int n) {
    return std::to_wstring(n);
}
std::wstring padName(int p) {
    return (p < 9 ? L"0" : L"") + number(p + 1);
}
std::wstring pitchName(int note) {
    static const std::array<const wchar_t*, 12> names = {L"C",  L"C#", L"D",  L"D#", L"E",  L"F",
                                                         L"F#", L"G",  L"G#", L"A",  L"A#", L"B"};
    return names[std::clamp(note, 0, 127) % 12];
}
std::wstring noteName(int note) {
    note = std::clamp(note, 0, 127);
    return pitchName(note) + number(note / 12 - 1);
}
std::wstring performanceModeName(lab::PerformanceMode mode) {
    switch (mode) {
        case lab::PerformanceMode::Chromatic:
            return L"Chromatique";
        case lab::PerformanceMode::Major:
            return L"Gamme majeure";
        case lab::PerformanceMode::Minor:
            return L"Gamme mineure";
        default:
            return L"Drum";
    }
}
const std::array<int, 16> keys = {'A', 'Z', 'E', 'R', 'Q', 'S', 'D', 'F',
                                  'W', 'X', 'C', 'V', '1', '2', '3', '4'};
const std::array<std::wstring, 16> labels = {L"A", L"Z", L"E", L"R", L"Q", L"S", L"D", L"F",
                                             L"W", L"X", L"C", L"V", L"1", L"2", L"3", L"4"};
constexpr UINT SurfaceMessage = WM_APP + 42;
constexpr UINT MidiMessage = WM_APP + 43;

struct BrowserEntry {
    std::filesystem::path path;
    bool directory = false;
};

struct BrowserState {
    int selected = 0;
    int scroll = 0;
    // Mirrors the original KICK Browser: 0=OFF, 1=AUTO, 2=MAN.
    int auditionMode = 1;
    std::filesystem::path directory;
    std::vector<BrowserEntry> entries;
    std::wstring previewError;
};

class AudioOutput {
public:
    explicit AudioOutput(lab::Engine& e, lab::HostedEditor* editor) : engine(e), host(editor) {}
    ~AudioOutput() {
        if (!host)
            stop();
    }
    std::atomic<unsigned> error{0}, renderPermille{0}, lateBlocks{0};
    std::atomic<bool> running{false};
    void start(UINT id) {
        if (host) {
            host->suspendEditorAudio(false);
            running = true;
            return;
        }
        stop();
        error = 0;
        renderPermille = 0;
        lateBlocks = 0;
        alive = true;
        thread = std::thread([this, id] { run(id); });
    }
    void stop() {
        if (host) {
            if (running.exchange(false))
                host->suspendEditorAudio(true);
            return;
        }
        alive = false;
        if (thread.joinable())
            thread.join();
        running = false;
    }

private:
    lab::Engine& engine;
    lab::HostedEditor* host;
    std::thread thread;
    std::atomic<bool> alive{false};
    void run(UINT id) {
        // Windows scheduling is not a sample clock. Wait for the driver instead
        // of Sleep(1), which may take a full scheduler tick under UI load.
        HANDLE ready = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!ready) {
            error = MMSYSERR_NOMEM;
            return;
        }
        DWORD taskIndex = 0;
        HANDLE task = AvSetMmThreadCharacteristicsW(L"Pro Audio", &taskIndex);
        if (task)
            AvSetMmThreadPriority(task, AVRT_PRIORITY_HIGH);
        // Two engine blocks per waveOut buffer halves the former ~85 ms queue
        // while retaining four buffers for stability on ordinary Windows
        // drivers. This keeps Maschine pad audition and live recording usable.
        constexpr int Frames = lab::Block * 2, Buffers = 4;
        WAVEFORMATEX fmt{};
        fmt.wFormatTag = WAVE_FORMAT_PCM;
        fmt.nChannels = 2;
        fmt.nSamplesPerSec = lab::Rate;
        fmt.wBitsPerSample = 16;
        fmt.nBlockAlign = 4;
        fmt.nAvgBytesPerSec = lab::Rate * 4;
        HWAVEOUT device{};
        MMRESULT result =
            waveOutOpen(&device, id, &fmt, reinterpret_cast<DWORD_PTR>(ready), 0, CALLBACK_EVENT);
        if (result) {
            error = result;
            if (task)
                AvRevertMmThreadCharacteristics(task);
            CloseHandle(ready);
            return;
        }
        std::array<WAVEHDR, Buffers> headers{};
        std::array<std::array<short, Frames * 2>, Buffers> data{};
        std::array<bool, Buffers> prepared{};
        auto fill = [&](int b) {
            float block[lab::Block * 2];
            for (int offset = 0; offset < Frames; offset += lab::Block) {
                const auto started = std::chrono::steady_clock::now();
                engine.render(block);
                const auto elapsed =
                    std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
                const auto load =
                    unsigned(std::min(9999., elapsed / (double(lab::Block) / lab::Rate) * 1000.));
                renderPermille = (renderPermille.load() * 7 + load) / 8;
                if (load > 1000)
                    ++lateBlocks;
                for (int i = 0; i < lab::Block * 2; ++i)
                    data[b][offset * 2 + i] = short(std::lround(block[i] * 32767));
            }
        };
        // Prime the entire queue before playback starts.
        result = waveOutPause(device);
        if (result) {
            error = result;
            alive = false;
        }
        for (int b = 0; b < Buffers && alive; ++b) {
            headers[b].lpData = reinterpret_cast<char*>(data[b].data());
            headers[b].dwBufferLength = sizeof(data[b]);
            result = waveOutPrepareHeader(device, &headers[b], sizeof(WAVEHDR));
            if (result) {
                error = result;
                alive = false;
                break;
            }
            prepared[b] = true;
            fill(b);
            result = waveOutWrite(device, &headers[b], sizeof(WAVEHDR));
            if (result) {
                error = result;
                alive = false;
                break;
            }
        }
        if (alive) {
            result = waveOutRestart(device);
            if (result) {
                error = result;
                alive = false;
            }
        }
        running = alive.load();
        // Refill in chronological order, including when multiple buffers finish
        // across the end of the ring during a single wakeup.
        lab::AudioQueue<Buffers> queue;
        while (alive) {
            if (!queue.refill(
                    [&](std::size_t index) { return alive && (headers[index].dwFlags & WHDR_DONE); },
                    [&](std::size_t index) {
                        fill(int(index));
                        result = waveOutWrite(device, &headers[index], sizeof(WAVEHDR));
                        if (result) {
                            error = result;
                            return false;
                        }
                        return true;
                    }))
                alive = false;
            if (alive)
                WaitForSingleObject(ready, 50);
        }
        waveOutReset(device);
        for (int b = 0; b < Buffers; ++b)
            if (prepared[b])
                waveOutUnprepareHeader(device, &headers[b], sizeof(WAVEHDR));
        waveOutClose(device);
        running = false;
        if (task)
            AvRevertMmThreadCharacteristics(task);
        CloseHandle(ready);
    }
};

class App {
public:
    enum class MidiRole {
        Surface = 0,
        Extension = 1,
        Keyboard = 2
    };
    struct MidiInputApi {
        decltype(&midiInGetNumDevs) count = midiInGetNumDevs;
        decltype(&midiInGetDevCapsW) caps = midiInGetDevCapsW;
        decltype(&midiInOpen) open = midiInOpen;
        decltype(&midiInStart) start = midiInStart;
        decltype(&midiInStop) stop = midiInStop;
        decltype(&midiInReset) reset = midiInReset;
        decltype(&midiInClose) close = midiInClose;
    };
    MidiInputApi midiInput;
    UINT midiPickerRelease = 0;

    struct MidiPort {
        App* owner = nullptr;
        HMIDIIN handle{};
        int deviceId = -1;
        MidiRole role = MidiRole::Surface;
        std::wstring name;
        int index = -1;
    };
    struct MacroTarget {
        int pad = -1, slot = -1, parameter = -1;
        double value = .5;
    };
    std::unique_ptr<lab::Engine> engineOwner;
    lab::Engine& engine;
    lab::HostedEditor* host = nullptr;
    uint64_t hostRevision = 0;
    lab::SurfaceState surface;
    AudioOutput audio{engine, host};
    HWND window{};
    std::filesystem::path base, library, kitLibrary, midiProfile, portableMidiProfile, midiDeviceSettings,
        midiProfileSource, currentProject, importedProject, appearanceDirectory, appearanceSettings,
        wallpaperPath;
    std::array<BrowserState, lab::SurfaceDisplays> browsers{};
    std::array<std::filesystem::path, 4> libraryRoots;
    int libraryPage = 0;
    std::filesystem::path pendingBrowserFile;
    std::filesystem::path browserKit;
    lab::SurfaceState beforeBrowser;
    bool hasBrowserReturn = false;
    static constexpr std::array<const wchar_t*, 4> libraryNames{L"Samples", L"Loops", L"Kits", L"Packs"};
    struct BrowserPreviewResult {
        uint64_t request;
        std::shared_ptr<const lab::Engine::PreviewSample> sample;
        std::string error;
    };
    std::future<BrowserPreviewResult> browserPreview;
    std::filesystem::path pendingBrowserPreview;
    uint64_t browserPreviewRequest = 0;
    int browserPreviewDisplay = -1;
    int selected = 0, tab = 0;
    bool smoke = false, smokeFailed = false;
    int smokeStep = 0;
    ULONGLONG smokeDeadline = 0;
    UINT audioId = WAVE_MAPPER;
    std::array<MidiPort, 8> midiPorts{};
    std::ofstream smokeTrace;
    std::string smokeSampleBeforeEdit;
    HMIDIOUT midiOutput{};
    std::wstring preferredMidiOutput;
    int songChoice = 0, songRepeats = 1, songSelected = 0, programSelected = 0;
    int audioRegionSelected = 0;
    int qLinkBank = 0, selectedQLink = 0;
    std::array<lab::MidiCcBinding, lab::SurfaceMidiQLinks> midiQlinks{};
    std::array<lab::MidiPadBinding, lab::SurfaceMidiPads> midiPads{};
    std::array<lab::MidiCommandBinding, lab::MidiCommandCount> midiCommands{};
    int midiLearnTarget = -1, midiLearnPad = -1, midiLearnCommand = -1;
    unsigned midiLastPacked = 0;
    unsigned midiMessageCount = 0;
    bool midiProfileLoaded = false;
    std::wstring preferredMidiDevice;
    std::array<lab::MidiPadBinding, 8> lpdPads{};
    std::array<lab::MidiCcBinding, 8> lpdKnobs{};
    std::array<MacroTarget, 8> legacyMacroTargets{};
    std::filesystem::path lpdProfile, lpdBackupProfile, lpdProfileSource;
    int lpdLearnPad = -1, lpdLearnKnob = -1, lastEffectPad = -1, lastEffectSlot = -1,
        lastEffectParameter = -1;
    std::array<lab::MidiCommandBinding, 8> lpdPages{};
    std::array<double, 8> lpdKnobPositions{};
    int lpdPage = 0, lpdLearnPage = -1;
    unsigned lpdLastPacked = 0, lpdMessageCount = 0;
    bool lpdLearnToggle = false;
    lab::MidiCommandBinding ribbonMidi;
    bool ribbonLearn = false, ribbonDrag = false;
    std::array<int, 16> defaultMaschineSoft{};
    int selectedMacro = 0, macroDrag = -1, macroDragY = 0;
    int looperBars = 1;
    bool looperReverse = false;
    ULONGLONG lastTempoTap = 0;
    std::array<double, 4> tempoTapIntervals{};
    int tempoTapCount = 0;
    UINT inputId = WAVE_MAPPER;
    WaveInput waveInput;
    int fixedVelocity = 0, variationSource = 0, variationDestination = 1, variationFills = 1;
    struct LiveKeys {
        std::array<lab::LiveMelodyNote, lab::PadChordVoices> notes{};
        lab::MelodyNotes arpeggio = lab::NoMelodyNotes;
        uint64_t arpGeneration = 0;
        int repeatPad = -1;
        explicit operator bool() const { return bool(notes.front()) || arpGeneration != 0 || repeatPad >= 0; }
    };
    std::unordered_map<unsigned, LiveKeys> midiMelody;
    std::array<LiveKeys, lab::Pads> computerMelody{};
    LiveKeys mouseMelody;
    std::wstring status = L"Clique sur un pad pour jouer. Clic droit pour charger un WAV.";
    std::array<ULONGLONG, 16> flashed{};
    int mouseX = -1, mouseY = -1;
    int width = DesignWidth, height = DesignHeight;
    // Physical layout state. 0=Pad, 1=Keyboard, 2=Chords, 3=Step.
    int padMode = 0, padGroup = 0, stepTrack = 0, eventStep = 0, listEditRow = 0, colorSelection = 3,
        mixerBank = 0, mixerParameter = 0, padMixerBank = 0, padMixerParameter = 0,
        duplicateSourceSequence = -1;
    int editSourcePad = 0, editDestinationPad = 1, editPadRole = 0, eraseSequence = 0, eraseTrack = 0,
        eraseStartStep = 0, eraseEndStep = 15;
    bool colorAllPads = false, selectLatch = false, soloLatch = false, muteLatch = false, recordArmed = false,
         automationWrite = false, projectDirty = false, sequencerView = false, stepFollow = false;
    int recordQuantize = 16;
    int copiedBarSequence = -1, copiedBar = -1, copiedPattern = -1, copiedKitProgram = -1;
    int editBlock = -1, editMeasure = 0;
    lab::EditScope stepEditScope = lab::EditScope::Track;
    bool padTargetSelected = false;
    int fxFirstPad = 0, fxPad = 0, fxCatalogCursor = 0;
    bool fxChoosingSlot = false;
    int settingsCategory = 0, settingsChoice = 0;
    std::shared_ptr<const lab::Engine::EditContents> editClipboard, editUndo;
    std::wstring editClipboardName;
    lab::EditTarget editUndoTarget;
    COLORREF themeBackground = bg, themeButtons = RGB(28, 34, 45), themePads = RGB(132, 161, 250);
    ULONG_PTR gdiplusToken = 0;
    Gdiplus::Image* wallpaperImage = nullptr;
    HBITMAP scaledWallpaper{};
    int wallpaperWidth = 0, wallpaperHeight = 0;
    COLORREF wallpaperBase{};
    std::unique_ptr<lab::Snapshot> paintSnapshot = std::make_unique<lab::Snapshot>();
    bool paintSnapshotDirty = true;
    explicit App(lab::HostedEditor* editor = nullptr)
        : engineOwner(editor ? nullptr : std::make_unique<lab::Engine>()),
          engine(editor ? editor->editorEngine() : *engineOwner), host(editor) {
        Gdiplus::GdiplusStartupInput startup;
        Gdiplus::GdiplusStartup(&gdiplusToken, &startup, nullptr);
        wchar_t path[32768];
        DWORD n = GetModuleFileNameW(nullptr, path, 32768);
        base = std::filesystem::path(std::wstring(path, n)).parent_path();
        if (host)
            base = host->editorDirectory();
        library = base / L"samples";
        kitLibrary = base / L"kits";
        portableMidiProfile = base / L"profiles" / L"MaschinePlus.kickmidi";
        lpdProfile = base / L"profiles" / L"LPD8.kickmidi";
        appearanceDirectory = base / L"appearance";
        appearanceSettings = appearanceDirectory / L"KickLab.kicktheme";
        wchar_t local[32768];
        DWORD localSize = GetEnvironmentVariableW(L"LOCALAPPDATA", local, 32768);
        const auto settingsRoot = localSize && localSize < 32768
                                      ? std::filesystem::path(std::wstring(local, localSize)) / L"KICKLab"
                                      : base;
        midiProfile = settingsRoot / L"profiles" / L"MaschinePlus.kickmidi";
        lpdBackupProfile = midiProfile.parent_path() / L"LPD8.kickmidi";
        midiDeviceSettings = settingsRoot / L"midi-device.txt";
        for (auto& binding : midiQlinks)
            binding.mode = lab::MidiCcMode::Auto;
        defaultMaschineSoft.fill(-1);
        std::error_code ec;
        std::filesystem::create_directories(library, ec);
        std::filesystem::create_directories(kitLibrary / L"User", ec);
        loadLibraryRoots();
        std::filesystem::create_directories(appearanceDirectory, ec);
        for (auto& browser : browsers)
            browser.directory = library;
        std::filesystem::create_directories(midiProfile.parent_path(), ec);
        std::filesystem::create_directories(portableMidiProfile.parent_path(), ec);
        for (int i = 0; i < 8; ++i) {
            midiPorts[i].owner = this;
            midiPorts[i].index = i;
            lpdPads[i] = {0, 36 + i};
            lpdKnobs[i].channel = 0;
            lpdKnobs[i].cc = 1 + i;
            lpdKnobs[i].mode = lab::MidiCcMode::Absolute;
        }
        if (!host) {
            loadMidiDevicePreference();
            loadMidiProfile();
            loadLpdProfile();
            SetCurrentDirectoryW(base.c_str());
        }
        loadAppearance();
    }
    ~App() {
        cancelLibraryImport = true;
        stopBrowserPreview();
        if (!host) {
            closeMidi();
            closeMidiOutput();
            audio.stop();
        }
        if (scaledWallpaper)
            DeleteObject(scaledWallpaper);
        delete wallpaperImage;
        wallpaperImage = nullptr;
        if (gdiplusToken)
            Gdiplus::GdiplusShutdown(gdiplusToken);
    }
    void initialise(HWND h) {
        window = h;
        if (host) {
            hostRevision = host->restoredRevision();
            readHostedProject();
            audio.running = true;
            SetTimer(h, 1, 16, nullptr);
            DragAcceptFiles(h, TRUE);
            return;
        }
        const int loaded = lab::loadDemoKit(engine, base / L"demo-kit");
        if (smoke) {
            std::error_code ec;
            const auto folder = library / L"DoubleClick";
            std::filesystem::create_directories(folder, ec);
            ec.clear();
            std::filesystem::copy_file(base / L"demo-kit" / L"01-Kick.wav", folder / L"Smoke.wav",
                                       std::filesystem::copy_options::overwrite_existing, ec);
        }
        if (loaded == 16)
            status = L"Kit chargé. Pattern vide ; le bouton Démo charge le pattern d'exemple.";
        else
            status = L"Kit de démonstration incomplet : " + number(loaded) + L"/16 fichiers.";
        audio.start(audioId);
        if (!autoConnectMidi())
            status += (midiProfileLoaded ? L" · Profil MIDI chargé, entrée MIDI déconnectée."
                                         : L" · Aucun profil MIDI chargé.");
        autoConnectMidiOutput();
        updateProjectTitle();
        SetTimer(h, 1, 16, nullptr);
        DragAcceptFiles(h, TRUE);
    }
    void readHostedProject() {
        currentProject.clear();
        importedProject.clear();
        projectDirty = false;
        resetProjectUi();
        const auto snapshot = engine.snapshot();
        padGroup = snapshot.group;
        programSelected = snapshot.program;
        const auto& sequence = snapshot.sequences[snapshot.sequence];
        padMode = sequence.mode == lab::PerformanceMode::Drum    ? 0
                  : sequence.chords.bank == lab::ChordBank::Free ? 1
                                                                 : 2;
        selectTrack(snapshot.selectedTrack);
        status = host->followsHost() ? L"VST3 · le transport suit l’hôte." : L"VST3 · transport KICK manuel.";
    }
    void refreshHostedProject() {
        if (!host || hostRevision == host->restoredRevision())
            return;
        hostRevision = host->restoredRevision();
        readHostedProject();
    }
    bool hostTransport() const { return host && host->followsHost(); }
    bool allowTransport() {
        if (!hostTransport())
            return true;
        status =
            L"Transport hôte actif · utilise Play et Stop dans le DAW, ou désactive le suivi dans Settings.";
        return false;
    }
    void closeMidiPort(MidiPort& port) {
        if (!port.handle)
            return;
        midiInput.stop(port.handle);
        midiInput.reset(port.handle);
        midiInput.close(port.handle);
        port.handle = nullptr;
        port.deviceId = -1;
        port.name.clear();
    }
    void closeMidi() {
        for (auto& port : midiPorts)
            closeMidiPort(port);
    }
    bool anyMidiInput() const {
        return std::any_of(midiPorts.begin(), midiPorts.end(),
                           [](const auto& port) { return port.handle != nullptr; });
    }
    static void CALLBACK midiCallback(HMIDIIN, UINT message, DWORD_PTR instance, DWORD_PTR packed,
                                      DWORD_PTR) {
        if (message != MIM_DATA)
            return;
        auto* port = reinterpret_cast<MidiPort*>(instance);
        if (port && port->owner)
            PostMessageW(port->owner->window, MidiMessage, static_cast<WPARAM>(packed & 0xffffff),
                         static_cast<LPARAM>(port->index));
    }
    std::wstring midiDeviceName(UINT id) const {
        MIDIINCAPSW caps{};
        return midiInput.caps(id, &caps, sizeof(caps)) == MMSYSERR_NOERROR ? std::wstring(caps.szPname)
                                                                           : std::wstring();
    }
    static std::wstring lowerMidiName(std::wstring name) {
        std::transform(name.begin(), name.end(), name.begin(),
                       [](wchar_t c) { return wchar_t(std::towlower(c)); });
        return name;
    }
    static MidiRole midiRoleFor(const std::wstring& name) {
        const auto lower = lowerMidiName(name);
        if (lower.find(L"lpd8") != std::wstring::npos)
            return MidiRole::Extension;
        if (lower.find(L"mpk mini") != std::wstring::npos || lower.find(L"mpkmini") != std::wstring::npos)
            return MidiRole::Keyboard;
        return MidiRole::Surface;
    }
    static const wchar_t* midiRoleLabel(MidiRole role) {
        switch (role) {
            case MidiRole::Extension:
                return L"extension LPD8";
            case MidiRole::Keyboard:
                return L"clavier mélodique";
            default:
                return L"surface principale";
        }
    }
    static std::wstring midiInputError(MMRESULT result) {
        if (result == MMSYSERR_ALLOCATED)
            return L"Ce port est déjà utilisé. Ferme l’application qui l’utilise, puis réessaie.";
        wchar_t message[256]{};
        if (midiInGetErrorTextW(result, message, DWORD(std::size(message))) == MMSYSERR_NOERROR && message[0])
            return message;
        return L"Erreur MIDI Windows " + number(int(result)) + L".";
    }
    void loadMidiDevicePreference() {
        std::ifstream file(midiDeviceSettings.u8string());
        std::string name;
        if (std::getline(file, name))
            preferredMidiDevice = wide(name);
        if (std::getline(file, name))
            preferredMidiOutput = wide(name);
    }
    bool saveMidiDevicePreference() {
        std::error_code ec;
        std::filesystem::create_directories(midiDeviceSettings.parent_path(), ec);
        if (ec)
            return false;
        std::ofstream file(midiDeviceSettings.u8string(), std::ios::trunc);
        if (!file)
            return false;
        file << utf8(preferredMidiDevice) << '\n' << utf8(preferredMidiOutput) << '\n';
        return bool(file);
    }
    std::wstring midiOutputName(UINT id) const {
        MIDIOUTCAPSW caps{};
        if (midiOutGetDevCapsW(id, &caps, sizeof(caps)) != MMSYSERR_NOERROR)
            return {};
        return caps.szPname;
    }
    void closeMidiOutput() {
        if (!midiOutput)
            return;
        midiOutReset(midiOutput);
        midiOutClose(midiOutput);
        midiOutput = nullptr;
    }
    void drainMidiOutput() {
        if (host)
            return;
        std::array<uint32_t, 1024> messages{};
        const int count = engine.readMidiOutput(messages.data(), int(messages.size()));
        for (int i = 0; midiOutput && i < count; ++i) {
            if (midiOutShortMsg(midiOutput, messages[i]) != MMSYSERR_NOERROR) {
                closeMidiOutput();
                status = L"Sortie MIDI déconnectée. Choisis un port dans Settings.";
            }
        }
    }
    bool openMidiOutput(UINT id) {
        HMIDIOUT replacement{};
        if (midiOutOpen(&replacement, id, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
            status = L"Impossible d'ouvrir cette sortie MIDI.";
            return false;
        }
        drainMidiOutput();
        closeMidiOutput();
        midiOutput = replacement;
        preferredMidiOutput = midiOutputName(id);
        status = L"Sortie MIDI : " + preferredMidiOutput;
        return true;
    }
    void autoConnectMidiOutput() {
        if (preferredMidiOutput.empty() || smoke)
            return;
        for (UINT id = 0; id < midiOutGetNumDevs(); ++id)
            if (midiOutputName(id) == preferredMidiOutput) {
                openMidiOutput(id);
                return;
            }
    }
    void midiOutputMenu() {
        if (host) {
            status = L"Sortie MIDI fournie par la piste VST3 de l’hôte.";
            return;
        }
        HMENU menu = CreatePopupMenu();
        if (!menu)
            return;
        AppendMenuW(menu, MF_STRING | (midiOutput ? 0 : MF_CHECKED), 1, L"Désactiver la sortie MIDI");
        for (UINT id = 0; id < midiOutGetNumDevs(); ++id) {
            const auto name = midiOutputName(id);
            if (!name.empty())
                AppendMenuW(menu, MF_STRING | (midiOutput && name == preferredMidiOutput ? MF_CHECKED : 0),
                            2 + id, name.c_str());
        }
        POINT point;
        GetCursorPos(&point);
        const UINT choice =
            TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, point.x, point.y, 0, window, nullptr);
        DestroyMenu(menu);
        if (choice == 1) {
            closeMidiOutput();
            preferredMidiOutput.clear();
            saveMidiDevicePreference();
            status = L"Sortie MIDI désactivée.";
        } else if (choice > 1 && openMidiOutput(choice - 2))
            saveMidiDevicePreference();
    }
    MMRESULT startMidiInput(MidiPort& port, UINT id, bool& failedAtStart) {
        auto start = [&](DWORD mode, DWORD_PTR callback, DWORD_PTR context) {
            failedAtStart = false;
            HMIDIIN opened{};
            const MMRESULT result = midiInput.open(&opened, id, callback, context, mode);
            if (result != MMSYSERR_NOERROR)
                return result;
            const MMRESULT started = midiInput.start(opened);
            if (started != MMSYSERR_NOERROR) {
                failedAtStart = true;
                midiInput.close(opened);
            } else
                port.handle = opened;
            return started;
        };
        // Keep the original callback path and try WinMM's window delivery if
        // the driver fails to initialise it. Busy ports need to be released.
        MMRESULT result = start(CALLBACK_FUNCTION, reinterpret_cast<DWORD_PTR>(&midiCallback),
                                reinterpret_cast<DWORD_PTR>(&port));
        if (result != MMSYSERR_NOERROR && result != MMSYSERR_ALLOCATED && window)
            result = start(CALLBACK_WINDOW, reinterpret_cast<DWORD_PTR>(window), 0);
        return result;
    }
    bool openMidiDevice(UINT id, MidiRole role, bool remember = false) {
        if (host)
            return false;
        const auto name = midiDeviceName(id);
        if (name.empty()) {
            status = L"Ce port MIDI a disparu. Rouvre la liste des entrées.";
            return false;
        }
        auto previous = midiPorts.end();
        for (auto it = midiPorts.begin(); it != midiPorts.end(); ++it)
            if (it->handle) {
                if (it->deviceId == int(id)) {
                    status = L"MIDI connecté : " + it->name + L" · " + midiRoleLabel(it->role) + L".";
                    return true;
                }
                if (role == MidiRole::Surface && it->role == role)
                    previous = it;
            }
        auto target = previous;
        const int previousId = previous != midiPorts.end() ? previous->deviceId : -1;
        const std::wstring previousName = previous != midiPorts.end() ? previous->name : L"";
        if (target == midiPorts.end())
            target = std::find_if(midiPorts.begin(), midiPorts.end(),
                                  [](const auto& port) { return !port.handle; });
        if (target == midiPorts.end()) {
            status = L"Nombre maximal d’entrées MIDI atteint.";
            return false;
        }
        // Maschine's DIN and Virtual endpoints can share driver resources.
        // Release only the old surface before opening its replacement.
        closeMidiPort(*target);
        bool failedAtStart = false;
        const MMRESULT result = startMidiInput(*target, id, failedAtStart);
        if (result != MMSYSERR_NOERROR) {
            status = name + (failedAtStart ? L" — démarrage du port : " : L" — ouverture du port : ") +
                     midiInputError(result) + L" (WinMM " + number(int(result)) + L")";
            bool restoreFailedAtStart = false;
            if (previousId >= 0 && midiDeviceName(UINT(previousId)) == previousName &&
                startMidiInput(*target, UINT(previousId), restoreFailedAtStart) == MMSYSERR_NOERROR) {
                target->deviceId = previousId;
                target->name = previousName;
                status += L"\nEntrée précédente reconnectée : " + previousName + L".";
            }
            return false;
        }
        target->name = name;
        target->deviceId = int(id);
        target->role = role;
        if (role == MidiRole::Surface) {
            for (auto& binding : midiQlinks)
                binding = {binding.channel, binding.cc, binding.mode};
            for (auto& binding : midiCommands)
                binding.lastValue = -1;
            if (remember) {
                preferredMidiDevice = name;
                saveMidiDevicePreference();
            }
        }
        status = L"MIDI connecté : " + name + L" · " + midiRoleLabel(role) + L".";
        return true;
    }
    bool autoConnectMidi() {
        int preferred = -1, virtualMaschine = -1, onlyMaschine = -1, maschineCount = 0;
        std::vector<std::pair<UINT, MidiRole>> otherInputs;
        for (UINT id = 0, count = midiInput.count(); id < count; ++id) {
            const auto name = midiDeviceName(id);
            if (name.empty())
                continue;
            const auto role = midiRoleFor(name);
            if (role != MidiRole::Surface) {
                otherInputs.emplace_back(id, role);
                continue;
            }
            if (!preferredMidiDevice.empty() &&
                CompareStringOrdinal(name.c_str(), -1, preferredMidiDevice.c_str(), -1, TRUE) == CSTR_EQUAL)
                preferred = int(id);
            const auto lower = lowerMidiName(name);
            if (lower.find(L"maschine") != std::wstring::npos) {
                onlyMaschine = int(id);
                ++maschineCount;
                if (lower.find(L"virtual") != std::wstring::npos)
                    virtualMaschine = int(id);
            }
        }
        bool opened = preferred >= 0 && openMidiDevice(UINT(preferred), MidiRole::Surface, true);
        const int fallback = virtualMaschine >= 0 ? virtualMaschine : maschineCount == 1 ? onlyMaschine : -1;
        if (!opened && fallback >= 0 && fallback != preferred)
            opened = openMidiDevice(UINT(fallback), MidiRole::Surface, true);
        for (const auto& input : otherInputs)
            opened = openMidiDevice(input.first, input.second) || opened;
        return opened;
    }
    bool loadMidiProfileFile(const std::filesystem::path& source, bool requireMappings = false,
                             bool currentProfile = false) {
        const auto contents = lab::midi_files::read(source);
        const bool hasMappings = lab::midi_files::hasSettings(contents);
        if (requireMappings && !hasMappings &&
            !(currentProfile && contents.find("# Saved explicitly by KICK Lab") != std::string::npos))
            return false;
        std::istringstream file(contents);
        std::string signature;
        int version = 0;
        file >> signature >> version;
        if (signature != "KICKMIDI" || (version < 1 || version > 8))
            return false;
        std::array<lab::MidiCcBinding, lab::SurfaceMidiQLinks> loadedQlinks{};
        std::array<lab::MidiPadBinding, lab::SurfaceMidiPads> loadedPads{};
        std::array<lab::MidiCommandBinding, lab::MidiCommandCount> loadedCommands{};
        for (auto& binding : loadedQlinks)
            binding.mode = lab::MidiCcMode::Auto;
        const int storedQlinks = version >= 4 ? lab::SurfaceMidiQLinks : 8;
        for (int expected = 0; expected < storedQlinks; ++expected) {
            char record = 'Q';
            int index = -1, channel = -1, cc = -1, mode = 0;
            if (version >= 2)
                file >> record;
            if (!(file >> index >> channel >> cc >> mode) || record != 'Q' || index != expected ||
                channel < -1 || channel > 15 || cc < -1 || cc > 127 || mode < 0 ||
                mode > (version >= 7 ? 3 : 2))
                return false;
            const auto protocol = version < 7 && mode == 0 ? lab::MidiCcMode::Auto : lab::MidiCcMode(mode);
            loadedQlinks[index] = {channel, cc, protocol};
        }
        const int storedPads = version >= 4 ? lab::SurfaceMidiPads : version == 3 ? lab::SurfacePads : 0;
        for (int expected = 0; expected < storedPads; ++expected) {
            char record = 0;
            int index = -1, channel = -1, note = -1;
            if (!(file >> record >> index >> channel >> note) || record != 'P' || index != expected ||
                channel < -1 || channel > 15 || note < -1 || note > 127)
                return false;
            loadedPads[index] = {channel, note};
        }
        if (version >= 2) {
            const int storedCommands = version < 3   ? int(lab::MidiCommandTarget::Turn) + 1
                                       : version < 4 ? int(lab::MidiCommandTarget::Back) + 1
                                       : version < 5 ? int(lab::MidiCommandTarget::Soft9)
                                       : version < 8 ? int(lab::MidiCommandTarget::Slide)
                                                     : lab::MidiCommandCount;
            for (int expected = 0; expected < storedCommands; ++expected) {
                char record = 0;
                int index = -1, kind = 0, channel = -1, numberValue = -1, mode = 0,
                    buttonMode =
                        int(lab::midiDefaultButtonMode(static_cast<lab::MidiCommandTarget>(expected)));
                if (!(file >> record >> index >> kind >> channel >> numberValue >> mode) || record != 'C' ||
                    index != expected || kind < 0 || kind > 2 || channel < -1 || channel > 15 ||
                    numberValue < -1 || numberValue > 127 || mode < 0 || mode > 2)
                    return false;
                if (version >= 6 && (!(file >> buttonMode) || buttonMode < 0 || buttonMode > 2))
                    return false;
                auto& binding = loadedCommands[index];
                binding.kind = static_cast<lab::MidiMessageKind>(kind);
                binding.channel = channel;
                binding.number = numberValue;
                binding.mode = static_cast<lab::MidiCcMode>(mode);
                binding.buttonMode = static_cast<lab::MidiButtonMode>(buttonMode);
            }
        }
        auto& turn = loadedCommands[int(lab::MidiCommandTarget::Turn)];
        if (turn.kind != lab::MidiMessageKind::None) {
            std::wstring lower = preferredMidiDevice;
            std::transform(lower.begin(), lower.end(), lower.begin(),
                           [](wchar_t c) { return wchar_t(std::towlower(c)); });
            if (lower.find(L"maschine") != std::wstring::npos)
                turn.mode = lab::MidiCcMode::Absolute;
            else if (version < 4)
                turn.mode = lab::MidiCcMode::Relative1;
            // A legacy Learn could assign the encoder CC to Left/Right as well.
            // One physical tick then both moved the cursor and left the current
            // browser folder. Rotation owns its CC exclusively.
            if (turn.kind == lab::MidiMessageKind::ControlChange)
                for (int target = 0; target < lab::MidiCommandCount; ++target) {
                    if (target == int(lab::MidiCommandTarget::Turn))
                        continue;
                    auto& other = loadedCommands[target];
                    if (other.kind == turn.kind && other.channel == turn.channel &&
                        other.number == turn.number)
                        other = {};
                }
        }
        lab::MidiCommandBinding ribbon;
        std::string line;
        while (std::getline(file, line)) {
            std::istringstream row(line);
            char tag = 0;
            int channel = -1, number = -1, kind = 0;
            if (!(row >> tag) || tag != 'R')
                continue;
            if (!(row >> channel >> number >> kind) || channel < 0 || channel > 15 || number < 0 ||
                number > 127 || kind < int(lab::MidiMessageKind::ControlChange) ||
                kind > int(lab::MidiMessageKind::PitchBend))
                return false;
            ribbon = {lab::MidiMessageKind(kind), channel, number};
        }
        midiQlinks = loadedQlinks;
        midiPads = loadedPads;
        midiCommands = loadedCommands;
        ribbonMidi = ribbon;
        midiProfileLoaded = hasMappings;
        midiProfileSource = source;
        return true;
    }
    bool writeMidiProfile(const std::filesystem::path& destination) {
        std::error_code ec;
        std::filesystem::create_directories(destination.parent_path(), ec);
        if (ec)
            return false;
        auto temporary = destination;
        temporary += L".tmp";
        std::ofstream file(temporary.u8string(), std::ios::trunc);
        if (!file)
            return false;
        file << "KICKMIDI 8\n";
        for (int index = 0; index < int(midiQlinks.size()); ++index) {
            const auto& binding = midiQlinks[index];
            file << "Q " << index << ' ' << binding.channel << ' ' << binding.cc << ' ' << int(binding.mode)
                 << '\n';
        }
        for (int index = 0; index < int(midiPads.size()); ++index) {
            const auto& binding = midiPads[index];
            file << "P " << index << ' ' << binding.channel << ' ' << binding.note << '\n';
        }
        for (int index = 0; index < lab::MidiCommandCount; ++index) {
            const auto& binding = midiCommands[index];
            file << "C " << index << ' ' << int(binding.kind) << ' ' << binding.channel << ' '
                 << binding.number << ' ' << int(binding.mode) << ' ' << int(binding.buttonMode) << '\n';
        }
        if (ribbonMidi.kind != lab::MidiMessageKind::None)
            file << "R " << ribbonMidi.channel << ' ' << ribbonMidi.number << ' ' << int(ribbonMidi.kind)
                 << '\n';
        file << "# Saved explicitly by KICK Lab\n";
        file.close();
        if (!file)
            return false;
        return lab::midi_files::install(temporary, destination);
    }
    bool saveMidiProfile() {
        const bool portable = writeMidiProfile(portableMidiProfile);
        const bool persistent = midiProfile == portableMidiProfile ? portable : writeMidiProfile(midiProfile);
        if (portable || persistent) {
            midiProfileSource = portable ? portableMidiProfile : midiProfile;
            midiProfileLoaded = lab::midi_files::hasSettings(lab::midi_files::read(midiProfileSource));
        }
        return portable || persistent;
    }
    std::vector<std::filesystem::path> midiProfileCandidates(bool extended) const {
        using lab::midi_files::Candidates;
        Candidates candidates;
        candidates.addProfiles(portableMidiProfile.parent_path());
        candidates.addProfiles(midiProfile.parent_path());
        candidates.addPortableFolders(base.parent_path(), 2);
        if (extended) {
            candidates.addPortableFolders(Candidates::knownFolder(FOLDERID_Downloads), 2);
            candidates.addPortableFolders(Candidates::knownFolder(FOLDERID_Desktop), 2);
            candidates.addDeletedProfiles();
        }
        return candidates.newestFirst();
    }
    bool loadMidiProfile() {
        if (loadMidiProfileFile(portableMidiProfile, true, true) ||
            loadMidiProfileFile(midiProfile, true, true))
            return true;
        const auto candidates = midiProfileCandidates(false);
        return std::any_of(candidates.begin(), candidates.end(),
                           [this](const auto& source) { return loadMidiProfileFile(source, true); });
    }
    bool writeLpdProfile(const std::filesystem::path& destination) {
        std::error_code error;
        std::filesystem::create_directories(destination.parent_path(), error);
        if (error)
            return false;
        const auto temporary = lab::midi_files::sidecar(destination, L".tmp");
        std::ofstream file(temporary.u8string(), std::ios::trunc);
        if (!file)
            return false;
        file << std::setprecision(17) << "KICKLPD8 2\n";
        for (int i = 0; i < 8; ++i)
            file << "P " << i << ' ' << lpdPads[i].channel << ' ' << lpdPads[i].note << '\n';
        for (int i = 0; i < 8; ++i)
            file << "K " << i << ' ' << lpdKnobs[i].channel << ' ' << lpdKnobs[i].cc << ' '
                 << legacyMacroTargets[i].pad << ' ' << legacyMacroTargets[i].slot << ' '
                 << legacyMacroTargets[i].parameter << ' ' << legacyMacroTargets[i].value << '\n';
        for (int i = 0; i < 8; ++i)
            file << "C " << i << ' ' << lpdPages[i].channel << ' ' << lpdPages[i].number << ' '
                 << int(lpdPages[i].buttonMode) << '\n';
        file.close();
        return file && lab::midi_files::install(temporary, destination);
    }
    bool saveLpdProfile() {
        const bool portable = writeLpdProfile(lpdProfile);
        const bool persistent = lpdProfile == lpdBackupProfile ? portable : writeLpdProfile(lpdBackupProfile);
        if (portable || persistent)
            lpdProfileSource = portable ? lpdProfile : lpdBackupProfile;
        return portable || persistent;
    }
    bool loadLpdProfileFile(const std::filesystem::path& source) {
        const auto contents = lab::midi_files::read(source);
        if (!lab::midi_files::hasSettings(contents))
            return false;
        std::istringstream file(contents);
        std::string signature;
        int version = 0;
        if (!(file >> signature >> version) || signature != "KICKLPD8" || (version != 1 && version != 2))
            return false;
        auto pads = lpdPads;
        auto knobs = lpdKnobs;
        auto targets = legacyMacroTargets;
        for (int expected = 0; expected < 8; ++expected) {
            char record = 0;
            int index = -1, channel = -1, note = -1;
            if (!(file >> record >> index >> channel >> note) || record != 'P' || index != expected ||
                channel < -1 || channel > 15 || note < -1 || note > 127)
                return false;
            pads[index] = {channel, note};
        }
        for (int expected = 0; expected < 8; ++expected) {
            char record = 0;
            int index = -1, channel = -1, cc = -1, pad = -1, slot = -1, parameter = -1;
            double value = .5;
            if (!(file >> record >> index >> channel >> cc >> pad >> slot >> parameter >> value) ||
                record != 'K' || index != expected || channel < -1 || channel > 15 || cc < -1 || cc > 127 ||
                pad < -1 || pad >= lab::Pads || slot < -1 || slot >= lab::InsertSlots || parameter < -1 ||
                parameter >= lab::InsertParameters || !std::isfinite(value))
                return false;
            knobs[index].channel = channel;
            knobs[index].cc = cc;
            knobs[index].mode = lab::MidiCcMode::Absolute;
            targets[index] = {pad, slot, parameter, std::clamp(value, 0., 1.)};
        }
        decltype(lpdPages) pages{};
        if (version == 2)
            for (int expected = 0; expected < 8; ++expected) {
                char record = 0;
                int index = -1, channel = -1, cc = -1, mode = 0;
                if (!(file >> record >> index >> channel >> cc >> mode) || record != 'C' ||
                    index != expected || channel < -1 || channel > 15 || cc < -1 || cc > 127 || mode < 0 ||
                    mode > 1)
                    return false;
                pages[index] = {lab::MidiMessageKind::ControlChange, channel, cc, lab::MidiCcMode::Absolute,
                                lab::MidiButtonMode(mode)};
            }
        lpdPads = pads;
        lpdKnobs = knobs;
        legacyMacroTargets = targets;
        lpdPages = pages;
        lpdProfileSource = source;
        return true;
    }
    bool loadLpdProfile() {
        // An older build can leave a complete Learn in the staging file when
        // replacing its backup fails. Only prefer valid, newer staging data.
        for (const auto& profile : {lpdProfile, lpdBackupProfile}) {
            const auto temporary = lab::midi_files::sidecar(profile, L".tmp");
            std::error_code error;
            const auto stagedAt = std::filesystem::last_write_time(temporary, error);
            if (!error) {
                const auto savedAt = std::filesystem::last_write_time(profile, error);
                if ((error || stagedAt > savedAt) && loadLpdProfileFile(temporary))
                    return true;
            }
            if (loadLpdProfileFile(profile))
                return true;
        }
        const auto candidates = midiProfileCandidates(false);
        return std::any_of(candidates.begin(), candidates.end(),
                           [this](const auto& source) { return loadLpdProfileFile(source); });
    }
    void recoverMidiProfiles() {
        const auto candidates = midiProfileCandidates(true);
        std::wstring report;
        if (!midiProfileLoaded) {
            for (const auto& source : candidates)
                if (loadMidiProfileFile(source, true)) {
                    const bool saved = saveMidiProfile();
                    report +=
                        L"Maschine+ : " + source.wstring() +
                        (saved ? L"\nCopié dans les profils KICK.\n" : L"\nChargé pour cette session.\n");
                    break;
                }
        }
        const bool hasLpdSettings = !lpdProfileSource.empty() &&
                                    lab::midi_files::hasSettings(lab::midi_files::read(lpdProfileSource));
        if (!hasLpdSettings) {
            for (const auto& source : candidates)
                if (loadLpdProfileFile(source)) {
                    const bool saved = saveLpdProfile();
                    report +=
                        L"\nLPD8 : " + source.wstring() +
                        (saved ? L"\nCopié dans les profils KICK.\n" : L"\nChargé pour cette session.\n");
                    break;
                }
        }
        if (report.empty())
            report =
                midiProfileLoaded || hasLpdSettings
                    ? L"Les profils déjà chargés sont conservés. Aucune autre sauvegarde utilisable trouvée."
                    : L"Aucun profil avec des assignations n’a été trouvé dans les sauvegardes, les dossiers KICK ou la Corbeille.";
        MessageBoxW(window, report.c_str(), L"Récupération des profils MIDI", MB_OK | MB_ICONINFORMATION);
    }
    void midiKeyboardData(int type, int note, int velocity, unsigned sourceKey) {
        if (type != 0x90 || velocity == 0)
            return;
        const auto snapshot = engine.snapshot();
        const auto& sequence = snapshot.sequences[snapshot.sequence];
        int pad = sequence.melodySourceTrack();
        if (sequence.mode == lab::PerformanceMode::Drum) {
            if (sequence.editMelodyTrack < 0)
                pad = selected;
            engine.setPerformanceMode(lab::PerformanceMode::Chromatic);
            engine.setMelodicSourcePad(pad);
            markProjectDirty();
        }
        const lab::MelodyNotes notes{note, -1, -1, -1};
        if (snapshot.noteRepeat) {
            syncRepeatMode(true);
            startLiveArpeggio(midiMelody[sourceKey], pad, notes, inputVelocity(velocity));
        } else
            startLiveMelody(midiMelody[sourceKey], pad, notes, sequence.rootNote, inputVelocity(velocity));
    }
    bool midiExtensionData(int type, int channel, int data1, int data2) {
        if (lpdLearnPad >= 0 && type != 0x90)
            return false;
        if ((lpdLearnPage >= 0 || lpdLearnKnob >= 0) && type != 0xb0)
            return false;
        if (type == 0x90 && data2 > 0) {
            if (lpdLearnPad >= 0) {
                const int learned = lpdLearnPad;
                for (auto& pad : lpdPads)
                    if (pad.matches(channel, data1))
                        pad = {};
                lpdPads[learned] = {channel, data1};
                lpdLearnPad = -1;
                status = saveLpdProfile()
                             ? L"LPD8 · pad Note " + std::wstring(1, wchar_t(L'A' + learned)) + L" appris."
                             : L"Impossible de sauvegarder le profil LPD8.";
                return true;
            }
            for (int i = 0; i < 8; ++i)
                if (lpdPads[i].matches(channel, data1)) {
                    selectGroupBlock(i);
                    return true;
                }
        }
        if (type != 0xb0)
            return false;
        const auto knobMatches = [&](const auto& binding) {
            return binding.channel == channel && binding.cc == data1;
        };
        const auto pageMatches = [&](const auto& binding) {
            return binding.channel == channel && binding.number == data1;
        };
        if (lpdLearnPage >= 0) {
            if (std::any_of(lpdKnobs.begin(), lpdKnobs.end(), knobMatches)) {
                status = L"Ce CC pilote déjà un potentiomètre du LPD8. Choisis un autre CC pour le pad.";
                return true;
            }
            const int learned = lpdLearnPage;
            auto& target = lpdPages[learned];
            const auto mode = lpdLearnToggle ? lab::MidiButtonMode::Toggle : lab::MidiButtonMode::Momentary;
            if (data2 == 0 && mode == lab::MidiButtonMode::Momentary)
                return true;
            for (int i = 0; i < 8; ++i)
                if (i != learned && pageMatches(lpdPages[i]))
                    lpdPages[i] = {};
            target = {lab::MidiMessageKind::ControlChange, channel, data1,
                      lab::MidiCcMode::Absolute,           mode,    data2};
            lpdLearnPage = -1;
            selectLpdPage(learned);
            status = saveLpdProfile() ? L"LPD8 · page " + std::wstring(lpdPageNames[learned]) + L" apprise."
                                      : L"Impossible de sauvegarder le profil LPD8.";
            return true;
        }
        if (lpdLearnKnob >= 0) {
            if (std::any_of(lpdPages.begin(), lpdPages.end(), pageMatches)) {
                status = L"Ce CC sélectionne déjà une page. Choisis un autre CC pour le potentiomètre.";
                return true;
            }
            const int learned = lpdLearnKnob;
            for (auto& knob : lpdKnobs)
                if (knobMatches(knob))
                    knob = {};
            lpdKnobs[learned] = {channel, data1, lab::MidiCcMode::Absolute};
            lpdKnobPositions[learned] = data2 / 127.;
            lpdLearnKnob = -1;
            status = saveLpdProfile() ? L"LPD8 · potentiomètre appris."
                                      : L"Impossible de sauvegarder le profil LPD8.";
            return true;
        }
        for (int i = 0; i < 8; ++i) {
            auto& page = lpdPages[i];
            if (!pageMatches(page))
                continue;
            bool pressed = false;
            if (lab::midiCommandTransition(page.buttonMode, page.lastValue, data2, pressed) &&
                (pressed || page.buttonMode == lab::MidiButtonMode::Toggle)) {
                if (surface.displays[surface.focusedDisplay].module == lab::DisplayModule::LpdMidiControl) {
                    selectLpdPage(i);
                    status = L"LPD8 · page " + std::wstring(lpdPageNames[i]) + L" reçue.";
                } else
                    openLpdPage(i);
            }
            page.lastValue = data2;
            return true;
        }
        for (int i = 0; i < 8; ++i)
            if (knobMatches(lpdKnobs[i])) {
                receiveLpdKnob(i, data2);
                return true;
            }
        return false;
    }
    void tapTempo() {
        const auto now = GetTickCount64();
        const auto interval = lastTempoTap ? now - lastTempoTap : 0;
        lastTempoTap = now;
        if (!interval || interval > 1500) {
            tempoTapCount = 0;
            status = L"TAP · continue de marquer le tempo.";
            return;
        }
        if (interval < 250)
            return;
        tempoTapIntervals[tempoTapCount % tempoTapIntervals.size()] = double(interval);
        ++tempoTapCount;
        const int count = std::min(tempoTapCount, int(tempoTapIntervals.size()));
        double sum = 0;
        for (int i = 0; i < count; ++i)
            sum += tempoTapIntervals[i];
        const double bpm = std::round(600000. * count / sum) / 10.;
        engine.setPlaybackTempo(bpm);
        markProjectDirty();
        status = L"TAP · tempo réglé sur " + number(int(std::lround(bpm))) + L" BPM.";
    }

    void restartPattern() {
        if (!allowTransport())
            return;
        const auto snapshot = engine.snapshot();
        if (snapshot.songPlaying) {
            engine.playSong();
            status = L"Song relancé depuis le début.";
            return;
        }
        engine.selectSequence(snapshot.sequence);
        engine.setPlaying(true);
        status = L"Pattern relancé depuis la première mesure.";
    }

    void dispatchMidiCommand(int target, bool pressed) {
        using T = lab::MidiCommandTarget;
        switch (static_cast<T>(target)) {
            case T::PlayPause:
                if (pressed)
                    dispatch({lab::SurfaceAction::PlayPause});
                break;
            case T::Stop:
                if (pressed)
                    dispatch({lab::SurfaceAction::Stop});
                break;
            case T::Shift:
                dispatch({lab::SurfaceAction::Shift, 0, 0, 0, pressed});
                break;
            case T::Enter:
                if (pressed)
                    dispatch({lab::SurfaceAction::CenterPush});
                break;
            case T::Up:
                if (pressed)
                    dispatch({lab::SurfaceAction::CenterUp});
                break;
            case T::Down:
                if (pressed)
                    dispatch({lab::SurfaceAction::CenterDown});
                break;
            case T::Left:
                if (pressed)
                    dispatch({lab::SurfaceAction::CenterLeft});
                break;
            case T::Right:
                if (pressed)
                    dispatch({lab::SurfaceAction::CenterRight});
                break;
            case T::ScreenA:
                if (pressed)
                    dispatch({lab::SurfaceAction::PagePrevious});
                break;
            case T::ScreenB:
                if (pressed)
                    dispatch({lab::SurfaceAction::PageNext});
                break;
            case T::Back:
                if (pressed)
                    dispatch({lab::SurfaceAction::Back});
                break;
            case T::Soft1:
            case T::Soft2:
            case T::Soft3:
            case T::Soft4:
            case T::Soft5:
            case T::Soft6:
            case T::Soft7:
            case T::Soft8:
                if (pressed) {
                    const int soft = target - int(T::Soft1);
                    activateSurfaceSoft(soft / 4, soft % 4, 0);
                }
                break;
            case T::Soft9:
            case T::Soft10:
            case T::Soft11:
            case T::Soft12:
            case T::Soft13:
            case T::Soft14:
            case T::Soft15:
            case T::Soft16:
                if (pressed) {
                    const int soft = target - int(T::Soft9);
                    activateSurfaceSoft(soft / 4, soft % 4, 1);
                }
                break;
            case T::GroupA:
            case T::GroupB:
            case T::GroupC:
            case T::GroupD:
            case T::GroupE:
            case T::GroupF:
            case T::GroupG:
            case T::GroupH:
                if (pressed)
                    selectGroupBlock(target - int(T::GroupA));
                break;
            case T::PadMode:
                if (pressed)
                    openPadWorkspace();
                break;
            case T::Keyboard:
                if (pressed)
                    enterKeyboardMode();
                break;
            case T::Chords:
                if (pressed)
                    showSurfaceChords(surface.focusedDisplay);
                break;
            case T::Step:
                if (pressed)
                    enterStepMode();
                break;
            case T::Pattern:
                if (pressed) {
                    if (surface.shift)
                        showSurfaceLoopPoints();
                    else
                        showSurfaceNextSequence(surface.focusedDisplay);
                }
                break;
            case T::Events:
                if (pressed) {
                    if (surface.shift)
                        showSurfaceListEdit();
                    else
                        showSurfaceEvents(surface.focusedDisplay);
                }
                break;
            case T::Duplicate:
                if (pressed) {
                    if (surface.shift)
                        toggleEditOperations();
                    else
                        toggleDuplicate();
                }
                break;
            case T::Select:
                selectLatch = pressed;
                if (pressed) {
                    soloLatch = muteLatch = false;
                    selectTrack(selected);
                    status = L"MIDI — Select maintenu ; frappe un pad pour choisir la piste Step.";
                }
                break;
            case T::Solo:
                if (pressed) {
                    soloLatch = !soloLatch;
                    muteLatch = selectLatch = false;
                    status = soloLatch ? L"MIDI — Solo actif ; frappe un pad pour isoler une piste."
                                       : L"MIDI — Solo relâché.";
                }
                break;
            case T::Mute:
                if (surface.shift) {
                    if (pressed)
                        showSurfacePadMute();
                } else if (pressed) {
                    muteLatch = !muteLatch;
                    soloLatch = selectLatch = false;
                    status = muteLatch ? L"MIDI — Mute actif ; frappe un pad pour couper une piste."
                                       : L"MIDI — Mute relâché.";
                }
                break;
            case T::Perform:
                if (pressed)
                    showSurfaceInserts(surface.focusedDisplay);
                break;
            case T::Notes:
                if (pressed) {
                    padMode = 1;
                    showSurfacePadPerform(surface.focusedDisplay);
                }
                break;
            case T::Channel:
                if (pressed)
                    showSurfaceMidiControl(surface.focusedDisplay);
                break;
            case T::Plugin:
                if (pressed)
                    showSurfacePrograms(surface.focusedDisplay);
                break;
            case T::Ideas:
                if (pressed)
                    showSurfaceSong(surface.focusedDisplay);
                break;
            case T::Mixer:
                if (pressed) {
                    if (surface.shift)
                        showSurfacePadMixer(0);
                    else
                        showSurfaceMixer(0);
                }
                break;
            case T::Browser:
                if (pressed)
                    showSurfaceBrowser(surface.focusedDisplay);
                break;
            case T::Sampling:
                if (pressed)
                    openSampleEditor();
                break;
            case T::FileSave:
                if (pressed) {
                    if (surface.shift)
                        project(true);
                    else
                        fileMenu();
                }
                break;
            case T::Settings:
                if (pressed)
                    openSettings();
                break;
            case T::Follow:
                if (pressed) {
                    if (padMode == 3 && !surface.shift)
                        toggleStepFollow();
                    else
                        cycleRecordQuantize();
                }
                break;
            case T::Record:
                if (pressed) {
                    if (surface.shift)
                        showSurfaceMetronome();
                    else
                        toggleRecord();
                }
                break;
            case T::Pitch:
                if (pressed)
                    showSurfaceProgram(surface.focusedDisplay, surface.shift);
                break;
            case T::Tempo:
                if (pressed)
                    showSurfaceTempo(surface.focusedDisplay);
                break;
            case T::NoteRepeat:
                if (pressed)
                    openNoteRepeat();
                break;
            case T::Erase:
                if (pressed)
                    dispatch({lab::SurfaceAction::Erase});
                break;
            case T::Copy:
                if (pressed)
                    dispatch({lab::SurfaceAction::Copy});
                break;
            case T::Paste:
                if (pressed)
                    dispatch({lab::SurfaceAction::Paste});
                break;
            case T::Slide:
                break; // The continuous MIDI value is routed by receiveRibbonMidi.
            case T::FixedVelocity:
                if (pressed)
                    openFixedVelocity();
                break;
            case T::Scene:
                if (pressed) {
                    if (surface.shift)
                        showSurfaceRouting();
                    else
                        showSurfaceSong(surface.focusedDisplay);
                }
                break;
            case T::Variation:
                if (pressed)
                    showVariation();
                break;
            case T::Swing:
                if (pressed)
                    openPerformancePage(lab::DisplayModule::Swing);
                break;
            case T::Restart:
                if (pressed)
                    restartPattern();
                break;
            case T::Tap:
                if (pressed) {
                    if (surface.shift)
                        showSurfaceMetronome();
                    else
                        tapTempo();
                }
                break;
            case T::Mod:
                if (pressed)
                    showSurfaceEnvelopes();
                break;
            case T::Volume:
                if (pressed)
                    openVolume(surface.shift);
                break;
            case T::Lock:
                if (pressed)
                    captureRibbonScene(surface.shift ? 1 : 0);
                break;
            case T::Auto:
                if (pressed)
                    handleAutomationCommand(surface.shift);
                break;
            case T::Macro:
                if (pressed)
                    showMacros(surface.focusedDisplay);
                break;
            default:
                break;
        }
    }
    void dispatchLearnedButton(int target, lab::MidiCommandBinding& binding, int value, bool noteOff) {
        const auto mode = binding.buttonMode;
        bool pressed = false;
        if (!(noteOff && mode == lab::MidiButtonMode::Toggle) &&
            lab::midiCommandTransition(mode, binding.lastValue, value, pressed)) {
            if (mode == lab::MidiButtonMode::Toggle) {
                if (target == int(lab::MidiCommandTarget::Shift))
                    pressed = !surface.shift;
                else if (target == int(lab::MidiCommandTarget::Select))
                    pressed = !selectLatch;
                else
                    pressed = true;
            }
            dispatchMidiCommand(target, pressed);
        }
        binding.lastValue = value;
    }
    void dispatchMidiKnob(int target, lab::MidiCcBinding& binding, int data) {
        const int bank = target / 8, logical = target % 8, display = logical / 4, knob = logical % 4;
        if (useCustomQLinks(display))
            qLinkBank = bank;
        else if (surface.displays[display].module == lab::DisplayModule::Mixer && mixerBank != bank)
            showSurfaceMixer(bank);
        else if (surface.displays[display].module == lab::DisplayModule::PadMixer && padMixerBank != bank)
            showSurfacePadMixer(bank);
        if (const int delta = lab::midiDisplayKnobDelta(binding, data)) {
            dispatch({lab::SurfaceAction::QLinkTurn, knob, delta, display});
        }
    }
    void midiData(unsigned packed, int portIndex = -1) {
        const int midiStatus = packed & 255, type = midiStatus & 0xf0, channel = midiStatus & 15,
                  data1 = (packed >> 8) & 127, data2 = (packed >> 16) & 127;
        const MidiRole role = portIndex >= 0 && portIndex < int(midiPorts.size()) ? midiPorts[portIndex].role
                                                                                  : MidiRole::Surface;
        if (role == MidiRole::Extension) {
            lpdLastPacked = packed & 0xffffff;
            ++lpdMessageCount;
            midiExtensionData(type, channel, data1, data2);
            return;
        }
        if (role == MidiRole::Surface) {
            midiLastPacked = packed & 0xffffff;
            ++midiMessageCount;
        }
        const unsigned sourceKey =
            (unsigned(portIndex + 1) << 11) | (unsigned(channel) << 7) | unsigned(data1);
        if (type == 0x80 || (type == 0x90 && data2 == 0)) {
            const auto held = midiMelody.find(sourceKey);
            if (held != midiMelody.end()) {
                endLiveMelody(held->second);
                midiMelody.erase(held);
                return;
            }
        }
        if (role == MidiRole::Keyboard) {
            midiKeyboardData(type, data1, data2, sourceKey);
            return;
        }
        if (receiveRibbonMidi(type, channel, data1, data2))
            return;
        if (midiLearnCommand >= 0 && midiLearnCommand < lab::MidiCommandCount) {
            const bool note = type == 0x90 && data2 > 0, cc = type == 0xb0;
            if (note || cc) {
                if (midiLearnCommand == int(lab::MidiCommandTarget::Turn) && !cc) {
                    status = L"MIDI Learn rotation : utilise un encodeur envoyant un CC.";
                    return;
                }
                auto& binding = midiCommands[midiLearnCommand];
                binding.kind = cc ? lab::MidiMessageKind::ControlChange : lab::MidiMessageKind::Note;
                binding.channel = channel;
                binding.number = data1;
                binding.lastValue = -1;
                binding.buttonMode =
                    lab::midiDefaultButtonMode(static_cast<lab::MidiCommandTarget>(midiLearnCommand));
                if (midiLearnCommand == int(lab::MidiCommandTarget::Turn))
                    binding.mode = lab::MidiCcMode::Absolute;
                const int learned = midiLearnCommand;
                midiLearnCommand = -1;
                const bool saved = saveMidiProfile();
                status = L"MIDI Learn : commande " + number(learned + 1) + L" assignée à " +
                         (cc ? L"CC " : L"note ") + number(data1) +
                         (saved ? L" · profil sauvegardé." : L" · sauvegarde impossible.");
                return;
            }
        }
        if (type == 0x90 && data2 > 0 && midiLearnPad >= 0 && midiLearnPad < int(midiPads.size())) {
            const int learned = midiLearnPad;
            lab::learnMidiPad(midiPads, learned, channel, data1);
            midiLearnPad = -1;
            const bool saved = saveMidiProfile();
            const std::wstring padLabel = std::wstring(1, wchar_t(L'A' + learned / lab::SurfacePads)) +
                                          number(learned % lab::SurfacePads + 1);
            status = L"MIDI Learn : note " + number(data1) + L" canal " + number(channel + 1) +
                     L" assignée au pad " + padLabel +
                     (saved ? L" · profil sauvegardé." : L" · sauvegarde impossible.");
            return;
        }
        if (type == 0xb0 && midiLearnTarget >= 0 && midiLearnTarget < int(midiQlinks.size())) {
            auto& binding = midiQlinks[midiLearnTarget];
            binding = {channel, data1, binding.mode};
            const bool saved = saveMidiProfile();
            status =
                L"MIDI Learn : CC " + number(data1) + L" canal " + number(channel + 1) + L" assigné à P" +
                number(midiLearnTarget + 1) +
                (saved ? L" · profil Maschine+ sauvegardé." : L" · impossible de sauvegarder le profil.");
            midiLearnTarget = -1;
            return;
        }
        if (type == 0x90 || type == 0x80) {
            const bool pressed = type == 0x90 && data2 > 0;
            const auto snapshot = engine.snapshot();
            const int activeBank = snapshot.group;
            const int activePad = lab::midiPadInBank(midiPads, activeBank, channel, data1);
            const bool commandNoteMatched =
                activePad < 0 &&
                std::any_of(midiCommands.begin(), midiCommands.end(), [&](const auto& binding) {
                    return binding.kind == lab::MidiMessageKind::Note && binding.channel == channel &&
                           binding.number == data1;
                });
            bool matched = commandNoteMatched;
            const auto& sequence = snapshot.sequences[snapshot.sequence];
            if (!commandNoteMatched && tab != 1 && (padMode == 1 || padMode == 2) &&
                sequence.mode != lab::PerformanceMode::Drum) {
                const bool chordBank = padMode == 2 && sequence.chords.bank != lab::ChordBank::Free;
                const bool usePadMapping = chordBank || snapshot.programs[snapshot.program].keyZones;
                const int local = usePadMapping ? melodicMidiPad(channel, data1) : -1;
                if (pressed && (!chordBank || local >= 0)) {
                    const int note = local >= 0 ? engine.performanceNote(local) : data1;
                    const auto notes = padMode == 2 ? lab::chordForPad(sequence, local, note)
                                                    : lab::MelodyNotes{note, -1, -1, -1};
                    startPadMelody(midiMelody[sourceKey], snapshot, notes, data2);
                    if (local >= 0) {
                        stepTrack = local;
                        flashed[local] = GetTickCount64() + 180;
                    }
                }
                matched = true;
            } else if (activePad >= 0) {
                dispatch({lab::SurfaceAction::PadPress, activePad % lab::SurfacePads, data2, 0, pressed});
                matched = true;
            } else if (!commandNoteMatched && pressed && tab != 1 && padMode == 0 && !snapshot.songPlaying &&
                       duplicateSourceSequence < 0) {
                const int inferred = lab::inferMidiPadBank(midiPads, channel, data1);
                if (inferred >= 0) {
                    const int bank = inferred / lab::SurfacePads;
                    if (snapshot.queuedGroup != bank)
                        selectGroupBlock(bank);
                    if (!snapshot.playing)
                        dispatch({lab::SurfaceAction::PadPress, inferred % lab::SurfacePads, data2, 0, true});
                    matched = true;
                }
            }
            const int fallback = data1 - 36;
            if (!matched && fallback >= 0 && fallback < lab::SurfacePads &&
                midiPads[activeBank * lab::SurfacePads + fallback].note < 0)
                dispatch({lab::SurfaceAction::PadPress, fallback, data2, 0, pressed});
            if (!commandNoteMatched)
                return;
        }
        if (type == 0x90 || type == 0x80)
            for (int target = 0; target < lab::MidiCommandCount; ++target) {
                auto& binding = midiCommands[target];
                if (binding.kind != lab::MidiMessageKind::Note || binding.channel != channel ||
                    binding.number != data1)
                    continue;
                dispatchLearnedButton(target, binding, type == 0x90 ? data2 : 0, type == 0x80 || data2 == 0);
                return;
            }
        if (type == 0xb0) {
            auto& turn = midiCommands[int(lab::MidiCommandTarget::Turn)];
            const bool turnMatched = turn.kind == lab::MidiMessageKind::ControlChange &&
                                     turn.channel == channel && turn.number == data1;
            if (turnMatched) {
                const int delta = lab::midiEncoderDelta(turn.mode, turn.lastValue, data2);
                turn.lastValue = data2;
                if (delta)
                    dispatch({lab::SurfaceAction::CenterTurn, 0, delta});
            } else
                for (int target = 0; target < lab::MidiCommandCount; ++target) {
                    if (target == int(lab::MidiCommandTarget::Turn))
                        continue;
                    auto& binding = midiCommands[target];
                    if (binding.kind != lab::MidiMessageKind::ControlChange || binding.channel != channel ||
                        binding.number != data1)
                        continue;
                    dispatchLearnedButton(target, binding, data2, false);
                    return;
                }
            // Do not let a learned Q-Link or a stale directional binding execute
            // a second action from the same physical encoder tick.
            if (turnMatched)
                return;
        }
        if (type != 0xb0)
            return;
        for (int target = 0; target < int(midiQlinks.size()); ++target) {
            auto& binding = midiQlinks[target];
            if (binding.channel != channel || binding.cc != data1)
                continue;
            dispatchMidiKnob(target, binding, data2);
            return;
        }
        if (channel != 0 || portIndex < 0 || portIndex >= int(midiPorts.size()) ||
            lowerMidiName(midiPorts[portIndex].name).find(L"maschine") == std::wstring::npos)
            return;
        const int knob = lab::maschineTemplateKnob(data1);
        if (knob >= 0 && midiQlinks[knob].cc < 0)
            dispatchMidiKnob(knob, midiQlinks[knob], data2);
        const int soft = lab::maschineTemplateSoftButton(data1);
        if (soft < 0)
            return;
        using Command = lab::MidiCommandTarget;
        const int target = soft < 8 ? int(Command::Soft1) + soft : int(Command::Soft9) + soft - 8;
        if (midiCommands[target].kind != lab::MidiMessageKind::None)
            return;
        if (lab::midiToggleButtonPress(defaultMaschineSoft[soft], data2))
            dispatchMidiCommand(target, true);
        defaultMaschineSoft[soft] = data2;
    }
    static constexpr UINT MidiDisableAll = 500, MidiFirstDevice = 501;
    HMENU createMidiInputMenu() const {
        HMENU menu = CreatePopupMenu();
        if (!menu)
            return nullptr;
        for (UINT id = 0, count = midiInput.count(); id < count; ++id) {
            const auto name = midiDeviceName(id);
            if (name.empty())
                continue;
            const bool connected = std::any_of(midiPorts.begin(), midiPorts.end(), [id](const auto& port) {
                return port.handle && port.deviceId == int(id);
            });
            const auto label = name + L" · " + midiRoleLabel(midiRoleFor(name));
            AppendMenuW(menu, MF_STRING | (connected ? MF_CHECKED : 0), MidiFirstDevice + id, label.c_str());
        }
        if (GetMenuItemCount(menu) == 0)
            AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, L"Aucune entrée MIDI détectée");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING | (anyMidiInput() ? 0 : MF_GRAYED), MidiDisableAll,
                    L"Désactiver toutes les entrées");
        return menu;
    }
    bool applyMidiInputChoice(UINT choice) {
        if (choice == MidiDisableAll) {
            closeMidi();
            preferredMidiDevice.clear();
            saveMidiDevicePreference();
            status = L"MIDI désactivé.";
            return true;
        }
        if (choice < MidiFirstDevice)
            return false;
        const UINT id = choice - MidiFirstDevice;
        const auto role = midiRoleFor(midiDeviceName(id));
        return openMidiDevice(id, role, role == MidiRole::Surface);
    }
    void midiWindowData(HMIDIIN handle, unsigned packed) {
        const auto port = std::find_if(midiPorts.begin(), midiPorts.end(), [handle](const auto& input) {
            return input.handle && input.handle == handle;
        });
        if (port != midiPorts.end())
            midiData(packed, port->index);
    }
    void midiMenu() {
        if (host) {
            status = L"Entrée MIDI fournie par la piste VST3 de l’hôte.";
            return;
        }
        HMENU menu = createMidiInputMenu();
        if (!menu)
            return;
        POINT point{};
        GetCursorPos(&point);
        const UINT choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, point.x,
                                           point.y, 0, window, nullptr);
        DestroyMenu(menu);
        if (choice && !applyMidiInputChoice(choice))
            MessageBoxW(window, status.c_str(), L"Entrée MIDI KICK", MB_OK | MB_ICONWARNING);
    }
    void audioMenu() {
        if (host) {
            status = L"Sortie audio fournie par l’hôte VST3.";
            return;
        }
        HMENU menu = CreatePopupMenu();
        AppendMenuW(menu, MF_STRING | (audioId == WAVE_MAPPER ? MF_CHECKED : 0), 600,
                    L"Sortie Windows par défaut");
        for (UINT i = 0; i < waveOutGetNumDevs(); ++i) {
            WAVEOUTCAPSW cap{};
            waveOutGetDevCapsW(i, &cap, sizeof(cap));
            AppendMenuW(menu, MF_STRING | (i == audioId ? MF_CHECKED : 0), 601 + i, cap.szPname);
        }
        POINT p;
        GetCursorPos(&p);
        int choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, p.x, p.y, 0, window, nullptr);
        DestroyMenu(menu);
        if (choice) {
            audioId = choice == 600 ? WAVE_MAPPER : UINT(choice - 601);
            audio.start(audioId);
            status = L"Changement de sortie audio...";
        }
    }
    std::filesystem::path chooseMidiProfile() {
        std::vector<wchar_t> name(32768, 0);
        OPENFILENAMEW dialog{};
        dialog.lStructSize = sizeof(dialog);
        dialog.hwndOwner = window;
        dialog.lpstrFile = name.data();
        dialog.nMaxFile = DWORD(name.size());
        dialog.lpstrFilter = L"Profil MIDI KICK (*.kickmidi)\0*.kickmidi\0Tous les fichiers\0*.*\0\0";
        dialog.lpstrDefExt = L"kickmidi";
        dialog.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST;
        return GetOpenFileNameW(&dialog) ? std::filesystem::path(name.data()) : std::filesystem::path();
    }
    void importMidiProfile() {
        const auto source = chooseMidiProfile();
        if (source.empty())
            return;
        if (!loadMidiProfileFile(source)) {
            MessageBoxW(window, L"Ce fichier n'est pas un profil KICKMIDI valide (versions 1 à 7).",
                        L"Importer le profil MIDI", MB_OK | MB_ICONINFORMATION);
            return;
        }
        const bool saved = saveMidiProfile();
        status = L"Profil MIDI importé : " + source.filename().wstring() +
                 (saved ? L" · conservé pour les prochains lancements."
                        : L" · chargé, mais copie permanente impossible.");
    }
    void loadWallpaper(const std::filesystem::path& path) {
        if (scaledWallpaper) {
            DeleteObject(scaledWallpaper);
            scaledWallpaper = nullptr;
        }
        delete wallpaperImage;
        wallpaperImage = nullptr;
        wallpaperPath.clear();
        if (path.empty())
            return;
        auto* image = new Gdiplus::Image(path.c_str());
        if (image->GetLastStatus() != Gdiplus::Ok) {
            delete image;
            return;
        }
        wallpaperImage = image;
        wallpaperPath = path;
    }
    bool saveAppearance() {
        std::error_code ec;
        std::filesystem::create_directories(appearanceDirectory, ec);
        if (ec)
            return false;
        std::ofstream file(appearanceSettings.u8string(), std::ios::trunc);
        if (!file)
            return false;
        file << "KICKTHEME 1\n";
        file << "background " << int(GetRValue(themeBackground)) << ' ' << int(GetGValue(themeBackground))
             << ' ' << int(GetBValue(themeBackground)) << '\n';
        file << "buttons " << int(GetRValue(themeButtons)) << ' ' << int(GetGValue(themeButtons)) << ' '
             << int(GetBValue(themeButtons)) << '\n';
        file << "pads " << int(GetRValue(themePads)) << ' ' << int(GetGValue(themePads)) << ' '
             << int(GetBValue(themePads)) << '\n';
        file << "wallpaper "
             << std::quoted(wallpaperPath.empty() ? std::string() : wallpaperPath.filename().u8string())
             << '\n';
        return bool(file);
    }
    void loadAppearance() {
        std::ifstream file(appearanceSettings.u8string());
        std::string signature;
        if (!file || !(file >> signature) || signature != "KICKTHEME")
            return;
        int version = 0;
        file >> version;
        std::string key;
        while (file >> key) {
            if (key == "background" || key == "buttons" || key == "pads") {
                int r = 0, g = 0, b = 0;
                if (!(file >> r >> g >> b))
                    break;
                const auto color = RGB(std::clamp(r, 0, 255), std::clamp(g, 0, 255), std::clamp(b, 0, 255));
                if (key == "background")
                    themeBackground = color;
                else if (key == "buttons")
                    themeButtons = color;
                else
                    themePads = color;
            } else if (key == "wallpaper") {
                std::string name;
                file >> std::quoted(name);
                if (!name.empty())
                    loadWallpaper(appearanceDirectory / std::filesystem::u8path(name));
            } else {
                std::string ignored;
                std::getline(file, ignored);
            }
        }
    }
    bool chooseAppearanceColor(COLORREF& color) {
        static COLORREF custom[16] = {};
        CHOOSECOLORW dialog{};
        dialog.lStructSize = sizeof(dialog);
        dialog.hwndOwner = window;
        dialog.rgbResult = color;
        dialog.lpCustColors = custom;
        dialog.Flags = CC_FULLOPEN | CC_RGBINIT;
        if (!ChooseColorW(&dialog))
            return false;
        color = dialog.rgbResult;
        saveAppearance();
        return true;
    }
    void chooseWallpaper() {
        std::vector<wchar_t> name(32768, 0);
        OPENFILENAMEW dialog{};
        dialog.lStructSize = sizeof(dialog);
        dialog.hwndOwner = window;
        dialog.lpstrFile = name.data();
        dialog.nMaxFile = DWORD(name.size());
        dialog.lpstrFilter =
            L"Images (*.png;*.jpg;*.jpeg;*.bmp)\0*.png;*.jpg;*.jpeg;*.bmp\0Toutes les images\0*.*\0\0";
        dialog.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST;
        if (!GetOpenFileNameW(&dialog))
            return;
        const std::filesystem::path source = name.data();
        auto extension = source.extension().wstring();
        std::transform(extension.begin(), extension.end(), extension.begin(),
                       [](wchar_t c) { return wchar_t(std::towlower(c)); });
        if (extension != L".png" && extension != L".jpg" && extension != L".jpeg" && extension != L".bmp") {
            MessageBoxW(window, L"Format non reconnu. Utilise une image PNG, JPG, JPEG ou BMP.",
                        L"Fond d’écran KICK", MB_OK | MB_ICONINFORMATION);
            return;
        }
        std::error_code ec;
        std::filesystem::create_directories(appearanceDirectory, ec);
        const auto destination = appearanceDirectory / (L"wallpaper" + extension);
        bool same = false;
        if (!ec && std::filesystem::exists(destination, ec)) {
            ec.clear();
            same = std::filesystem::equivalent(source, destination, ec);
        }
        ec.clear();
        if (!same)
            std::filesystem::copy_file(source, destination, std::filesystem::copy_options::overwrite_existing,
                                       ec);
        if (ec) {
            MessageBoxW(
                window,
                (L"Impossible de copier l’image dans le dossier portable : " + wide(ec.message())).c_str(),
                L"Fond d’écran KICK", MB_OK | MB_ICONINFORMATION);
            return;
        }
        loadWallpaper(destination);
        saveAppearance();
        status = L"Fond d’écran portable chargé : " + destination.filename().wstring();
    }
    void appearanceMenu() {
        HMENU menu = CreatePopupMenu();
        AppendMenuW(menu, MF_STRING, 920, L"Choisir une image de fond...");
        AppendMenuW(menu, MF_STRING | (wallpaperImage ? 0 : MF_GRAYED), 921, L"Retirer l’image de fond");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, 922, L"Couleur du fond...");
        AppendMenuW(menu, MF_STRING, 923, L"Couleur des boutons...");
        AppendMenuW(menu, MF_STRING, 924, L"Couleur des pads au repos...");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, 925, L"Réinitialiser l’apparence");
        AppendMenuW(menu, MF_STRING, 926, L"Ouvrir le dossier appearance");
        POINT p;
        GetCursorPos(&p);
        const int choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, p.x, p.y, 0, window, nullptr);
        DestroyMenu(menu);
        if (choice == 920)
            chooseWallpaper();
        else if (choice == 921) {
            loadWallpaper({});
            saveAppearance();
            status = L"Image de fond retirée.";
        } else if (choice == 922)
            chooseAppearanceColor(themeBackground);
        else if (choice == 923)
            chooseAppearanceColor(themeButtons);
        else if (choice == 924)
            chooseAppearanceColor(themePads);
        else if (choice == 925) {
            themeBackground = bg;
            themeButtons = RGB(28, 34, 45);
            themePads = RGB(132, 161, 250);
            loadWallpaper({});
            saveAppearance();
            status = L"Apparence KICK réinitialisée.";
        } else if (choice == 926)
            ShellExecuteW(window, L"open", appearanceDirectory.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        if (choice)
            InvalidateRect(window, nullptr, FALSE);
    }
    void settingsMenu() {
        HMENU menu = CreatePopupMenu();
        if (host) {
            AppendMenuW(menu, MF_STRING | (hostTransport() ? MF_CHECKED : 0), 928,
                        L"Suivre le transport hôte");
            AppendMenuW(menu, MF_STRING, 906, L"Apparence et fond d’écran...");
            AppendMenuW(menu, MF_STRING, 912, L"Ouvrir le dossier samples");
        } else {
            AppendMenuW(menu, MF_STRING, 900, L"Sortie audio Windows...");
            AppendMenuW(menu, MF_STRING, 901, L"Entrées MIDI / contrôleurs...");
            AppendMenuW(menu, MF_STRING, 907, L"Sortie MIDI...");
            AppendMenuW(menu, MF_STRING, 906, L"Apparence et fond d’écran...");
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(menu, MF_STRING, 902, L"Sauvegarder les profils MIDI maintenant");
            AppendMenuW(menu, MF_STRING, 903, L"Ouvrir le dossier portable des profils MIDI");
            AppendMenuW(menu, MF_STRING, 904, L"Importer un ancien profil MIDI...");
            AppendMenuW(menu, MF_STRING, 913, L"Récupérer les profils MIDI...");
            AppendMenuW(menu, MF_STRING, 905, L"Ouvrir la sauvegarde AppData");
        }
        POINT point;
        GetCursorPos(&point);
        const int choice =
            TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, point.x, point.y, 0, window, nullptr);
        DestroyMenu(menu);
        if (choice == 928) {
            host->setFollowHost(!hostTransport());
            status = hostTransport() ? L"VST3 · le transport suit l’hôte." : L"VST3 · transport KICK manuel.";
        } else if (choice == 912)
            ShellExecuteW(window, L"open", library.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        else if (choice == 900)
            audioMenu();
        else if (choice == 901)
            midiMenu();
        else if (choice == 907)
            midiOutputMenu();
        else if (choice == 906)
            appearanceMenu();
        else if (choice == 902) {
            const bool maschineSaved = saveMidiProfile(), lpdSaved = saveLpdProfile();
            status = maschineSaved && lpdSaved
                         ? L"Profils Maschine+ et LPD8 sauvegardés dans le dossier portable."
                         : L"Échec de sauvegarde d'un profil MIDI.";
        } else if (choice == 903)
            ShellExecuteW(window, L"open", portableMidiProfile.parent_path().c_str(), nullptr, nullptr,
                          SW_SHOWNORMAL);
        else if (choice == 904)
            importMidiProfile();
        else if (choice == 913)
            recoverMidiProfiles();
        else if (choice == 905)
            ShellExecuteW(window, L"open", midiProfile.parent_path().c_str(), nullptr, nullptr,
                          SW_SHOWNORMAL);
    }
    std::wstring choose(bool save, bool project, const std::filesystem::path& initial = {},
                        const std::wstring& suggested = {}) {
        std::vector<wchar_t> name(32768, 0);
        if (!suggested.empty())
            std::copy_n(suggested.c_str(), std::min(suggested.size(), name.size() - 1), name.data());
        auto initialText = initial.wstring();
        OPENFILENAMEW dialog{};
        dialog.lStructSize = sizeof(dialog);
        dialog.hwndOwner = window;
        dialog.lpstrFile = name.data();
        dialog.nMaxFile = DWORD(name.size());
        dialog.lpstrFilter = project ? (save ? L"Projet KICK Lab (*.kicklab)\0*.kicklab\0\0"
                                             : L"Projets KICK (*.kicklab;*.kickPrj)\0*.kicklab;*.kickPrj\0\0")
                                     : L"Audio WAV (*.wav)\0*.wav\0\0";
        dialog.lpstrDefExt = project ? L"kicklab" : L"wav";
        dialog.lpstrInitialDir = initialText.empty() ? nullptr : initialText.c_str();
        dialog.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST |
                       (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
        if (save ? GetSaveFileNameW(&dialog) : GetOpenFileNameW(&dialog))
            return name.data();
        return {};
    }
    std::filesystem::path chooseKit(bool save, const std::wstring& suggested = {}) {
        std::vector<wchar_t> name(32768, 0);
        if (!suggested.empty())
            std::copy_n(suggested.c_str(), std::min(suggested.size(), name.size() - 1), name.data());
        const auto initial = (kitLibrary / L"User").wstring();
        OPENFILENAMEW dialog{};
        dialog.lStructSize = sizeof(dialog);
        dialog.hwndOwner = window;
        dialog.lpstrFile = name.data();
        dialog.nMaxFile = DWORD(name.size());
        dialog.lpstrFilter = L"Kit de pads KICK (*.kickkit)\0*.kickkit\0\0";
        dialog.lpstrDefExt = L"kickkit";
        dialog.lpstrInitialDir = initial.c_str();
        dialog.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST |
                       (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
        return (save ? GetSaveFileNameW(&dialog) : GetOpenFileNameW(&dialog))
                   ? std::filesystem::path(name.data())
                   : std::filesystem::path();
    }
    void load(const std::wstring& path) {
        if (path.empty())
            return;
        std::string error;
        if (engine.load(selected, utf8(path), error)) {
            markProjectDirty();
            status = L"WAV chargé sur le pad " + padName(selected) + L". Conversion à 48 kHz si nécessaire.";
            play(selected);
        } else
            MessageBoxW(window, wide(error).c_str(), L"Chargement WAV", MB_OK | MB_ICONINFORMATION);
    }
    void sampleMenu() {
        HMENU menu = CreatePopupMenu();
        AppendMenuW(menu, MF_STRING, 700, L"Factory Sample Library");
        AppendMenuW(menu, MF_STRING, 701, L"Importer depuis l'ordinateur");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, 702, L"Ouvrir le dossier de la bibliothèque");
        POINT p;
        GetCursorPos(&p);
        int choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, p.x, p.y, 0, window, nullptr);
        DestroyMenu(menu);
        if (choice == 700)
            load(choose(false, false, library));
        else if (choice == 701)
            load(choose(false, false));
        else if (choice == 702)
            ShellExecuteW(window, L"open", library.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }

    void updateProjectTitle() {
        if (!window)
            return;
        const auto name = !currentProject.empty()    ? currentProject.filename().wstring()
                          : !importedProject.empty() ? importedProject.filename().wstring()
                                                     : L"Nouveau projet";
        SetWindowTextW(window,
                       (L"KICK Lab " KICKLAB_VERSION L" — " + name + (projectDirty ? L" *" : L"")).c_str());
    }
    void markProjectDirty() {
        if (!projectDirty) {
            projectDirty = true;
            updateProjectTitle();
        }
        if (host)
            host->projectEdited(false);
    }
    bool writeProjectFile(const std::filesystem::path& destination) {
        std::string error;
        const auto temporary = lab::midi_files::sidecar(destination, L".writing");
        const bool saved = engine.save(temporary.u8string(), error);
        if (saved && MoveFileExW(temporary.c_str(), destination.c_str(),
                                 MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            return true;
        if (saved)
            error = "Impossible de remplacer le fichier du projet.";
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        MessageBoxW(window, wide(error).c_str(), L"Enregistrer le projet KICK", MB_OK | MB_ICONINFORMATION);
        return false;
    }
    bool saveProjectAs() {
        const auto suggested = !currentProject.empty()    ? currentProject.filename().wstring()
                               : !importedProject.empty() ? importedProject.stem().wstring() + L".kicklab"
                                                          : L"Nouveau-projet.kicklab";
        const auto folder =
            currentProject.empty() ? importedProject.parent_path() : currentProject.parent_path();
        const auto p = choose(true, true, folder, suggested);
        if (p.empty())
            return false;
        if (!importedProject.empty() &&
            _wcsicmp(std::filesystem::path(p).extension().c_str(), L".kicklab") != 0) {
            MessageBoxW(window,
                        L"Choisis un nom qui se termine par .kicklab pour enregistrer le projet importé.",
                        L"Enregistrer le projet KICK", MB_OK | MB_ICONINFORMATION);
            return false;
        }
        if (!writeProjectFile(p))
            return false;
        currentProject = p;
        importedProject.clear();
        projectDirty = false;
        updateProjectTitle();
        status = L"Projet enregistré : " + currentProject.filename().wstring();
        return true;
    }
    bool saveProject(bool forceAs = false) {
        if (forceAs || currentProject.empty())
            return saveProjectAs();
        if (!writeProjectFile(currentProject))
            return false;
        projectDirty = false;
        updateProjectTitle();
        status = L"Projet enregistré : " + currentProject.filename().wstring();
        return true;
    }
    bool confirmDiscard() {
        if (!projectDirty)
            return true;
        const int answer = MessageBoxW(
            window,
            L"Le projet contient des modifications non enregistrées.\n\nOui : enregistrer avant de continuer\nNon : abandonner les modifications\nAnnuler : rester dans le projet",
            L"Projet KICK modifié", MB_YESNOCANCEL | MB_ICONWARNING);
        if (answer == IDCANCEL)
            return false;
        if (answer == IDYES)
            return saveProject(false);
        return true;
    }
    void resetProjectUi() {
        stopBrowserPreview();
        for (auto& browser : browsers)
            browser.previewError.clear();
        waveInput.stop(window);
        waveInput.clear();
        engine.clearLoopCapture();
        looperBars = 1;
        looperReverse = false;
        surface = lab::SurfaceState{};
        selected = tab = padGroup = stepTrack = eventStep = listEditRow = mixerBank = mixerParameter =
            padMixerBank = padMixerParameter = 0;
        colorSelection = 3;
        colorAllPads = false;
        duplicateSourceSequence = -1;
        padMode = 0;
        engine.setRecordArmed(false);
        selectLatch = soloLatch = muteLatch = recordArmed = automationWrite = sequencerView = stepFollow =
            false;
        songChoice = songSelected = programSelected = 0;
        songRepeats = 1;
        editSourcePad = 0;
        editDestinationPad = 1;
        editPadRole = 0;
        eraseSequence = eraseTrack = eraseStartStep = 0;
        eraseEndStep = 15;
        copiedBarSequence = copiedBar = copiedPattern = copiedKitProgram = -1;
        selectedInsert = editorInsertPage = editorDrag = 0;
        surfaceDragDisplay = surfaceDragKnob = -1;
        surfaceDragStartY = surfaceDragLastStep = 0;
        midiLearnTarget = midiLearnPad = midiLearnCommand = lpdLearnPad = lpdLearnKnob = lpdLearnPage = -1;
        lastEffectPad = lastEffectSlot = lastEffectParameter = -1;
        ribbonLearn = ribbonDrag = false;
        editBlock = -1;
        editMeasure = 0;
        hasBrowserReturn = false;
        editClipboard.reset();
        editUndo.reset();
        editClipboardName.clear();
        padTargetSelected = false;
        stepEditScope = lab::EditScope::Track;
        fixedVelocity = 0;
        macroDrag = -1;
        selectedMacro = 0;
        qLinkBank = selectedQLink = 0;
        clearManualChop();
        midiMelody.clear();
        computerMelody = {};
        mouseMelody = {};
        flashed.fill(0);
        mouseX = mouseY = -1;
        paintSnapshotDirty = true;
    }
    void newProject() {
        if (!confirmDiscard())
            return;
        audio.stop();
        engine.stop();
        drainMidiOutput();
        engine.resetProject();
        resetProjectUi();
        currentProject.clear();
        importedProject.clear();
        projectDirty = false;
        audio.start(audioId);
        if (host)
            host->projectEdited(true);
        updateProjectTitle();
        status = L"Nouveau projet vide — la bibliothèque samples et le profil MIDI sont conservés.";
    }
    bool openProjectPath(const std::filesystem::path& path, std::vector<std::string>& warnings,
                         std::string& error) {
        const bool original = _wcsicmp(path.extension().c_str(), L".kickprj") == 0;
        const auto source = path.u8string();
        if (original) {
            if (!engine.importKickProject(source, error, warnings, library.u8string()))
                return false;
        } else if (!engine.open(source, error, library.u8string()))
            return false;
        resetProjectUi();
        importedProject = original ? path : std::filesystem::path{};
        currentProject = original ? std::filesystem::path{} : path;
        projectDirty = original;
        const auto snapshot = engine.snapshot();
        padGroup = snapshot.group;
        programSelected = snapshot.program;
        const auto& sequence = snapshot.sequences[snapshot.sequence];
        padMode = sequence.mode == lab::PerformanceMode::Drum    ? 0
                  : sequence.chords.bank == lab::ChordBank::Free ? 1
                                                                 : 2;
        selectTrack(snapshot.selectedTrack);
        updateProjectTitle();
        if (host)
            host->projectEdited(true);
        status = original ? L"Projet KICK importé · FILE → Enregistrer pour créer un .kicklab."
                          : L"Projet chargé : " + currentProject.filename().wstring() +
                                L" · presse STEP ou KICK pour reprendre l’édition.";
        return true;
    }
    void openProject() {
        if (!confirmDiscard())
            return;
        const auto folder =
            currentProject.empty() ? importedProject.parent_path() : currentProject.parent_path();
        const auto path = choose(false, true, folder);
        if (path.empty())
            return;
        std::string error;
        std::vector<std::string> warnings;
        if (!openProjectPath(path, warnings, error)) {
            MessageBoxW(window, wide(error).c_str(), L"Ouvrir le projet KICK", MB_OK | MB_ICONINFORMATION);
            return;
        }
        if (!warnings.empty()) {
            std::wstring message = L"Projet ouvert. Points à vérifier après l’import :";
            for (const auto& warning : warnings)
                message += L"\n\n• " + wide(warning);
            MessageBoxW(window, message.c_str(), L"Import .kickPrj", MB_OK | MB_ICONINFORMATION);
        }
    }
    void clearCurrentPattern() {
        if (MessageBoxW(window, L"Effacer toutes les notes du pattern actuellement sélectionné ?",
                        L"Effacer le pattern", MB_YESNO | MB_ICONWARNING) != IDYES)
            return;
        engine.clearPattern();
        markProjectDirty();
        status = L"Pattern courant effacé. Les autres patterns et les samples sont conservés.";
    }
    void exportCurrentPattern(bool song = false) {
        const auto snapshot = engine.snapshot();
        if (song && !snapshot.songLength) {
            status = L"Ajoute une séquence dans Song Editor avant d'exporter.";
            return;
        }
        const std::wstring suggested =
            song ? L"KICK-Song.wav"
                 : L"KICK-Bloc-" + std::wstring(1, wchar_t(L'A' + snapshot.group)) + L".wav";
        const auto destination = choose(true, false, currentProject.parent_path(), suggested);
        if (destination.empty())
            return;
        status = song ? L"Export WAV de l’arrangement Song…" : L"Export WAV du pattern…";
        InvalidateRect(window, nullptr, FALSE);
        UpdateWindow(window);
        stopBrowserPreview();
        const auto previousCursor = SetCursor(LoadCursor(nullptr, IDC_WAIT));
        audio.stop();
        std::string error;
        const bool exported = song ? engine.exportSongWav(utf8(destination), error)
                                   : engine.exportCurrentPatternWav(utf8(destination), error);
        audio.start(audioId);
        SetCursor(previousCursor);
        if (!exported) {
            MessageBoxW(window, wide(error).c_str(), L"Exporter le pattern en WAV",
                        MB_OK | MB_ICONINFORMATION);
            status = L"Échec de l'export WAV.";
            return;
        }
        status = L"WAV exporté : " + std::filesystem::path(destination).filename().wstring() +
                 L" · stéréo 48 kHz, 24 bits.";
    }
    void saveCurrentKit() {
        if (!prepareLibraryRoot(2))
            return;
        const auto snapshot = workspaceSnapshot();
        const std::wstring suggested = wide(snapshot.programs[snapshot.program].name) + L".kickkit";
        const auto destination = chooseKit(true, suggested);
        if (destination.empty())
            return;
        std::string error;
        if (!engine.saveKit(destination.u8string(), library.u8string(), error, snapshot.sequence)) {
            MessageBoxW(window, wide(error).c_str(), L"Sauvegarder le kit", MB_OK | MB_ICONINFORMATION);
            return;
        }
        status = L"Program sauvegardé comme kit : " + destination.filename().wstring() +
                 L" · aucun pattern ni WAV copié.";
    }
    void loadKit() {
        const auto source = chooseKit(false);
        if (source.empty())
            return;
        std::string error;
        if (!engine.openKit(source.u8string(), library.u8string(), error, workspaceSnapshot().sequence)) {
            MessageBoxW(window, wide(error).c_str(), L"Charger un kit", MB_OK | MB_ICONINFORMATION);
            return;
        }
        markProjectDirty();
        selectPad(selected);
        const auto snapshot = engine.snapshot();
        if (snapshot.programs[snapshot.program].keyZones)
            showSurfaceKeygroups();
        else
            status = L"Kit chargé dans le Program actif : " + source.filename().wstring() +
                     L" · patterns conservés.";
    }
    void project(bool save) {
        if (save)
            saveProject(false);
        else
            openProject();
    }
    void fileMenu() {
        HMENU menu = CreatePopupMenu();
        AppendMenuW(menu, MF_STRING, 909, L"Nouveau projet...");
        AppendMenuW(menu, MF_STRING, 910, L"Ouvrir un projet KICK...");
        AppendMenuW(menu, MF_STRING, 911, L"Enregistrer");
        AppendMenuW(menu, MF_STRING, 913, L"Enregistrer sous...");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, 916, L"Charger un kit dans le Program actif...");
        AppendMenuW(menu, MF_STRING, 917, L"Sauvegarder le Program actif comme kit...");
        AppendMenuW(menu, MF_STRING, 918, L"Ouvrir le dossier des kits");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, 915, L"Exporter le pattern actif en WAV...");
        AppendMenuW(menu, MF_STRING, 919, L"Exporter l’arrangement Song en WAV...");
        AppendMenuW(menu, MF_STRING, 914, L"Effacer le pattern courant...");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, 912, L"Ouvrir la Factory Sample Library");
        POINT p;
        GetCursorPos(&p);
        int choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, p.x, p.y, 0, window, nullptr);
        DestroyMenu(menu);
        if (choice == 909)
            newProject();
        else if (choice == 910)
            openProject();
        else if (choice == 911)
            saveProject(false);
        else if (choice == 913)
            saveProject(true);
        else if (choice == 916)
            loadKit();
        else if (choice == 917)
            saveCurrentKit();
        else if (choice == 918)
            ShellExecuteW(window, L"open", kitLibrary.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        else if (choice == 915)
            exportCurrentPattern();
        else if (choice == 919)
            exportCurrentPattern(true);
        else if (choice == 914)
            clearCurrentPattern();
        else if (choice == 912)
            ShellExecuteW(window, L"open", library.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
    void selectPad(int p) {
        surface.selectPad(p);
        selected = surface.selectedPad;
        stepTrack = selected;
        engine.selectTrack(selected);
        selectPadWorkspaceTarget();
    }
    std::wstring recordQuantizeName() const { return L"1/" + number(recordQuantize); }
    void toggleRecord() {
        recordArmed = !recordArmed;
        engine.setRecordArmed(recordArmed);
        if (!recordArmed)
            engine.finishMelodyRecording();
        status = recordArmed ? L"REC armé · quantification " + recordQuantizeName() +
                                   L" · lance PLAY puis joue les pads."
                             : L"REC désarmé.";
    }
    void cycleRecordQuantize() {
        recordQuantize = recordQuantize == 16 ? 8 : recordQuantize == 8 ? 4 : 16;
        status = L"Grille d'enregistrement : " + recordQuantizeName() + L".";
    }
    int inputVelocity(int velocity) const { return fixedVelocity ? fixedVelocity : velocity; }
    bool melodicPadMode() const { return padMode == 1 || padMode == 2; }
    void syncRepeatMode(bool melodic) {
        const auto snapshot = engine.snapshot();
        if (snapshot.noteRepeat && snapshot.arpeggiator != melodic)
            engine.setNoteRepeat(true, melodic);
    }
    void openNoteRepeat() {
        const auto snapshot = engine.snapshot();
        engine.setNoteRepeat(!snapshot.noteRepeat, melodicPadMode());
        openPerformancePage(lab::DisplayModule::NoteRepeat);
        status = L"NOTE REPEAT / ARP · choisis 1/4, 1/8, 1/16 ou 1/32, puis maintiens un pad ou une touche.";
    }
    void openFixedVelocity() {
        fixedVelocity = fixedVelocity ? 0 : 127;
        openPerformancePage(lab::DisplayModule::FixedVelocity);
    }
    bool endLiveMelody(LiveKeys& held) {
        const bool released = bool(held);
        if (held.repeatPad >= 0)
            engine.setRepeatVoice(std::exchange(held.repeatPad, -1), 0, false);
        if (held.arpGeneration) {
            engine.releaseArpeggioNotes(held.arpeggio, held.arpGeneration);
            held.arpGeneration = 0;
        }
        for (auto& note : held.notes) {
            if (!note)
                continue;
            if (engine.releaseMelody(std::exchange(note, lab::LiveMelodyNote{})))
                markProjectDirty();
        }
        return released;
    }
    void startLiveMelody(LiveKeys& held, int pad, const lab::MelodyNotes& notes, int rootNote, int velocity) {
        endLiveMelody(held);
        held.notes = engine.pressMelodyNotes(pad, notes, rootNote, velocity, recordQuantize, recordArmed);
        if (std::any_of(held.notes.begin(), held.notes.end(),
                        [](const auto& key) { return key.sequence >= 0; }))
            markProjectDirty();
    }
    void startLiveArpeggio(LiveKeys& held, int pad, const lab::MelodyNotes& notes, int velocity) {
        endLiveMelody(held);
        held.arpeggio = notes;
        held.arpGeneration = engine.holdArpeggioNotes(pad, notes, velocity);
        if (recordArmed && engine.recordHit(pad, notes.front(), recordQuantize, velocity))
            markProjectDirty();
    }
    void startPadMelody(LiveKeys& held, const lab::Snapshot& snapshot, const lab::MelodyNotes& notes,
                        int velocity) {
        const auto& sequence = snapshot.sequences[snapshot.sequence];
        if (notes.front() < 0)
            return;
        velocity = inputVelocity(velocity);
        if (snapshot.noteRepeat) {
            syncRepeatMode(true);
            startLiveArpeggio(held, sequence.melodySourceTrack(), notes, velocity);
        } else
            startLiveMelody(held, sequence.melodySourceTrack(), notes, sequence.rootNote, velocity);
    }
    int melodicMidiPad(int channel, int note) const {
        const auto begin = midiPads.begin() + padGroup * lab::SurfacePads, end = begin + lab::SurfacePads;
        const auto mapped =
            std::find_if(begin, end, [&](const auto& pad) { return pad.matches(channel, note); });
        if (mapped != end)
            return int(mapped - begin);
        const int fallback = note - 36;
        return fallback >= 0 && fallback < lab::SurfacePads && begin[fallback].note < 0 ? fallback : -1;
    }
    void play(int p, int velocity = 127, LiveKeys* held = nullptr) {
        p = std::clamp(p, 0, lab::Pads - 1);
        const auto module = surface.displays[surface.focusedDisplay].module;
        auto snapshot = engine.snapshot();
        if (module == lab::DisplayModule::NextSequence) {
            engine.queueSequence(p);
            status = snapshot.playing ? L"Next Sequence en attente : " + number(p + 1)
                                      : L"Séquence sélectionnée : " + number(p + 1);
            flashed[p] = GetTickCount64() + 180;
            return;
        }
        if (module == lab::DisplayModule::Song) {
            songChoice = p;
            status = L"Song : séquence " + number(p + 1) + L" prête à être ajoutée.";
            flashed[p] = GetTickCount64() + 180;
            return;
        }
        const auto& sequence = snapshot.sequences[snapshot.sequence];
        const bool clips = snapshot.programs[snapshot.program].type == lab::ProgramType::Clip;
        if ((!clips || sequence.editMelodyTrack >= 0) && (padMode == 1 || padMode == 2) &&
            sequence.mode != lab::PerformanceMode::Drum) {
            stepTrack = p;
            const auto notes = padMode == 2 ? lab::chordForPad(sequence, p)
                                            : lab::MelodyNotes{engine.performanceNote(p), -1, -1, -1};
            LiveKeys tap;
            startPadMelody(held ? *held : tap, snapshot, notes, velocity);
            if (!held)
                endLiveMelody(tap);
            flashed[p] = GetTickCount64() + 180;
            return;
        }
        velocity = inputVelocity(velocity);
        const auto& program = snapshot.programs[snapshot.program];
        if (program.type == lab::ProgramType::Midi) {
            selectPad(p);
            LiveKeys tap;
            auto& target = held ? *held : tap;
            endLiveMelody(target);
            target.notes = engine.pressMelodyNotes(p, {program.midiFirstNote + p, -1, -1, -1}, 0, velocity,
                                                   recordQuantize, false);
            if (!held)
                endLiveMelody(tap);
            if (recordArmed && engine.recordHit(p, -1, recordQuantize, velocity))
                markProjectDirty();
            flashed[p] = GetTickCount64() + 130;
            return;
        }
        if (!clips && snapshot.noteRepeat) {
            syncRepeatMode(false);
            selectPad(p);
            if (held) {
                endLiveMelody(*held);
                held->repeatPad = p;
                engine.setRepeatVoice(p, 0, true, velocity);
            } else
                engine.triggerVelocity(p, 0, velocity);
            if (recordArmed && engine.recordHit(p, -1, recordQuantize, velocity))
                markProjectDirty();
            flashed[p] = GetTickCount64() + 180;
            return;
        }
        selectPad(p);
        engine.triggerVelocity(selected, 0, velocity);
        if (recordArmed && engine.recordHit(selected, -1, recordQuantize, velocity))
            markProjectDirty();
        flashed[selected] = GetTickCount64() + 130;
    }
    void releasePad(int p) {
        const auto module = surface.displays[surface.focusedDisplay].module;
        if (module == lab::DisplayModule::NextSequence || module == lab::DisplayModule::Song)
            return;
        const auto snapshot = engine.snapshot();
        if (snapshot.arpeggiator)
            return; // The original pitches were released by endLiveMelody.
        if (snapshot.noteRepeat)
            engine.setRepeatVoice(p, 0, false);
        else if (snapshot.sequences[snapshot.sequence].mode != lab::PerformanceMode::Drum)
            engine.releasePerformancePad(p);
        else
            engine.release(p);
    }
    void dispatch(const lab::SurfaceEvent& event, LiveKeys* mouseInput = nullptr) {
        LiveKeys* held = nullptr;
        if (event.action == lab::SurfaceAction::PadPress && event.index >= 0 &&
            event.index < lab::SurfacePads) {
            held = mouseInput ? mouseInput : &computerMelody[event.index];
            if (!event.pressed && endLiveMelody(*held))
                return;
        }
        if (tab == 1 && event.action == lab::SurfaceAction::PadPress && event.index >= 0 &&
            event.index < lab::SurfacePads) {
            if (event.pressed) {
                selectPad(event.index);
                engine.triggerVelocity(event.index, 0, inputVelocity(event.value > 0 ? event.value : 127));
            } else {
                engine.release(event.index);
            }
            return;
        }
        switch (event.action) {
            case lab::SurfaceAction::PadPress: {
                if (event.index >= 0 && event.index < lab::SurfacePads) {
                    const auto module = surface.displays[surface.focusedDisplay].module;
                    if (event.pressed && module == lab::DisplayModule::EditOperations) {
                        selectEditOperationPad(event.index);
                    } else if (event.pressed && module == lab::DisplayModule::Events) {
                        eventStep = event.index;
                        auto& binding = surface.displays[surface.focusedDisplay];
                        binding.slot = eventStep;
                        binding.pad = stepTrack;
                        status = L"Events — step " + number(eventStep + 1) +
                                 L" sélectionné ; P1 vélocité, P2 probabilité, P3 ratchet, P4 longueur.";
                    } else if (event.pressed && module == lab::DisplayModule::ColorEditor) {
                        applySurfaceColor(event.index);
                    } else if (event.pressed && module == lab::DisplayModule::ListEdit) {
                        selectListEditTrack(event.index);
                    } else if (event.pressed && module == lab::DisplayModule::PadMute) {
                        selectPad(event.index);
                        toggleProgramPadMute(event.index);
                    } else if (event.pressed && module == lab::DisplayModule::PadMixer) {
                        selectPad(event.index);
                        status = L"Pad Mixer — pad " + padName(event.index) + L" sélectionné.";
                    } else if (event.pressed && module == lab::DisplayModule::TrackMute) {
                        selectTrack(event.index);
                        if (surface.shift)
                            toggleTrackSolo(event.index);
                        else
                            toggleTrackMute(event.index);
                    } else if (event.pressed && soloLatch) {
                        selectTrack(event.index);
                        toggleTrackSolo(event.index);
                        status = L"Solo piste " + number(event.index + 1) + L" basculé.";
                    } else if (event.pressed && muteLatch) {
                        selectTrack(event.index);
                        toggleTrackMute(event.index);
                        status = L"Mute piste " + number(event.index + 1) + L" basculé.";
                    } else if (padMode == 3) {
                        if (event.pressed && (selectLatch || surface.shift)) {
                            selectTrack(event.index);
                            const auto snapshot = engine.snapshot();
                            if (snapshot.sequences[snapshot.sequence].mode == lab::PerformanceMode::Drum)
                                selectPad(event.index);
                            if (selectLatch)
                                selectLatch = false;
                            status = L"Step — piste " + number(stepTrack + 1) + L" sélectionnée.";
                        } else if (event.pressed) {
                            eventStep = event.index;
                            dispatch({lab::SurfaceAction::StepToggle, stepTrack, event.index});
                        }
                    } else if (event.pressed)
                        play(event.index, event.value > 0 ? event.value : 127, held);
                    else
                        releasePad(event.index);
                }
            } break;
            case lab::SurfaceAction::StepToggle:
                if (event.index >= 0 && event.index < lab::SurfacePads && event.value >= 0 &&
                    event.value < lab::SurfaceSteps) {
                    const auto snapshot = workspaceSnapshot();
                    if (snapshot.sequences[snapshot.sequence].mode == lab::PerformanceMode::Drum)
                        selectPad(event.index);
                    engine.toggle(event.index, event.value, snapshot.sequence, snapshot.viewBar);
                    markProjectDirty();
                }
                break;
            case lab::SurfaceAction::Copy:
            case lab::SurfaceAction::Paste:
            case lab::SurfaceAction::Erase:
                runWorkspaceEdit(event.action, workspaceEditTarget());
                break;
            case lab::SurfaceAction::PlayPause: {
                if (allowTransport()) {
                    auto s = engine.snapshot();
                    engine.setPlaying(!s.playing);
                }
                break;
            }
            case lab::SurfaceAction::Stop: {
                if (!allowTransport())
                    break;
                stopBrowserPreview();
                engine.stop();
                recordArmed = false;
                engine.setRecordArmed(false);
                const auto capture = engine.loopCaptureInfo().state;
                if (capture == lab::LoopCaptureState::Armed || capture == lab::LoopCaptureState::Recording)
                    engine.cancelLoopCapture();
                if (waveInput.recording())
                    waveInput.stop(window);
                break;
            }
            case lab::SurfaceAction::TempoDelta:
                engine.setPlaybackTempo(engine.snapshot().playbackTempo() + event.value);
                markProjectDirty();
                break;
            case lab::SurfaceAction::CenterTurn:
                if (tab == 0)
                    turnSurfaceMenu(event.value);
                break;
            case lab::SurfaceAction::CenterPush:
                if (tab == 0)
                    activateSurfaceMenu();
                break;
            case lab::SurfaceAction::CenterUp:
                if (tab == 0)
                    moveSurfaceMenu(0, -1);
                break;
            case lab::SurfaceAction::CenterDown:
                if (tab == 0)
                    moveSurfaceMenu(0, 1);
                break;
            case lab::SurfaceAction::CenterLeft:
                if (tab == 0)
                    moveSurfaceMenu(-1, 0);
                break;
            case lab::SurfaceAction::CenterRight:
                if (tab == 0)
                    moveSurfaceMenu(1, 0);
                break;
            case lab::SurfaceAction::QLinkTurn:
            case lab::SurfaceAction::QLinkSet:
                if (tab == 0 && event.display >= 0 && event.display < lab::SurfaceDisplays &&
                    event.index >= 0 && event.index < lab::SurfaceQLinks) {
                    const bool relative = event.action == lab::SurfaceAction::QLinkTurn;
                    if (useCustomQLinks(event.display))
                        applyCustomQLink(event.display, event.index,
                                         relative ? event.value : event.value / 127., relative);
                    else {
                        if (relative)
                            turnSurfaceQLink(event.display, event.index, event.value);
                        else
                            setSurfaceQLink(event.display, event.index, event.value / 127.);
                        if (surface.displays[event.display].module != lab::DisplayModule::EditOperations)
                            markProjectDirty();
                    }
                }
                break;
            case lab::SurfaceAction::FocusNext:
                if (tab == 0)
                    surface.focusDisplay(1 - surface.focusedDisplay);
                break;
            case lab::SurfaceAction::PagePrevious:
                if (tab == 0) {
                    if (surface.displays[0].module == lab::DisplayModule::Mixer ||
                        surface.displays[1].module == lab::DisplayModule::Mixer)
                        showSurfaceMixer(0);
                    else if (surface.displays[0].module == lab::DisplayModule::PadMixer ||
                             surface.displays[1].module == lab::DisplayModule::PadMixer)
                        showSurfacePadMixer(0);
                    else
                        surface.focusDisplay(0);
                }
                break;
            case lab::SurfaceAction::PageNext:
                if (tab == 0) {
                    if (surface.displays[0].module == lab::DisplayModule::Mixer ||
                        surface.displays[1].module == lab::DisplayModule::Mixer)
                        showSurfaceMixer(1);
                    else if (surface.displays[0].module == lab::DisplayModule::PadMixer ||
                             surface.displays[1].module == lab::DisplayModule::PadMixer)
                        showSurfacePadMixer(1);
                    else
                        surface.focusDisplay(1);
                }
                break;
            case lab::SurfaceAction::Shift:
                surface.shift = event.pressed;
                break;
            case lab::SurfaceAction::Back:
                if (tab == 0)
                    closeSurfaceModule();
                break;
            default:
                break;
        }
    }
    void key(WPARAM key, LPARAM flags) {
        if (flags & (1u << 30))
            return;
        if (tab == 0) {
            if ((sequencerView || (padMode == 3 && surface.focusedDisplay == 0 &&
                                   surface.displays[0].module == lab::DisplayModule::Sequencer)) &&
                (key == VK_LEFT || key == VK_RIGHT)) {
                const auto snapshot = engine.snapshot();
                const int bar = std::clamp(snapshot.viewBar + (key == VK_RIGHT ? 1 : -1), 0,
                                           snapshot.sequences[snapshot.sequence].bars - 1);
                selectStepBar(bar);
            } else if (key == VK_UP)
                dispatch({lab::SurfaceAction::CenterUp});
            else if (key == VK_DOWN)
                dispatch({lab::SurfaceAction::CenterDown});
            else if (key == VK_LEFT)
                dispatch({lab::SurfaceAction::CenterLeft});
            else if (key == VK_RIGHT)
                dispatch({lab::SurfaceAction::CenterRight});
            else if (key == VK_RETURN)
                dispatch({lab::SurfaceAction::CenterPush});
            else if (key == VK_TAB)
                dispatch({lab::SurfaceAction::FocusNext});
            else if (key == VK_PRIOR)
                dispatch({lab::SurfaceAction::PagePrevious});
            else if (key == VK_NEXT)
                dispatch({lab::SurfaceAction::PageNext});
            else if (key == VK_ESCAPE)
                dispatch({lab::SurfaceAction::Back});
            else if (key == VK_SPACE)
                dispatch({lab::SurfaceAction::PlayPause});
            else
                for (int p = 0; p < 16; ++p)
                    if (key == WPARAM(keys[p])) {
                        dispatch({lab::SurfaceAction::PadPress, p});
                        break;
                    }
        } else {
            if (key == VK_SPACE)
                dispatch({lab::SurfaceAction::PlayPause});
            else if (key == VK_ESCAPE) {
                tab = 0;
                status = L"Retour à la surface principale KICK.";
            } else
                for (int p = 0; p < 16; ++p)
                    if (key == WPARAM(keys[p])) {
                        dispatch({lab::SurfaceAction::PadPress, p});
                        break;
                    }
        }
        InvalidateRect(window, nullptr, FALSE);
    }
    Box padBox(int p) const { return {778 + (p % 4) * 116, 466 + (3 - p / 4) * 92, 108, 84}; }
#include "editor_ui.inc"
#include "surface_ui.inc"
#include "workspace_ui.inc"
#include "lpd_pages.inc"
#include "ribbon_ui.inc"
#include "library_ui.inc"
    void click(int x, int y, bool right) {
        if (brandHomeBox().contains(x, y)) {
            tab = 0;
            showSurfaceHome();
            return;
        }
        if (tab == 1 && Box{1414, 16, 158, 34}.contains(x, y)) {
            tab = 0;
            status = L"Retour à la surface principale KICK.";
            return;
        }
        if (tab == 1) {
            editorClick(x, y, right);
            return;
        }
        if (maschineClick(x, y, right))
            return;
        if (surfaceClick(x, y, right))
            return;
    }
    void doubleClick(int x, int y) {
        if (tab == 0)
            surfaceBrowserDoubleClick(x, y);
    }
    void smokeClick(int designX, int designY) {
        const int clientX = std::clamp(designX * std::max(1, width) / DesignWidth, 0, std::max(0, width - 1));
        const int clientY =
            std::clamp(designY * std::max(1, height) / DesignHeight, 0, std::max(0, height - 1));
        PostMessageW(window, WM_LBUTTONDOWN, 0, MAKELPARAM(clientX, clientY));
    }
    void smokeDoubleClick(int designX, int designY) {
        const int clientX = std::clamp(designX * std::max(1, width) / DesignWidth, 0, std::max(0, width - 1));
        const int clientY =
            std::clamp(designY * std::max(1, height) / DesignHeight, 0, std::max(0, height - 1));
        PostMessageW(window, WM_LBUTTONDBLCLK, MK_LBUTTON, MAKELPARAM(clientX, clientY));
    }
    static constexpr int InteractionSmokeSteps = 48;
    void smokeTestMaschineMixerKnobs() {
        App fixture;
        fixture.midiQlinks = {};
        fixture.midiCommands = {};
        fixture.ribbonMidi = {};
        const auto send = [&](unsigned cc, unsigned value) {
            fixture.midiData(0xb0u | (cc << 8) | (value << 16));
        };
        fixture.showSurfaceMixer(0);
        for (int index = 0; index < 16; ++index) {
            const int cc = index < 8 ? 70 + index : 108 + index - 8;
            auto& binding = fixture.midiQlinks[index];
            const auto expectLevel = [&](int expected, const char* context) {
                const double level = fixture.engine.trackData(index).level;
                if (std::abs(level - expected / 100.) > 1e-8) {
                    smokeTrace << "Maschine potard " << index + 1 << " · " << context << " · " << level
                               << " vs " << expected << std::endl;
                    smokeFailed = true;
                }
            };
            binding = {0, cc, index % 2 ? lab::MidiCcMode::Auto : lab::MidiCcMode::Absolute};
            fixture.engine.setTrackLevel(index, .23);
            send(cc, 37);
            expectLevel(23, "first CC kept the current level");
            for (int step = 1; step <= 77; ++step) {
                send(cc, 37 + step);
                expectLevel(23 + step, "one point per clockwise CC");
            }
            for (int step = 1; step <= 100; ++step) {
                send(cc, 114 - step);
                expectLevel(100 - step, "one point per counterclockwise CC");
            }
            send(cc, 2);
            expectLevel(0, "held at the minimum");
            send(cc, 126);
            expectLevel(1, "skipped CC values did not snap or reverse");

            binding = {0, cc, lab::MidiCcMode::Auto};
            const int up = index % 2 ? 1 : 65, down = index % 2 ? 127 : 63;
            fixture.engine.setTrackLevel(index, .98);
            for (int tick = 0; tick < 4; ++tick)
                send(cc, up);
            expectLevel(100, "relative maximum");
            for (int step = 1; step <= 100; ++step) {
                send(cc, down);
                expectLevel(100 - step, "one point per relative tick");
            }
        }
        fixture.showSurfaceMixer(0);
        const auto column = fixture.trackMixerChannelBox(0, 1);
        fixture.surfaceClick(column.x + 5, column.y + 100, false);
        if (fixture.stepTrack != 1)
            smokeFailed = true;

        fixture.midiQlinks[0] = {0, 70, lab::MidiCcMode::Relative1};
        fixture.mixerParameter = 1;
        fixture.engine.setTrackPan(0, .69);
        send(70, 1);
        if (std::abs(fixture.engine.trackData(0).pan - .70) > 1e-8)
            smokeFailed = true;
        fixture.showSurfacePadMixer(0);
        fixture.engine.setPadLevel(0, .69);
        send(70, 1);
        if (std::abs(fixture.engine.padEdit(0).gain - .70) > 1e-8)
            smokeFailed = true;
        fixture.surface.bindDisplay(0, lab::DisplayModule::Sample, 0);
        send(70, 1);
        if (std::abs(fixture.engine.padEdit(0).gain - .71) > 1e-8)
            smokeFailed = true;

        fixture.midiQlinks[4] = {0, 74, lab::MidiCcMode::Auto};
        fixture.midiQlinks[5] = {0, 75, lab::MidiCcMode::Relative65};
        fixture.engine.setInsertEffect(2, 0, lab::InsertEffect::Lowpass);
        fixture.surface.bindDisplay(1, lab::DisplayModule::Inserts, 2, 0);
        const auto parameter = [&](int index) {
            return fixture.engine.padEdit(2).inserts[0].parameters[index];
        };
        fixture.engine.setInsertParameter(2, 0, 0, .69);
        for (int cc : {80, 81, 80})
            send(74, cc);
        if (std::abs(parameter(0) - .69) > 1e-8)
            smokeFailed = true;
        send(74, 81);
        if (std::abs(parameter(0) - .70) > 1e-8)
            smokeFailed = true;
        fixture.engine.setInsertParameter(2, 0, 1, .15);
        for (int position = 31; position <= 200; ++position) {
            send(75, 65);
            if (std::abs(parameter(1) - position / 200.) > 1e-8)
                smokeFailed = true;
        }
        for (int position = 199; position >= 0; --position) {
            send(75, 63);
            if (std::abs(parameter(1) - position / 200.) > 1e-8)
                smokeFailed = true;
        }
    }
    void smokeTestLpdMidiControl() {
        App fixture;
        fixture.lpdProfile = base / L"smoke-lpd-midi-control" / L"LPD8.kickmidi";
        fixture.lpdBackupProfile = fixture.lpdProfile;
        fixture.midiPorts[0].role = MidiRole::Surface;
        fixture.midiPorts[1].role = MidiRole::Extension;
        fixture.lpdPages = {};
        fixture.showSurfaceMidiControl(0);
        const auto akai = fixture.surfaceMidiControllerBox(0, 1);
        const auto next = fixture.surfaceMidiNextBox(0);
        const auto click = [&](Box box) {
            fixture.surfaceClick(box.x + 2, box.y + 2, false);
        };
        const auto expect = [&](bool result, const char* context) {
            if (!result) {
                smokeTrace << "LPD8: " << context << std::endl;
                smokeFailed = true;
            }
        };
        for (int index = 0; index < 8; ++index) {
            const auto pad = fixture.brandPushBox(index);
            const auto knob = fixture.brandMacroBox(index);
            const auto mapping = fixture.lpdMidiBindingBox(0, index);
            const bool right = index % 2 != 0;
            expect((pad.x > fixture.brandPushBox(0).x) == right &&
                       (knob.x > fixture.brandMacroBox(0).x) == right &&
                       (mapping.x > fixture.lpdMidiBindingBox(0, 0).x) == right &&
                       pad.y == fixture.brandPushBox(index - index % 2).y &&
                       knob.y == fixture.brandMacroBox(index - index % 2).y &&
                       (index < 2 || (pad.y > fixture.brandPushBox(index - 2).y &&
                                      knob.y > fixture.brandMacroBox(index - 2).y)) &&
                       mapping.y == fixture.surfaceMidiBindingBox(0, index / 2).y,
                   "pads and knobs appear in consecutive pairs");
        }
        click(akai);
        expect(fixture.surface.displays[0].module == lab::DisplayModule::LpdMidiControl &&
                   fixture.lpdPage == 0,
               "open controller tab");
        click(fixture.lpdMidiBindingBox(0, 2));
        fixture.midiData(0x90u | (51u << 8) | (90u << 16), 0);
        expect(fixture.lpdLearnPad == 2 && fixture.lpdMessageCount == 0,
               "ignore Maschine notes during LPD8 learn");
        fixture.midiData(0x90u | (51u << 8) | (90u << 16), 1);
        expect(fixture.lpdLearnPad < 0 && fixture.lpdPads[2].matches(0, 51) && fixture.lpdMessageCount == 1,
               "learn LPD8 note");

        click(next);
        click(fixture.lpdMidiBindingBox(0, 1));
        fixture.midiData(0xb0u | (47u << 8) | (127u << 16), 1);
        expect(fixture.lpdPage == 1 && fixture.lpdPages[1].number == 47 &&
                   fixture.surface.displays[0].module == lab::DisplayModule::LpdMidiControl,
               "learn LPD8 page without closing the editor");

        click(next);
        click(fixture.lpdMidiBindingBox(0, 0));
        fixture.midiData(0xb0u | (19u << 8) | (64u << 16), 0);
        expect(fixture.lpdLearnKnob == 0 && fixture.lpdKnobs[0].cc != 19,
               "ignore Maschine CC during LPD8 learn");
        fixture.midiData(0xb0u | (19u << 8) | (60u << 16), 1);
        expect(fixture.lpdLearnKnob < 0 && fixture.lpdKnobs[0].cc == 19 &&
                   fixture.midiLastPacked == (0xb0u | (19u << 8) | (64u << 16)),
               "learn LPD8 knob and retain separate monitor");
        fixture.engine.setTrackLevel(8, .5);
        fixture.midiData(0xb0u | (19u << 8) | (64u << 16), 1);
        fixture.midiData(0xb0u | (19u << 8) | (100u << 16), 0);
        expect(std::abs(fixture.engine.snapshot().sequences[0].tracks[8].level - .5) < .001,
               "ignore identical Maschine CC while moving the mixer");
        fixture.midiData(0xb0u | (19u << 8) | (100u << 16), 1);
        expect(std::abs(fixture.engine.snapshot().sequences[0].tracks[8].level - .79) < .001,
               "apply LPD8 mixer level");
        fixture.lpdKnobs[0] = {};
        expect(fixture.loadLpdProfileFile(fixture.lpdProfile) && fixture.lpdKnobs[0].cc == 19 &&
                   fixture.lpdPages[1].number == 47 && fixture.lpdPads[2].matches(0, 51),
               "reload the three LPD8 binding types");
        const auto temporary = lab::midi_files::sidecar(fixture.lpdProfile, L".tmp");
        fixture.lpdKnobs[0].cc = 21;
        if (fixture.writeLpdProfile(temporary)) {
            std::error_code error;
            const auto time = std::filesystem::last_write_time(fixture.lpdProfile, error);
            if (!error)
                std::filesystem::last_write_time(temporary, time + std::chrono::seconds(60), error);
            expect(!error && fixture.loadLpdProfile() && fixture.lpdKnobs[0].cc == 21,
                   "recover a newer staged LPD8 binding");
        } else
            expect(false, "stage a newer LPD8 binding");
    }
    void smokeTestLpdPages() {
        App fixture;
        const auto folder = base / L"smoke-performance";
        fixture.lpdProfile = folder / L"LPD8.kickmidi";
        fixture.lpdBackupProfile = fixture.lpdProfile;
        fixture.lpdPages = {};
        fixture.lpdKnobs[0] = {0, 1, lab::MidiCcMode::Absolute};
        fixture.startLpdPageLearn(0, false);
        fixture.midiExtensionData(0xb0, 0, 40, 127);
        fixture.midiExtensionData(0xb0, 0, 40, 0);
        if (fixture.lpdPage != 0 || !fixture.loadLpdProfileFile(fixture.lpdProfile))
            smokeFailed = true;
        fixture.engine.setTrackLevel(0, .3);
        fixture.midiExtensionData(0xb0, 0, 1, 115);
        if (std::abs(fixture.engine.snapshot().sequences[0].tracks[0].level - .91) > .001)
            smokeFailed = true;
        fixture.midiExtensionData(0xb0, 0, 1, 64);
        if (std::abs(fixture.engine.snapshot().sequences[0].tracks[0].level - .5) > .001)
            smokeFailed = true;
        fixture.lpdPads[2] = {0, 38};
        fixture.midiExtensionData(0x90, 0, 38, 100);
        if (fixture.lpdPage != 0 || fixture.engine.snapshot().group != 2)
            smokeFailed = true;
        fixture.startLpdPageLearn(7, true);
        fixture.midiExtensionData(0xb0, 0, 47, 0);
        fixture.openLpdPage(1);
        fixture.midiExtensionData(0xb0, 0, 47, 127);
        if (fixture.lpdPage != 7 || fixture.engine.snapshot().group != 2)
            smokeFailed = true;
        const auto control = fixture.masterFxToggleBox(0);
        fixture.surfaceClick(control.x + 3, control.y + 3, false);
        if (!fixture.engine.snapshot().masterFx.enabled[int(lab::MasterStage::Compressor)])
            smokeFailed = true;

        fixture.midiPorts[1].role = MidiRole::Extension;
        fixture.showMacros(0);
        using Parameter = lab::QLinkParameter;
        for (int knob = 0; knob < 8; ++knob) {
            const auto box = fixture.brandMacroBox(knob);
            const int x = box.x + box.w / 2, y = box.y + box.h / 2;
            const unsigned cc = 80 + knob;
            const auto send = [&](unsigned tick) {
                fixture.midiData(0xb0u | (cc << 8) | (tick << 16), 1);
            };
            fixture.startMacroLearn(knob);
            send(30);
            if (fixture.lpdKnobs[knob].cc != int(cc))
                smokeFailed = true;
            send(100);
            const auto value = [&]() {
                return fixture.lpdKnobValue(fixture.engine.snapshot(), knob);
            };
            if (std::abs(value() - 100. / 127.) > .001)
                smokeFailed = true;
            if (!fixture.setLpdMacroTarget(fixture.engine.snapshot(), knob, {Parameter::TrackLevel, knob}))
                smokeFailed = true;
            const auto level = [&](int track) {
                return fixture.engine.snapshot()
                    .sequences[fixture.engine.snapshot().sequence]
                    .tracks[track]
                    .level;
            };
            send(0);
            if (level(knob) != 0. || value() != 0.)
                smokeFailed = true;
            fixture.click(x, y, false);
            if (fixture.macroDrag != knob)
                smokeFailed = true;
            fixture.moveMacroDrag(y - 75);
            fixture.macroDrag = -1;
            if (std::abs(level(knob) - .25) > .001 || std::abs(value() - .25) > .001)
                smokeFailed = true;
            send(127);
            if (level(knob) != 1. || value() != 1.)
                smokeFailed = true;

            fixture.openLpdPage(5);
            if (!fixture.setLpdMacroTarget(fixture.engine.snapshot(), knob,
                                           {Parameter::TrackLevel, knob + 8}))
                smokeFailed = true;
            send(0);
            if (level(knob + 8) != 0. || level(knob) != 1.)
                smokeFailed = true;
            fixture.openLpdPage(4);
        }
        fixture.engine.setInsertEffect(0, 0, lab::InsertEffect::PurestDrive);
        fixture.legacyMacroTargets[0] = {0, 0, 0, .5};
        fixture.engine.setPerformanceMacroTarget(0, {});
        fixture.midiData(0xb0u | (80u << 8) | (64u << 16), 1);
        if (std::abs(fixture.engine.snapshot().edits[0].inserts[0].parameters[0] - 64. / 127.) > .001)
            smokeFailed = true;
    }
    void smokeTestMidiInputSelection() {
        static constexpr const wchar_t* names[] = {L"LPD8 MK2", L"Maschine Plus MIDI",
                                                   L"Maschine Plus Virtual"};
        static std::array<bool, 3> openPorts{};
        static bool midiBusy = false, midiStartFails = false, usedWindowDelivery = false;
        App fixture;
        fixture.window = window;
        fixture.preferredMidiDevice.clear();
        fixture.midiProfileLoaded = false;
        fixture.midiDeviceSettings = base / L"smoke-midi-device.txt";
        fixture.lpdProfile = base / L"smoke-lpd.kickmidi";
        openPorts = {};
        fixture.midiInput = {[]() -> UINT { return 3; },
                             [](UINT_PTR id, LPMIDIINCAPSW caps, UINT) -> MMRESULT {
                                 if (id >= std::size(names))
                                     return MMSYSERR_BADDEVICEID;
                                 std::copy_n(names[id], std::wcslen(names[id]) + 1, caps->szPname);
                                 return MMSYSERR_NOERROR;
                             },
                             [](LPHMIDIIN handle, UINT id, DWORD_PTR, DWORD_PTR, DWORD mode) -> MMRESULT {
                                 if (id >= openPorts.size())
                                     return MMSYSERR_BADDEVICEID;
                                 if (openPorts[id] || (id == 1 && midiBusy))
                                     return MMSYSERR_ALLOCATED;
                                 if (id == 1 && openPorts[2])
                                     return MMSYSERR_NOMEM;
                                 if (id == 2 && (openPorts[1] || mode == CALLBACK_FUNCTION))
                                     return MMSYSERR_ERROR;
                                 if (id == 2 && mode == CALLBACK_WINDOW)
                                     usedWindowDelivery = true;
                                 openPorts[id] = true;
                                 *handle = reinterpret_cast<HMIDIIN>(UINT_PTR(id + 1));
                                 return MMSYSERR_NOERROR;
                             },
                             [](HMIDIIN handle) -> MMRESULT {
                                 return UINT_PTR(handle) == 2 && midiStartFails ? MMSYSERR_ERROR
                                                                                : MMSYSERR_NOERROR;
                             },
                             [](HMIDIIN) -> MMRESULT { return MMSYSERR_NOERROR; },
                             [](HMIDIIN) -> MMRESULT { return MMSYSERR_NOERROR; },
                             [](HMIDIIN handle) -> MMRESULT {
                                 openPorts[UINT_PTR(handle) - 1] = false;
                                 return MMSYSERR_NOERROR;
                             }};
        auto menu = fixture.createMidiInputMenu();
        if (!menu || GetMenuItemID(menu, 0) != MidiFirstDevice ||
            !(GetMenuState(menu, MidiDisableAll, MF_BYCOMMAND) & MF_GRAYED))
            smokeFailed = true;
        if (menu)
            DestroyMenu(menu);
        fixture.midiPads[0] = {0, 12};
        if (!fixture.applyMidiInputChoice(MidiFirstDevice) || !fixture.anyMidiInput())
            smokeFailed = true;
        menu = fixture.createMidiInputMenu();
        if (!menu || !(GetMenuState(menu, MidiFirstDevice, MF_BYCOMMAND) & MF_CHECKED) ||
            (GetMenuState(menu, MidiDisableAll, MF_BYCOMMAND) & (MF_CHECKED | MF_GRAYED)))
            smokeFailed = true;
        if (menu)
            DestroyMenu(menu);
        if (!fixture.applyMidiInputChoice(MidiFirstDevice + 2) || !openPorts[0] || !openPorts[2] ||
            !usedWindowDelivery)
            smokeFailed = true;
        fixture.midiWindowData(reinterpret_cast<HMIDIIN>(UINT_PTR(3)), 0x90u | (12u << 8) | (90u << 16));
        if (fixture.midiMessageCount != 1)
            smokeFailed = true;
        midiBusy = true;
        if (fixture.applyMidiInputChoice(MidiFirstDevice + 1) || !openPorts[2] ||
            fixture.status.find(L"déjà utilisé") == std::wstring::npos)
            smokeFailed = true;
        midiBusy = false;
        midiStartFails = true;
        if (fixture.applyMidiInputChoice(MidiFirstDevice + 1) || openPorts[1] || !openPorts[2])
            smokeFailed = true;
        midiStartFails = false;
        if (!fixture.applyMidiInputChoice(MidiFirstDevice + 1) || !openPorts[0] || !openPorts[1] ||
            openPorts[2] || !fixture.midiPads[0].matches(0, 12))
            smokeFailed = true;
        fixture.applyMidiInputChoice(MidiDisableAll);
        if (fixture.anyMidiInput())
            smokeFailed = true;
        fixture.preferredMidiDevice = L"Ancien port absent";
        if (!fixture.autoConnectMidi() || !openPorts[0] || openPorts[1] || !openPorts[2] ||
            fixture.preferredMidiDevice != names[2])
            smokeFailed = true;
        fixture.closeMidi();
        std::error_code error;
        std::filesystem::remove(fixture.midiDeviceSettings, error);
    }
    void smokeTestMidiProfileRecovery() {
        const auto root = base / L"smoke-midi-recovery";
        const auto current = root / L"KICK-new" / L"profiles";
        const auto old = root / L"KICK-old" / L"KICK-portable" / L"profiles";
        const auto backup = root / L"AppData" / L"profiles";
        App fixture;
        fixture.base = current.parent_path();
        fixture.portableMidiProfile = current / L"MaschinePlus.kickmidi";
        fixture.midiProfile = backup / L"MaschinePlus.kickmidi";
        fixture.lpdProfile = current / L"LPD8.kickmidi";
        fixture.lpdBackupProfile = backup / L"LPD8.kickmidi";
        fixture.midiPads = {};
        fixture.midiQlinks = {};
        fixture.midiCommands = {};
        if (!fixture.writeMidiProfile(fixture.portableMidiProfile)) {
            smokeFailed = true;
            return;
        }
        auto legacyEmpty = lab::midi_files::read(fixture.portableMidiProfile);
        const auto marker = legacyEmpty.find("# Saved explicitly by KICK Lab");
        if (marker == std::string::npos) {
            smokeFailed = true;
            return;
        }
        legacyEmpty.erase(marker);
        std::ofstream(fixture.portableMidiProfile.u8string(), std::ios::binary) << legacyEmpty;
        fixture.midiPads[0] = {0, 12};
        if (!fixture.writeMidiProfile(fixture.midiProfile)) {
            smokeFailed = true;
            return;
        }
        const auto validProfile = lab::midi_files::read(fixture.midiProfile);
        fixture.midiPads = {};
        if (!fixture.loadMidiProfile() || !fixture.midiPads[0].matches(0, 12) ||
            lab::midi_files::read(fixture.midiProfile) != validProfile ||
            lab::midi_files::read(fixture.portableMidiProfile) != legacyEmpty)
            smokeFailed = true;
        fixture.midiPads[0] = {0, 13};
        if (!fixture.saveMidiProfile() ||
            lab::midi_files::read(lab::midi_files::sidecar(fixture.midiProfile, L".bak")) != validProfile)
            smokeFailed = true;
        fixture.lpdPads[0] = {2, 51};
        if (!fixture.writeLpdProfile(old / L"LPD8.kickmidi")) {
            smokeFailed = true;
            return;
        }
        fixture.lpdPads[0] = {0, 36};
        if (!fixture.loadLpdProfile() || !fixture.lpdPads[0].matches(2, 51) || !fixture.saveLpdProfile() ||
            !lab::midi_files::hasSettings(lab::midi_files::read(fixture.lpdBackupProfile)))
            smokeFailed = true;
    }
    void smokeTestMidiAutomation() {
        using T = lab::MidiCommandTarget;
        const auto savedCommands = midiCommands;
        const auto savedQlinks = midiQlinks;
        const auto savedCount = midiMessageCount;
        const auto savedPacked = midiLastPacked;
        midiCommands = {};
        midiQlinks = {};
        const auto sendCc = [this](unsigned cc, unsigned value) {
            SendMessageW(window, MidiMessage, 0xb0u | (cc << 8) | (value << 16), -1);
        };
        automationWrite = false;
        midiCommands[int(T::Auto)] = {lab::MidiMessageKind::ControlChange, 0, 101};
        sendCc(101, 0);
        if (!automationWrite)
            smokeFailed = true;
        sendCc(101, 127);
        if (automationWrite)
            smokeFailed = true;
        using Module = lab::DisplayModule;
        surface.focusDisplay(0);
        const auto midiButtonIs = [&](T command, Module module) {
            midiCommands[int(command)] = {lab::MidiMessageKind::ControlChange, 0, 102};
            sendCc(102, 0);
            if (surface.displays[0].module != module)
                smokeFailed = true;
            midiCommands[int(command)] = {};
        };
        midiButtonIs(T::Channel, Module::MidiControl);
        midiButtonIs(T::Macro, Module::LpdPage);
        midiButtonIs(T::Volume, Module::Volume);
        const auto initialVolume = engine.snapshot().volume;
        turnSurfaceQLink(0, 0, -1);
        if (std::abs(engine.snapshot().volume - std::max(0., initialVolume - .01)) > .001)
            smokeFailed = true;
        engine.setVolume(initialVolume);
        midiButtonIs(T::Mod, Module::Sample);
        if (surface.displays[0].page != 7)
            smokeFailed = true;
        midiButtonIs(T::Scene, Module::Song);
        midiButtonIs(T::NoteRepeat, Module::NoteRepeat);
        activateSurfaceSoft(0, 3, 0);
        if (engine.snapshot().repeatDivision != 32 || !engine.snapshot().noteRepeat)
            smokeFailed = true;
        engine.setNoteRepeat(false);
        engine.setRepeatDivision(16);
        midiButtonIs(T::FixedVelocity, Module::FixedVelocity);
        activateSurfaceSoft(0, 2, 0);
        if (inputVelocity(30) != 96)
            smokeFailed = true;
        fixedVelocity = 0;
        midiButtonIs(T::Swing, Module::Swing);
        midiButtonIs(T::Variation, Module::Variation);
        const int savedMacroPage = lpdPage;
        const auto savedTarget = engine.snapshot().performanceMacros[0];
        engine.stop();
        editBlock = -1;
        engine.selectSequence(14);
        engine.clearPattern();
        selectPad(0);
        engine.setInsertEffect(0, 0, lab::InsertEffect::PurestDrive);
        selectLpdPage(4);
        if (!setLpdMacroTarget(engine.snapshot(), 0,
                               {lab::QLinkParameter::Insert, 0, 0, 0, lab::InsertEffect::PurestDrive}))
            smokeFailed = true;
        automationWrite = true;
        eventStep = 2;
        setLpdPageControl(engine.snapshot(), 0, .3);
        eventStep = 3;
        setLpdPageControl(engine.snapshot(), 0, .7);
        const auto snapshot = engine.snapshot();
        const auto& lane = snapshot.sequences[14].macroAutomation[0];
        if (lane[2] != 300 || lane[3] != 700)
            smokeFailed = true;
        engine.setPerformanceMacroTarget(0, savedTarget);
        selectLpdPage(savedMacroPage);
        automationWrite = false;
        enterStepMode();
        dispatch({lab::SurfaceAction::StepToggle, 0, 2});
        const auto step = surfaceStepCell(1, 2);
        click(step.x + 2, step.y + 2, false);
        setSurfaceQLink(1, 0, .5);
        if (engine.snapshot().sequences[14].drumEvents[0][2].velocity != 64)
            smokeFailed = true;
        engine.setInsertEffect(0, 0, lab::InsertEffect::None);
        engine.clearPattern();
        engine.selectSequence(0);
        padMode = 0;
        showSurfaceHome();
        midiCommands = savedCommands;
        midiQlinks = savedQlinks;
        midiMessageCount = savedCount;
        midiLastPacked = savedPacked;
    }
    void smokeTestMelodyDuration() {
        audio.stop();
        engine.stop();
        engine.selectSequence(15);
        engine.clearPattern();
        engine.setPerformanceMode(lab::PerformanceMode::Chromatic);
        engine.setMelodicSourcePad(0);
        engine.setRootNote(60);
        engine.setTempo(120);
        tab = 0;
        padMode = 1;
        sequencerView = false;
        showSurfaceHome();
        recordArmed = true;
        recordQuantize = 16;
        engine.setPlaying(true);
        float buffer[lab::Block * 2];
        const auto render = [&](int blocks) {
            for (int i = 0; i < blocks; ++i)
                engine.render(buffer);
        };

        // Use the actual Windows message paths and a simulated MPK input.
        auto& port = midiPorts.back();
        const auto savedRole = port.role;
        const auto savedCount = midiMessageCount;
        const auto savedPacked = midiLastPacked;
        port.role = MidiRole::Keyboard;
        render(1);
        SendMessageW(window, MidiMessage, 0x90 | (60 << 8) | (91 << 16), port.index);
        SendMessageW(window, MidiMessage, 0x90 | (64 << 8) | (81 << 16), port.index);
        render(24);
        SendMessageW(window, MidiMessage, 0x80 | (64 << 8), port.index);
        render(46);
        SendMessageW(window, MidiMessage, 0x90 | (60 << 8), port.index); // zero-velocity Note Off
        port.role = savedRole;
        midiMessageCount = savedCount;
        midiLastPacked = savedPacked;

        SendMessageW(window, WM_KEYDOWN, 'Z', 0);
        render(47);
        SendMessageW(window, WM_KEYUP, 'Z', 0);

        const auto pad = padBox(2);
        const auto coordinates = MAKELPARAM((pad.x + pad.w / 2) * width / DesignWidth,
                                            (pad.y + pad.h / 2) * height / DesignHeight);
        SendMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, coordinates);
        render(70);
        SendMessageW(window, WM_LBUTTONUP, 0, coordinates);
        const auto state = engine.snapshot();
        const auto& sequence = state.sequences[15];
        const auto* harmony = sequence.melodyEvent(0, 64);
        if (sequence.melody[0] != 60 || sequence.melodyEvents[0].length != 3 ||
            sequence.melodyEvents[0].velocity != 91 || !harmony || harmony->length != 1 ||
            harmony->velocity != 81 || sequence.melody[3] != 61 || sequence.melodyEvents[3].length != 2 ||
            sequence.melody[5] != 62 || sequence.melodyEvents[5].length != 3) {
            for (int step = 0; step < lab::Steps; ++step)
                sequence.forMelodyNotes(step, [&](int note, const lab::StepEvent& event) {
                    smokeTrace << "Recorded note " << note << " at step " << step << ", length "
                               << event.length << ", velocity " << event.velocity << std::endl;
                });
            smokeFailed = true;
        }
        engine.stop();
        recordArmed = false;
    }
    void smokeTestKeygroup() {
        showSurfacePrograms();
        const auto create = surfaceSoftButtonBox(1, 3);
        click(create.x + create.w / 2, create.y + create.h / 2, false);
        auto state = engine.snapshot();
        if (!state.programs[state.program].keyZones || padMode != 1 ||
            surface.displays[0].module != lab::DisplayModule::Keygroups ||
            surface.displays[1].module != lab::DisplayModule::Sample) {
            smokeFailed = true;
            return;
        }
        const auto browserLoad = [&] {
            activateSurfaceSoft(0, 1);
            refreshBrowserTree(library / L"DoubleClick");
            activateSurfaceSoft(1, 2);
            closeSurfaceModule();
        };
        browserLoad();
        dispatch({lab::SurfaceAction::QLinkSet, 3, 63, 0});
        const auto secondZone = surfaceDisplayItemBox(0, 1);
        click(secondZone.x + secondZone.w / 2, secondZone.y + secondZone.h / 2, false);
        if (selected != 1 || surface.displays[1].pad != 1)
            smokeFailed = true;
        browserLoad();
        dispatch({lab::SurfaceAction::QLinkSet, 1, 64, 0});
        dispatch({lab::SurfaceAction::QLinkSet, 2, 64, 0});
        state = engine.snapshot();
        if (state.paths[0].empty() || state.paths[1].empty() || state.keyZones[0].high != 63 ||
            state.keyZones[1].root != 64 || state.keyZones[1].low != 64)
            smokeFailed = true;

        const auto savedCommands = midiCommands;
        const auto savedPad = midiPads[padGroup * lab::SurfacePads];
        auto& port = midiPorts.back();
        const auto savedRole = port.role;
        midiCommands = {};
        midiPads[padGroup * lab::SurfacePads] = {0, 12};
        port.role = MidiRole::Keyboard;
        recordArmed = true;
        engine.setPlaying(true);
        float buffer[lab::Block * 2]{};
        engine.render(buffer);
        midiData(0x90 | (12 << 8) | (96 << 16));
        SendMessageW(window, MidiMessage, 0x90 | (64 << 8) | (84 << 16), port.index);
        engine.render(buffer);
        state = engine.snapshot();
        if (!state.active[0] || !state.active[1] || !state.sequences[state.sequence].melodyEvent(0, 60) ||
            !state.sequences[state.sequence].melodyEvent(0, 64))
            smokeFailed = true;
        midiData(0x80 | (12 << 8));
        SendMessageW(window, MidiMessage, 0x80 | (64 << 8), port.index);
        engine.stop();
        recordArmed = false;
        port.role = savedRole;
        midiPads[padGroup * lab::SurfacePads] = savedPad;
        midiCommands = savedCommands;
    }
    void smokeTestProgression() {
        engine.stop();
        engine.clearPattern();
        showSurfaceHome();
        const auto chords = modeBox(2);
        click(chords.x + chords.w / 2, chords.y + chords.h / 2, false);
        if (padMode != 2 || surface.displays[0].module != lab::DisplayModule::Chords) {
            smokeFailed = true;
            return;
        }
        const auto progression = surfaceSoftButtonBox(0, 2);
        click(progression.x + progression.w / 2, progression.y + progression.h / 2, false);
        dispatch({lab::SurfaceAction::QLinkSet, 3, 127, 0});
        auto state = engine.snapshot();
        const int index = state.sequence;
        if (state.sequences[index].chords.bank != lab::ChordBank::Progressions ||
            !state.sequences[index].chords.sevenths) {
            smokeFailed = true;
            return;
        }
        const auto savedMappings = midiPads;
        const auto savedCommands = midiCommands;
        midiCommands = {};
        midiPads = {};
        midiPads[padGroup * lab::SurfacePads] = {0, 12};
        recordArmed = true;
        engine.setPlaying(true);
        float buffer[lab::Block * 2]{};
        engine.render(buffer);
        midiData(0x90 | (12 << 8) | (93 << 16));
        for (int i = 0; i < 47; ++i)
            engine.render(buffer);
        midiData(0x80 | (12 << 8));
        SendMessageW(window, WM_KEYDOWN, 'Z', 0);
        engine.render(buffer);
        SendMessageW(window, WM_KEYUP, 'Z', 0);
        engine.stop();
        recordArmed = false;
        midiPads = savedMappings;
        midiCommands = savedCommands;
        state = engine.snapshot();
        const auto& sequence = state.sequences[index];
        for (int note : {60, 64, 67, 71}) {
            const auto* event = sequence.melodyEvent(0, note);
            if (!event || event->length != 2 || event->velocity != 93)
                smokeFailed = true;
        }
        for (int note : {67, 71, 74, 77})
            if (!sequence.melodyEvent(2, note))
                smokeFailed = true;
    }
    void smokeTestExternalBrowser() {
        App fixture;
        const auto directory = base / L"demo-kit";
        fixture.libraryRoots[1] = directory;
        fixture.showSurfaceBrowser(0);
        fixture.activateSurfaceSoft(0, 1);
        if (fixture.libraryPage != 1 || fixture.browsers[0].directory != directory ||
            fixture.browsers[1].entries.size() != 16)
            smokeFailed = true;
        fixture.selectPad(3);
        fixture.moveSurfaceMenu(1, 0);
        fixture.loadSurfaceBrowserSelection(1);
        const auto loaded = std::filesystem::u8path(fixture.engine.snapshot().paths[3]);
        if (loaded.parent_path() != directory || loaded.filename() != L"01-Kick.wav")
            smokeFailed = true;
        fixture.moveSurfaceMenu(-1, 0);
        if (fixture.surface.focusedDisplay != 0)
            smokeFailed = true;
        fixture.showSurfaceBrowser(1);
        if (fixture.libraryPage != 0 || fixture.surface.focusedDisplay != 0)
            smokeFailed = true;
    }
    void smokeTestBrowserPreview() {
        App fixture;
        const auto directory = base / L"smoke-preview";
        std::filesystem::create_directories(directory);
        const auto kick = directory / L"A - Kick.wav", snare = directory / L"B - Snare.wav";
        std::filesystem::copy_file(base / L"demo-kit" / L"01-Kick.wav", kick,
                                   std::filesystem::copy_options::overwrite_existing);
        std::filesystem::copy_file(base / L"demo-kit" / L"02-Snare.wav", snare,
                                   std::filesystem::copy_options::overwrite_existing);
        const auto broken = directory / L"C - Broken.wav";
        std::ofstream(broken.u8string()) << "Not a WAV";
        const auto expect = [&](bool ok, const char* context) {
            if (!ok) {
                smokeTrace << "Browser preview: " << context << std::endl;
                smokeFailed = true;
            }
        };
        const auto finish = [&]() {
            // At most an obsolete selection and the latest queued selection.
            for (int i = 0; i < 2 && fixture.browserPreview.valid(); ++i) {
                if (fixture.browserPreview.wait_for(std::chrono::seconds(1)) != std::future_status::ready) {
                    expect(false, "worker did not finish in time");
                    return;
                }
                fixture.pollBrowserPreview();
            }
        };
        const auto audio = [&]() {
            std::array<float, lab::Block * 2> output{};
            fixture.engine.render(output.data());
            return output;
        };
        const auto expectWave = [&](const std::filesystem::path& path, const char* context) {
            lab::Engine reference;
            std::string error;
            std::array<float, lab::Block * 2> expected{};
            reference.render(expected.data());
            expect(reference.preview(path.u8string(), error), "reference WAV did not decode");
            reference.render(expected.data());
            const auto heard = audio();
            float peak = 0, expectedPeak = 0, difference = 0;
            for (size_t i = 0; i < heard.size(); ++i) {
                peak = std::max(peak, std::abs(heard[i]));
                expectedPeak = std::max(expectedPeak, std::abs(expected[i]));
                difference = std::max(difference, std::abs(heard[i] - expected[i]));
            }
            const bool matches = peak > 1e-5f && difference < 1e-6f;
            if (!matches)
                smokeTrace << "Actual peak " << peak << ", expected " << expectedPeak << ", difference "
                           << difference << std::endl;
            expect(matches, context);
        };
        const auto expectSilence = [&](const char* context) {
            const auto heard = audio();
            expect(std::none_of(heard.begin(), heard.end(), [](float v) { return std::abs(v) > 1e-6f; }),
                   context);
        };
        audio();
        fixture.libraryRoots[0] = directory;
        fixture.showSurfaceBrowser(0);
        fixture.moveSurfaceMenu(1, 0);
        finish();
        expectWave(kick, "AUTO must audition the first WAV when entering screen B");

        const auto first = fixture.surfaceBrowserFileBox(1, 0);
        fixture.surfaceClick(first.x + 4, first.y + 4, false);
        fixture.surfaceWheel(first.x + 4, first.y + 4, -WHEEL_DELTA);
        finish();
        expectWave(snare, "wheel movement must replace an obsolete click preview");
        fixture.surfaceClick(first.x + 4, first.y + 4, false);
        finish();
        expectWave(kick, "single click must audition without loading the pad");

        const auto rotate = int(lab::MidiCommandTarget::Turn);
        fixture.midiCommands[rotate] = {lab::MidiMessageKind::ControlChange, 0, 8, lab::MidiCcMode::Absolute};
        fixture.midiData(0xb0u | (8u << 8) | (35u << 16));
        fixture.midiData(0xb0u | (8u << 8) | (36u << 16));
        finish();
        expectWave(snare, "4D encoder must audition the newly selected WAV");
        fixture.midiData(0xb0u | (8u << 8) | (37u << 16));
        finish();
        expectSilence("broken selection must stop the previous sample");
        expect(!fixture.browsers[1].previewError.empty(), "decode failure must be visible");

        const auto mode = fixture.surfaceBrowserModeBox(1);
        fixture.surfaceClick(mode.x + 4, mode.y + 4, false); // AUTO -> MAN
        fixture.surfaceClick(first.x + 4, first.y + 4, false);
        finish();
        expectSilence("MAN must wait for Écouter");
        fixture.activateSurfaceSoft(1, 1);
        finish();
        expectWave(kick, "Écouter must preview in MAN");
        const auto listen = fixture.surfaceBrowserAuditionBox(1);
        fixture.surfaceClick(listen.x + 4, listen.y + 4, false);
        fixture.surfaceClick(mode.x + 4, mode.y + 4, false); // MAN -> OFF while decoding
        fixture.activateSurfaceSoft(1, 1);
        finish();
        expectSilence("OFF must cancel unfinished previews and block manual audition");
        expect(fixture.engine.snapshot().paths[0].empty(), "preview changed the pad sample");
    }
    void smokeTestLibraryManagement() {
        const auto files = lab::SampleLibrary(library);
        const auto folder =
            files.createFolder(library, L"Library smoke " + std::to_wstring(GetTickCount64()));
        const auto source = files.copyWave(base / L"demo-kit" / L"13-Bass-C.wav", folder);
        editBlock = -1;
        showSurfaceBrowser(0);
        refreshBrowserTree(folder);
        focusBrowserFiles();
        loadSurfaceBrowserSelection(1);
        if (engine.snapshot().paths[selected] != source.u8string())
            smokeFailed = true;
        const auto renamed = folder / L"Bass édition.wav";
        finishBrowserPreviewRead();
        files.move(source, renamed, false);
        libraryMoved(1, source, renamed, false, true);
        if (browsers[1].entries.size() != 1 || browsers[1].entries.front().path != renamed ||
            engine.snapshot().paths[selected] != renamed.u8string())
            smokeFailed = true;
        finishBrowserPreviewRead();
        const auto removed = files.trashWave(renamed);
        libraryMoved(1, renamed, removed, false, false);
        if (!browsers[1].entries.empty() || engine.snapshot().paths[selected] != removed.u8string())
            smokeFailed = true;
        auto restore = lab::SampleLibrary(library);
        const auto restored = restore.restoreLastWave();
        if (restored.second != renamed) {
            smokeFailed = true;
            return;
        }
        libraryMoved(1, restored.first, restored.second, false, true);
        if (browsers[1].entries.size() != 1 || engine.snapshot().paths[selected] != renamed.u8string())
            smokeFailed = true;
    }
    void smokeTestCustomQLinks() {
        showSurfaceHome();
        selectSurfaceMenu(14);
        activateSurfaceMenu();
        if (surface.displays[0].module != lab::DisplayModule::QLinks ||
            surface.displays[1].module != lab::DisplayModule::QLinks ||
            !engine.setQLinkTarget(8, {lab::QLinkParameter::Master})) {
            smokeFailed = true;
            return;
        }
        activateSurfaceSoft(0, 1);
        engine.setVolume(.6);
        const auto savedCommands = midiCommands;
        const auto savedKnobs = midiQlinks;
        midiCommands = {};
        midiQlinks = {};
        midiQlinks[8] = {0, 119, lab::MidiCcMode::Relative1};
        showSurfaceHome();
        SendMessageW(window, MidiMessage, 0xb0u | (119u << 8) | (1u << 16), -1);
        auto state = std::make_unique<lab::Snapshot>();
        engine.snapshotInto(*state);
        if (qLinkBank != 1 || std::abs(state->volume - .61) > .00001)
            smokeFailed = true;
        showQLinks();
        activateSurfaceSoft(0, 0);
        if (engine.customQLinksEnabled())
            smokeFailed = true;
        engine.setQLinkTarget(8, {});
        midiQlinks = savedKnobs;
        midiCommands = savedCommands;
    }

    void smokeTestTimingAndRouting() {
        tab = 0;
        surface.shift = true;
        const auto scene = sideCommandBox(1);
        click(scene.x + scene.w / 2, scene.y + scene.h / 2, false);
        surface.shift = false;
        if (surface.displays[0].module != lab::DisplayModule::Routing ||
            surface.displays[1].module != lab::DisplayModule::Routing) {
            smokeFailed = true;
            return;
        }
        selectTrack(0);
        setRoutingRatio(0, 0, .4);
        engine.setPerformanceMode(lab::PerformanceMode::Drum);
        showSurfaceEvents(0);
        activateSurfaceSoft(0, 3);
        setSurfaceEventRatio(0, 3, .25);
        auto state = std::make_unique<lab::Snapshot>();
        engine.snapshotInto(*state);
        const auto& sequence = state->sequences[state->sequence];
        if (sequence.tracks[0].sends[0] != .4 ||
            sequence.drumEvents[0][state->viewBar * lab::Steps + eventStep].timingOffset != -25)
            smokeFailed = true;
    }

    void smokeTestMelodyTracksAndReturnChain() {
        showSurfaceRouting();
        engine.setViewBar(0);
        const auto notes = routingNotesBox();
        selectTrack(0);
        click(notes.x + notes.w / 2, notes.y + notes.h / 2, false);
        if (!engine.insertStepEvent(60, 0, true))
            smokeFailed = true;
        selectTrack(1);
        click(notes.x + notes.w / 2, notes.y + notes.h / 2, false);
        if (!engine.insertStepEvent(64, 0, true))
            smokeFailed = true;

        routingBus = 0;
        engine.setReturnEffect(0, lab::InsertEffect::PurestGain, 3);
        const auto slot = returnInsertBox(3);
        click(slot.x + slot.w / 2, slot.y + slot.h / 2, true);
        auto state = std::make_unique<lab::Snapshot>();
        engine.snapshotInto(*state);
        const auto& sequence = state->sequences[state->sequence];
        const auto* first = sequence.melodyLane(0);
        const auto* second = sequence.melodyLane(1);
        if (sequence.editMelodyTrack != 1 || !first || !second || !first->melodyEvent(0, 60) ||
            !second->melodyEvent(0, 64) || routingSlot != 3 || !state->returns[0].inserts[3].bypass)
            smokeFailed = true;
    }

    void smokeTestPerformanceSettings() {
        using Module = lab::DisplayModule;
        tab = 0;
        surface.focusDisplay(0);
        engine.setSequenceBars(3);
        const auto pattern = sideCommandBox(2);
        click(pattern.x + pattern.w / 2, pattern.y + pattern.h / 2, true);
        if (surface.displays[0].module != Module::LoopPoints)
            smokeFailed = true;
        setSurfaceQLink(0, 0, .5);
        setSurfaceQLink(0, 1, .5);
        const auto tap = transportBox(2);
        click(tap.x + tap.w / 2, tap.y + tap.h / 2, true);
        if (surface.displays[0].module != Module::Metronome)
            smokeFailed = true;
        setSurfaceQLink(0, 3, .5);
        const auto mod = performanceButtonBox(1);
        click(mod.x + mod.w / 2, mod.y + mod.h / 2, false);
        if (surface.displays[0].module != Module::Sample || surface.displays[0].page != 7)
            smokeFailed = true;
        setSurfaceQLink(0, 0, .4);
        const auto next = surfacePageNextBox(0);
        for (int page = 8; page < ProgramEditPages; ++page) {
            click(next.x + next.w / 2, next.y + next.h / 2, false);
            if (surface.displays[0].page != page)
                smokeFailed = true;
        }
        dispatch({lab::SurfaceAction::CenterLeft});
        if (surface.displays[0].page != 9)
            smokeFailed = true;
        auto state = std::make_unique<lab::Snapshot>();
        engine.snapshotInto(*state);
        const auto& sequence = state->sequences[state->sequence];
        const int pad = surface.displays[0].pad;
        if (sequence.firstPlaybackBar() != 1 || sequence.endPlaybackBar() != 2 ||
            state->metronome.countInBars != 1 || std::abs(state->edits[pad].hold - .4) > .001)
            smokeFailed = true;
    }

    void smokeTestLongPattern() {
        engine.stop();
        engine.selectSequence(0);
        engine.setPerformanceMode(lab::PerformanceMode::Drum);
        engine.setTimeSignature(0);
        engine.clearPattern();
        enterStepMode();
        surface.focusDisplay(0);
        setSurfaceQLink(0, 2, 1.);
        setSurfaceQLink(0, 1, 1.);
        dispatch({lab::SurfaceAction::CenterLeft});
        if (engine.snapshot().viewBar != 98)
            smokeFailed = true;
        activateSurfaceSoft(0, 1, 0);
        showSequencerView();
        const auto cell = sequencerCellBox(0, 15);
        click(cell.x + cell.w / 2, cell.y + cell.h / 2, false);
        const auto state = engine.snapshot();
        if (state.viewBar != 99 || state.sequences[0].bars != 100 || !state.sequences[0].drum[0][1599])
            smokeFailed = true;
    }

    void smokeTestKickProjectImport() {
        const auto source = base / L"smoke-native.kickPrj";
        const std::string xml =
            "<ROOT manufacturer=\"Musictribe\" version=\"0.1\" name=\"Smoke native\" bpm=\"124\" length=\"5\">"
            "<BUSES/><FILEMANAGER><ASSETS/><AUDIO/><EXPORTS/></FILEMANAGER></ROOT>";
        {
            std::ofstream file(source, std::ios::binary);
            file << xml;
            if (!file) {
                smokeFailed = true;
                return;
            }
        }
        std::string error;
        std::vector<std::string> warnings;
        if (!openProjectPath(source, warnings, error)) {
            smokeFailed = true;
            return;
        }
        const auto state = engine.snapshot();
        if (!projectDirty || !currentProject.empty() || importedProject != source || !warnings.empty() ||
            state.tempo != 124. || state.sequences[0].bars != 5 || state.sequences[0].name != "Smoke native")
            smokeFailed = true;
        std::ifstream file(source, std::ios::binary);
        std::string original;
        std::getline(file, original);
        if (original != xml)
            smokeFailed = true;
    }

    void advanceInteractionSmokeTest() {
        // Exercise the real Win32 mouse route rather than merely opening the
        // window. This catches regressions in hit testing, Pad/KICK switching,
        // Step context commands, and the graphical sequencer's shared data.
        if (smokeStep == 0)
            smokeTrace.open(base / L"smoke-trace.txt", std::ios::trunc);
        smokeTrace << "Step " << smokeStep << std::endl;
        const bool failedBefore = smokeFailed;
        switch (smokeStep++) {
            case 0:
                smokeClick(136, 345);
                break; // KICK
            case 1:
                smokeClick(832, 436);
                break; // Pad Mode
            case 2:
                smokeClick(832, 788);
                break; // pad 1
            case 3:
                smokeClick(1170, 436);
                break; // Step mode
            case 4:
                smokeClick(1281, 647);
                break; // Copy Bar context key
            case 5:
                smokeClick(1357, 729);
                break; // Track + context key
            case 6:
                smokeClick(1357, 811);
                break; // Menu context key
            case 7:
                smokeClick(216, 345);
                break; // SEQ
            case 8:
                smokeClick(873, 525);
                break; // drum step
            case 9:
                smokeClick(948, 436);
                break; // Keyboard
            case 10:
                smokeClick(895, 544);
                break; // melodic step
            case 11:
                smokeClick(128, 626);
                break; // pattern B
            case 12:
                smokeClick(136, 345);
                break; // KICK again
            case 13:
                smokeClick(948, 696);
                break; // another pad
            case 14:
                smokeClick(76, 153);
                break; // Browser hardware button
            case 15:
                refreshBrowserTree(library / L"DoubleClick");
                focusBrowserFiles();
                break;
            case 16: {
                const auto file = surfaceBrowserFileBox(1, 0);
                smokeDoubleClick(file.x + 4, file.y + 4);
                break;
            }
            case 17: {
                const auto file =
                    std::filesystem::u8path(engine.snapshot().paths[selected]).filename().wstring();
                if (file != L"Smoke.wav")
                    smokeFailed = true;
                break;
            }
            case 18:
                smokeTestMidiAutomation();
                break;
            case 19:
                // The MIDI test just returned from pattern B to Program A.
                // Track the WAV on the current pad rather than the earlier
                // Browser fixture, which was loaded into a different Program.
                smokeSampleBeforeEdit = engine.snapshot().paths[selected];
                smokeClick(184, 153);
                break;
            case 20:
                smokeClick(700, 300);
                break; // move the start marker
            case 21:
                SendMessageW(window, WM_LBUTTONUP, 0, 0);
                break;
            case 22: {
                const auto action = sampleEditorActionBox(0);
                smokeClick(EditorOffsetX + action.x + action.w / 2, action.y + action.h / 2);
                break;
            }
            case 23: {
                const auto sample = engine.snapshot().paths[selected];
                if (tab != 1 || std::filesystem::u8path(sample).parent_path() != library / L"Editions" ||
                    !engine.canUndoSampleEdit(selected))
                    smokeFailed = true;
                const auto undo = sampleEditorActionBox(5);
                smokeClick(EditorOffsetX + undo.x + undo.w / 2, undo.y + undo.h / 2);
                break;
            }
            case 24: {
                const auto sample = std::filesystem::u8path(engine.snapshot().paths[selected]);
                if (sample != std::filesystem::u8path(smokeSampleBeforeEdit) ||
                    engine.canUndoSampleEdit(selected))
                    smokeFailed = true;
                break;
            }
            case 25:
                smokeTestMelodyDuration();
                break;
            case 26:
                smokeTestKeygroup();
                break;
            case 27:
                smokeTestProgression();
                break;
            case 28:
                smokeTestLibraryManagement();
                break;
            case 29:
                smokeTestExternalBrowser();
                smokeTestBrowserPreview();
                break;
            case 30:
                smokeTestCustomQLinks();
                break;
            case 31:
                smokeTestTimingAndRouting();
                break;
            case 32:
                smokeTestMelodyTracksAndReturnChain();
                break;
            case 33:
                smokeTestPerformanceSettings();
                break;
            case 34:
                smokeTestLongPattern();
                break;
            case 35:
                smokeTestKickProjectImport();
                break;
            case 36: {
                engine.stop();
                engine.setGroup(0);
                editBlock = -1;
                openPadWorkspace();
                const int program = engine.createProgram("Clipboard destination", lab::ProgramType::Drum);
                std::string error;
                if (program < 0 || !engine.assignProgramToSequence(1, program) ||
                    !engine.load(0, (base / L"demo-kit" / L"01-Kick.wav").u8string(), error) ||
                    !engine.loadLayer(0, 1, (base / L"demo-kit" / L"02-Snare.wav").u8string(), error)) {
                    smokeFailed = true;
                    break;
                }
                engine.setPadLevel(0, .42);
                selectPad(0);
                break;
            }
            case 37:
                smokeClick(1281, 482);
                break; // COPY PAD from A1
            case 38:
                smokeClick(178, 627);
                break; // Group B
            case 39:
                smokeClick(948, 788);
                break; // Pad B2
            case 40:
                smokeClick(1357, 482);
                break; // PASTE PAD to B2
            case 41: {
                const auto state = engine.snapshot();
                if (state.group != 1 || state.layers[1][0].name != "01-Kick" ||
                    state.layers[1][1].name != "02-Snare" || state.edits[1].gain != .42)
                    smokeFailed = true;
                smokeClick(70, 627); // Return to A
                break;
            }
            case 42: {
                const auto state = engine.snapshot();
                if (state.group != 0 || state.layers[0][0].name != "01-Kick" ||
                    state.layers[0][1].name != "02-Snare" || !state.paths[1].empty())
                    smokeFailed = true;
                break;
            }
            case 43:
                smokeTestMidiInputSelection();
                break;
            case 44:
                smokeTestMidiProfileRecovery();
                break;
            case 45:
                smokeTestLpdPages();
                break;
            case 46:
                smokeTestLpdMidiControl();
                break;
            case 47:
                smokeTestMaschineMixerKnobs();
                break;
            default:
                break;
        }
        if (!failedBefore && smokeFailed)
            smokeTrace << "Assertion failed at step " << (smokeStep - 1) << std::endl;
    }
    void fill(HDC dc, Box b, COLORREF c) {
        auto r = b.rect();
        HBRUSH brush = CreateSolidBrush(c);
        FillRect(dc, &r, brush);
        DeleteObject(brush);
    }
    void round(HDC dc, Box b, COLORREF c, COLORREF edge = line) {
        HBRUSH brush = CreateSolidBrush(c);
        HPEN pen = CreatePen(PS_SOLID, 1, edge);
        auto oldB = SelectObject(dc, brush), oldP = SelectObject(dc, pen);
        RoundRect(dc, b.x, b.y, b.x + b.w, b.y + b.h, 12, 12);
        SelectObject(dc, oldB);
        SelectObject(dc, oldP);
        DeleteObject(brush);
        DeleteObject(pen);
    }
    void text(HDC dc, Box b, const std::wstring& str, int size = 15, COLORREF c = ink, int weight = FW_NORMAL,
              UINT format = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS) {
        HFONT font =
            CreateFontW(-size, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                        CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        auto old = SelectObject(dc, font);
        SetTextColor(dc, c);
        SetBkMode(dc, TRANSPARENT);
        auto r = b.rect();
        DrawTextW(dc, str.c_str(), int(str.size()), &r, format | DT_NOPREFIX);
        SelectObject(dc, old);
        DeleteObject(font);
    }
    void button(HDC dc, Box b, const std::wstring& name, bool on = false) {
        round(dc, b, on ? accent : themeButtons, on ? accent : line);
        text(dc, b, name, 14, on ? bg : ink, FW_SEMIBOLD, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    void paintWindowBackground(HDC dc) {
        SetMapMode(dc, MM_TEXT);
        if (!wallpaperImage) {
            fill(dc, {0, 0, width, height}, themeBackground);
            return;
        }
        HDC layer = CreateCompatibleDC(dc);
        if (!layer) {
            fill(dc, {0, 0, width, height}, themeBackground);
            return;
        }
        const bool redraw = !scaledWallpaper || width != wallpaperWidth || height != wallpaperHeight ||
                            wallpaperBase != themeBackground;
        if (redraw) {
            if (scaledWallpaper)
                DeleteObject(scaledWallpaper);
            scaledWallpaper = CreateCompatibleBitmap(dc, width, height);
        }
        if (scaledWallpaper) {
            const auto previous = SelectObject(layer, scaledWallpaper);
            if (redraw) {
                fill(layer, {0, 0, width, height}, themeBackground);
                Gdiplus::Graphics graphics(layer);
                graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
                graphics.DrawImage(wallpaperImage, 0, 0, width, height);
                Gdiplus::SolidBrush shade(Gdiplus::Color(76, 0, 0, 0));
                graphics.FillRectangle(&shade, 0, 0, width, height);
                wallpaperWidth = width;
                wallpaperHeight = height;
                wallpaperBase = themeBackground;
            }
            BitBlt(dc, 0, 0, width, height, layer, 0, 0, SRCCOPY);
            SelectObject(layer, previous);
        } else
            fill(dc, {0, 0, width, height}, themeBackground);
        DeleteDC(layer);
    }
    void paint(HDC dc) {
        paintWindowBackground(dc);
        SetMapMode(dc, MM_ANISOTROPIC);
        SetWindowExtEx(dc, DesignWidth, DesignHeight, nullptr);
        SetViewportExtEx(dc, width, height, nullptr);
        if (paintSnapshotDirty || !engine.refreshRuntimeSnapshot(*paintSnapshot)) {
            if (tab == 0 && editBlock >= 0)
                engine.snapshotInto(*paintSnapshot, editBlock, editMeasure);
            else
                engine.snapshotInto(*paintSnapshot);
            paintSnapshotDirty = false;
        }
        const auto& s = *paintSnapshot;
        padGroup = editBlock >= 0 ? editBlock : s.group;
        if (tab == 1) {
            button(dc, {1414, 16, 158, 34}, L"Retour KICK", true);
            const int editorDc = SaveDC(dc);
            SetWindowOrgEx(dc, -EditorOffsetX, 0, nullptr);
            paintEditor(dc, s);
            RestoreDC(dc, editorDc);
            return;
        }
        paintBackdrop(dc);
        paintSurface(dc, s);
        paintMaschineControls(dc, s);
        unsigned error = audio.error.load();
        if (error) {
            text(dc, {1384, 542, 172, 72}, L"Audio indisponible — ouvre MASTER et choisis une autre sortie.",
                 9, RGB(255, 133, 103), FW_SEMIBOLD, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_END_ELLIPSIS);
        }
    }
    void paintInfo(HDC dc) {
        round(dc, {28, 108, 1144, 594}, panel);
        text(dc, {52, 129, 1080, 40}, L"Un premier accès au code. Pas encore la groovebox complète.", 25, ink,
             FW_SEMIBOLD);
        text(dc, {52, 184, 1080, 30}, L"CE QUI VIENT DU DÉPÔT MUSIC TRIBE", 13, accent, FW_SEMIBOLD);
        text(dc, {52, 221, 1080, 28},
             L"AudIO::Design → 16 lecteurs AudioPlayback → AudIO::Bus → sortie stéréo", 20, ink, FW_SEMIBOLD);
        text(dc, {52, 258, 1080, 27},
             L"AudIO, AudioFile et les effets Airwindows Lowpass / PurestDrive viennent de 0700-AAM.", 16,
             muted);
        text(dc, {52, 310, 1080, 28}, L"AJOUTS DE CE PROTOTYPE", 13, accent, FW_SEMIBOLD);
        text(dc, {52, 344, 1080, 28},
             L"Interface Windows, éditeur de sample, séquenceur simple, MIDI et sortie WinMM.", 16, ink);
        text(dc, {52, 377, 1080, 28},
             L"Kit de sons de démonstration créé pour ce prototype. Aucun sample d’usine Behringer.", 16,
             muted);
        text(dc, {52, 426, 1080, 28}, L"CE QUI RESTE À PORTER", 13, RGB(241, 184, 88), FW_SEMIBOLD);
        text(dc, {52, 460, 1080, 28},
             L"L’interface JUCE KICK, ses programmes avancés et sa banque complète d’effets.", 16, ink);
        text(dc, {52, 493, 1080, 28},
             L"Ce programme autonome n’est pas un VST3 et n’émule pas le firmware de la machine.", 16, muted);
        text(dc, {52, 542, 1080, 28},
             L"Pour chipoter : source/src/engine.cpp et windows.cpp. Détails dans LIRE-MOI.html.", 16, ink);
        text(dc, {52, 574, 1080, 28}, L"Sources sous AGPL-3.0-or-later. Prototype indépendant, non officiel.",
             14, muted);
        button(dc, {52, 624, 250, 42}, L"Ouvrir les sources");
        button(dc, {322, 624, 250, 42}, L"Voir le dépôt d’origine");
        text(dc, {28, 725, 1144, 40},
             L"Raccourcis : espace = lecture/pause · Échap = arrêt · clic droit sur un pad = charger un WAV",
             14, muted);
    }
};
LRESULT CALLBACK procedure(HWND h, UINT msg, WPARAM w, LPARAM l) {
    auto* app = reinterpret_cast<App*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        app = static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
    }
    if (!app)
        return DefWindowProcW(h, msg, w, l);
    switch (msg) {
        case WM_CREATE:
            app->initialise(h);
            return 0;
        case WM_SIZE:
            app->width = std::max(1, int(LOWORD(l)));
            app->height = std::max(1, int(HIWORD(l)));
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_GETMINMAXINFO: {
            auto* m = reinterpret_cast<MINMAXINFO*>(l);
            m->ptMinTrackSize = {960, 680};
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            RECT client{};
            GetClientRect(h, &client);
            app->width = std::max(1, int(client.right - client.left));
            app->height = std::max(1, int(client.bottom - client.top));
            HDC buffer = CreateCompatibleDC(dc);
            HBITMAP bitmap = CreateCompatibleBitmap(dc, app->width, app->height);
            if (buffer && bitmap) {
                auto old = SelectObject(buffer, bitmap);
                // Painting maps the 1600x900 design into the full client area.
                // Restore pixel coordinates before copying: BitBlt also interprets the
                // source DC mapping, so leaving it scaled cancels/distorts the resize.
                int saved = SaveDC(buffer);
                app->paint(buffer);
                if (saved)
                    RestoreDC(buffer, saved);
                else
                    SetMapMode(buffer, MM_TEXT);
                BitBlt(dc, 0, 0, app->width, app->height, buffer, 0, 0, SRCCOPY);
                SelectObject(buffer, old);
            }
            if (bitmap)
                DeleteObject(bitmap);
            if (buffer)
                DeleteDC(buffer);
            EndPaint(h, &ps);
            return 0;
        }
        case WM_DPICHANGED: {
            auto* suggested = reinterpret_cast<RECT*>(l);
            SetWindowPos(h, nullptr, suggested->left, suggested->top, suggested->right - suggested->left,
                         suggested->bottom - suggested->top, SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        case WM_TIMER:
            app->refreshHostedProject();
            app->pollLibraryImport();
            app->pollBrowserPreview();
            app->drainMidiOutput();
            if (app->smoke) {
                if (app->smokeStep < App::InteractionSmokeSteps)
                    app->advanceInteractionSmokeTest();
                if (GetTickCount64() > app->smokeDeadline) {
                    if (app->smokeStep < App::InteractionSmokeSteps)
                        app->smokeFailed = true;
                    DestroyWindow(h);
                    return 0;
                }
            }
            if (app->stepFollow && app->padMode == 3) {
                const auto snapshot = app->engine.snapshot();
                if (snapshot.playing && (app->editBlock < 0 || app->editBlock == snapshot.sequence)) {
                    app->editMeasure = snapshot.playBar;
                    if (snapshot.viewBar != snapshot.playBar) {
                        app->engine.setViewBar(snapshot.playBar);
                        app->paintSnapshotDirty = true;
                    }
                }
            }
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
            if (app->host)
                SetFocus(h);
            app->paintSnapshotDirty = true;
            try {
                app->click(GET_X_LPARAM(l) * DesignWidth / std::max(1, app->width),
                           GET_Y_LPARAM(l) * DesignHeight / std::max(1, app->height), msg == WM_RBUTTONDOWN);
            } catch (const std::exception& error) {
                app->status = L"Erreur de commande : " + wide(error.what());
                app->smokeFailed = app->smoke;
            } catch (...) {
                app->status = L"Erreur de commande Windows inconnue.";
                app->smokeFailed = app->smoke;
            }
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_LBUTTONDBLCLK:
            app->paintSnapshotDirty = true;
            try {
                app->doubleClick(GET_X_LPARAM(l) * DesignWidth / std::max(1, app->width),
                                 GET_Y_LPARAM(l) * DesignHeight / std::max(1, app->height));
            } catch (const std::exception& error) {
                app->status = L"Erreur de double-clic : " + wide(error.what());
                app->smokeFailed = app->smoke;
            } catch (...) {
                app->status = L"Erreur de double-clic Windows inconnue.";
                app->smokeFailed = app->smoke;
            }
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_MOUSEMOVE: {
            int x = GET_X_LPARAM(l) * DesignWidth / app->width,
                y = GET_Y_LPARAM(l) * DesignHeight / app->height;
            if (app->ribbonDrag) {
                app->moveRibbon(x);
                InvalidateRect(h, nullptr, FALSE);
            } else if (app->macroDrag >= 0) {
                app->paintSnapshotDirty = true;
                app->moveMacroDrag(y);
                InvalidateRect(h, nullptr, FALSE);
            } else if (app->surfaceDragDisplay >= 0) {
                app->paintSnapshotDirty = true;
                app->surfacePointer(y);
                InvalidateRect(h, nullptr, FALSE);
            } else if (app->editorDrag) {
                app->paintSnapshotDirty = true;
                app->editorPointer(x, y);
                InvalidateRect(h, nullptr, FALSE);
            }
            return 0;
        }
        case WM_RBUTTONUP:
        case WM_LBUTTONUP: {
            if (app->midiPickerRelease == msg) {
                app->midiPickerRelease = 0;
                app->midiMenu();
                InvalidateRect(h, nullptr, FALSE);
                return 0;
            }
            if (msg == WM_RBUTTONUP)
                return 0;
            const bool endedNote = app->endLiveMelody(app->mouseMelody);
            if (endedNote)
                app->paintSnapshotDirty = true;
            if (endedNote || app->editorDrag || app->surfaceDragDisplay >= 0 || app->macroDrag >= 0 ||
                app->ribbonDrag) {
                app->ribbonDrag = false;
                app->editorDrag = 0;
                app->surfaceDragDisplay = -1;
                app->surfaceDragKnob = -1;
                app->macroDrag = -1;
                ReleaseCapture();
            }
            return 0;
        }
        case WM_CAPTURECHANGED:
            app->ribbonDrag = false;
            if (app->endLiveMelody(app->mouseMelody))
                app->paintSnapshotDirty = true;
            app->editorDrag = 0;
            app->surfaceDragDisplay = -1;
            app->surfaceDragKnob = -1;
            app->macroDrag = -1;
            return 0;
        case WM_KILLFOCUS:
            app->midiPickerRelease = 0;
            for (auto& held : app->computerMelody)
                if (app->endLiveMelody(held))
                    app->paintSnapshotDirty = true;
            return 0;
        case WM_MOUSEWHEEL: {
            app->paintSnapshotDirty = true;
            POINT point{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            ScreenToClient(h, &point);
            int x = point.x * DesignWidth / app->width, y = point.y * DesignHeight / app->height;
            if (!app->surfaceWheel(x, y, GET_WHEEL_DELTA_WPARAM(w)) &&
                !app->editorWheel(x, y, GET_WHEEL_DELTA_WPARAM(w)))
                app->dispatch({lab::SurfaceAction::TempoDelta, 0, GET_WHEEL_DELTA_WPARAM(w) > 0 ? 1 : -1});
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        }
        case WM_KEYDOWN:
            if ((GetKeyState(VK_CONTROL) & 0x8000) && (w == 'C' || w == 'V' || w == 'Z')) {
                if (w == 'Z')
                    app->undoWorkspaceEdit();
                else
                    app->dispatch({w == 'C' ? lab::SurfaceAction::Copy : lab::SurfaceAction::Paste});
                InvalidateRect(h, nullptr, FALSE);
                return 0;
            }
            if (w == VK_DELETE && app->tab == 0) {
                app->dispatch({lab::SurfaceAction::Erase});
                return 0;
            }
            app->paintSnapshotDirty = true;
            if (w == VK_SHIFT)
                app->dispatch({lab::SurfaceAction::Shift, 0, 0, 0, true});
            else
                app->key(w, l);
            return 0;
        case WM_KEYUP:
            app->paintSnapshotDirty = true;
            if (w == VK_SHIFT)
                app->dispatch({lab::SurfaceAction::Shift, 0, 0, 0, false});
            else
                for (int p = 0; p < 16; ++p)
                    if (w == WPARAM(keys[p])) {
                        app->dispatch({lab::SurfaceAction::PadPress, p, 0, 0, false});
                        break;
                    }
            return 0;
        case WM_CLOSE:
            if (!app->host && app->confirmDiscard())
                DestroyWindow(h);
            return 0;
        case WM_DROPFILES: {
            app->paintSnapshotDirty = true;
            HDROP drop = reinterpret_cast<HDROP>(w);
            wchar_t path[32768];
            POINT point{};
            DragQueryPoint(drop, &point);
            int x = point.x * DesignWidth / app->width, y = point.y * DesignHeight / app->height;
            if (app->tab == 0 && !app->sequencerView && app->padMode != 3) {
                for (int p = 0; p < 16; ++p)
                    if (app->padBox(p).contains(x, y))
                        app->selectPad(p);
            } else if (app->tab == 1) {
                for (int p = 0; p < 16; ++p)
                    if (Box{app->EditorOffsetX + 28 + p * 71, 110, 65, 42}.contains(x, y))
                        app->selectPad(p);
            }
            if (DragQueryFileW(drop, 0, path, 32768))
                app->load(path);
            DragFinish(drop);
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        }
        case SurfaceMessage:
            app->paintSnapshotDirty = true;
            app->dispatch({static_cast<lab::SurfaceAction>(w), int(l)});
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case MidiMessage:
            app->paintSnapshotDirty = true;
            app->midiData(unsigned(w), int(l));
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case MM_MIM_DATA: {
            app->paintSnapshotDirty = true;
            app->midiWindowData(reinterpret_cast<HMIDIIN>(w), unsigned(l));
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        }
        case MM_WIM_DATA: {
            const auto result =
                app->waveInput.receive(h, reinterpret_cast<HWAVEIN>(w), reinterpret_cast<WAVEHDR*>(l));
            if (result != MMSYSERR_NOERROR)
                app->status = L"Capture interrompue par le pilote audio.";
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        }
        case WM_DESTROY:
            app->waveInput.stop(h);
            KillTimer(h, 1);
            if (app->host) {
                app->endLiveMelody(app->mouseMelody);
                for (auto& held : app->computerMelody)
                    app->endLiveMelody(held);
                return 0;
            }
            app->closeMidi();
            app->closeMidiOutput();
            app->audio.stop();
            if (app->smoke)
                app->smokeTrace << (app->smokeFailed ? "Failed" : "Passed") << std::endl;
            PostQuitMessage(app->smokeFailed ? 2 : 0);
            return 0;
    }
    return DefWindowProcW(h, msg, w, l);
}
} // namespace
#ifdef KICKLAB_HOSTED
namespace lab {
namespace {
constexpr wchar_t hostedClass[] = L"KickLabVst3Surface";
int hostedWindows = 0;
HINSTANCE editorInstance() {
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&procedure), &module);
    return module;
}
} // namespace
void* attachHostedEditor(void* parent, HostedEditor& host, int width, int height) {
    auto app = std::make_unique<App>(&host);
    const auto instance = editorInstance();
    if (!hostedWindows) {
        WNDCLASSW type{};
        type.style = CS_DBLCLKS;
        type.hInstance = instance;
        type.lpfnWndProc = procedure;
        type.lpszClassName = hostedClass;
        type.hCursor = LoadCursor(nullptr, IDC_ARROW);
        if (!RegisterClassW(&type) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
            return nullptr;
    }
    HWND child = CreateWindowExW(0, hostedClass, L"KICK Lab VST3", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 0,
                                 0, width, height, static_cast<HWND>(parent), nullptr, instance, app.get());
    if (!child) {
        if (!hostedWindows)
            UnregisterClassW(hostedClass, instance);
        return nullptr;
    }
    app.release();
    ++hostedWindows;
    return child;
}
void detachHostedEditor(void* child) {
    auto window = static_cast<HWND>(child);
    auto* app = reinterpret_cast<App*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    DestroyWindow(window);
    delete app;
    if (--hostedWindows == 0)
        UnregisterClassW(hostedClass, editorInstance());
}
} // namespace lab
#else
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR command, int show) {
    try {
        // Use physical client dimensions on each monitor (Windows 10/11), with
        // a fallback for systems where the newer awareness API is unavailable.
        using SetDpiContext = BOOL(WINAPI*)(HANDLE);
        auto setDpi = reinterpret_cast<SetDpiContext>(
            GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDpiAwarenessContext"));
        if (!setDpi || !setDpi(reinterpret_cast<HANDLE>(static_cast<INT_PTR>(-4))))
            SetProcessDPIAware();
        App app;
        app.smoke = std::wstring(command).find(L"--smoke-test") != std::wstring::npos;
        if (app.smoke)
            app.smokeDeadline = GetTickCount64() + 8000;
        WNDCLASSW c{};
        c.style = CS_DBLCLKS;
        c.hInstance = instance;
        c.lpfnWndProc = procedure;
        c.lpszClassName = L"KickLabWindow";
        c.hCursor = LoadCursor(nullptr, IDC_ARROW);
        c.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
        RegisterClassW(&c);
        RECT r{0, 0, DesignWidth, DesignHeight};
        AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
        HWND h = CreateWindowExW(0, c.lpszClassName, L"KICK Lab " KICKLAB_VERSION, WS_OVERLAPPEDWINDOW,
                                 CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, nullptr,
                                 nullptr, instance, &app);
        if (!h)
            throw std::runtime_error("Impossible de créer la fenêtre Windows.");
        ShowWindow(h, show);
        UpdateWindow(h);
        MSG m;
        BOOL result;
        while ((result = GetMessageW(&m, nullptr, 0, 0)) > 0) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
        return result < 0 ? 1 : static_cast<int>(m.wParam);
    } catch (const std::exception& e) {
        MessageBoxW(nullptr, wide(e.what()).c_str(), L"KICK Lab", MB_OK | MB_ICONERROR);
        return 1;
    }
}

#endif
