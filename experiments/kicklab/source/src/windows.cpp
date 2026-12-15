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
    bool hostTransport() const { return host && host->followsHost(); }
    bool allowTransport() {
        if (!hostTransport())
            return true;
        status =
            L"Transport hôte actif · utilise Play et Stop dans le DAW, ou désactive le suivi dans Settings.";
        return false;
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

    static constexpr UINT MidiDisableAll = 500, MidiFirstDevice = 501;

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
    static constexpr int InteractionSmokeSteps = 48;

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

    // Code de la façade, rangé par thème (voir AGENTS.md à la racine du dépôt).
#include "app_smoke_tests.inc"
#include "midi_lpd8.inc"
#include "ui_midi_control.inc"
#include "midi_input.inc"
#include "ui_browser.inc"
#include "ui_mixer.inc"
#include "ui_effects.inc"
#include "ui_macros.inc"
#include "ui_programs.inc"
#include "ui_pad_edit.inc"
#include "ui_sequencer.inc"
#include "ui_performance.inc"
#include "ui_settings.inc"
#include "app_project.inc"
#include "ui_maschine_panel.inc"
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
