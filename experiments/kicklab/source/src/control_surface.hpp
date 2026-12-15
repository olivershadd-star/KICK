// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstdlib>

namespace lab {

constexpr int SurfacePads = 16;
constexpr int SurfaceSteps = 16;
constexpr int SurfaceDisplays = 2;
constexpr int SurfaceQLinks = 4;
constexpr int SurfaceMidiQLinks = 16;
constexpr int SurfaceGroups = 8;
constexpr int SurfaceMidiPads = SurfaceGroups * SurfacePads;

enum class MidiCcMode {
    Absolute,
    Relative1,
    Relative65,
    Auto
};

struct MidiCcBinding {
    int channel = -1;
    int cc = -1;
    MidiCcMode mode = MidiCcMode::Absolute;
    int lastValue = -1;
    MidiCcMode detectedMode = MidiCcMode::Auto;
    int direction = 0;
    bool approachingWrap = false;
    bool wraps = false;
};

struct MidiPadBinding {
    int channel = -1;
    int note = -1;

    bool matches(int incomingChannel, int incomingNote) const {
        return channel == incomingChannel && note == incomingNote;
    }
};

using SurfacePadBindings = std::array<MidiPadBinding, SurfaceMidiPads>;

inline int midiPadInBank(const SurfacePadBindings& bindings, int bank, int channel, int note) {
    const int first = bank * SurfacePads;
    for (int pad = 0; pad < SurfacePads; ++pad)
        if (bindings[first + pad].matches(channel, note))
            return first + pad;
    return -1;
}

inline void learnMidiPad(SurfacePadBindings& bindings, int index, int channel, int note) {
    const int first = (index / SurfacePads) * SurfacePads;
    for (int pad = first; pad < first + SurfacePads; ++pad)
        if (bindings[pad].matches(channel, note))
            bindings[pad] = {};
    bindings[index] = {channel, note};
}

// Only an unambiguous note can identify a different hardware pad page.
inline int inferMidiPadBank(const SurfacePadBindings& bindings, int channel, int note) {
    int matched = -1;
    for (int bank = 0; bank < SurfaceGroups; ++bank) {
        const int pad = midiPadInBank(bindings, bank, channel, note);
        if (pad < 0)
            continue;
        if (matched >= 0)
            return -1;
        matched = pad;
    }
    return matched;
}

enum class MidiMessageKind {
    None,
    Note,
    ControlChange,
    PitchBend
};
enum class MidiButtonMode {
    Momentary = 0,
    Toggle = 1,
    Gate = 2
};

enum class MidiCommandTarget {
    PlayPause,
    Stop,
    Shift,
    Enter,
    Up,
    Down,
    Left,
    Right,
    ScreenA,
    ScreenB,
    Turn,
    Back,
    Soft1,
    Soft2,
    Soft3,
    Soft4,
    Soft5,
    Soft6,
    Soft7,
    Soft8,
    GroupA,
    GroupB,
    GroupC,
    GroupD,
    GroupE,
    GroupF,
    GroupG,
    GroupH,
    PadMode,
    Keyboard,
    Chords,
    Step,
    Restart,
    Erase,
    Tap,
    Follow,
    Record,
    FixedVelocity,
    Scene,
    Pattern,
    Events,
    Variation,
    Duplicate,
    Select,
    Solo,
    Mute,
    Volume,
    Swing,
    Tempo,
    NoteRepeat,
    Lock,
    Pitch,
    Mod,
    Perform,
    Notes,
    Channel,
    Plugin,
    Ideas,
    Mixer,
    Browser,
    Sampling,
    FileSave,
    Settings,
    Auto,
    Macro,
    // Maschine+ exposes a second control page with distinct MIDI messages.
    // Appending these targets preserves every KICKMIDI 4 command index.
    Soft9,
    Soft10,
    Soft11,
    Soft12,
    Soft13,
    Soft14,
    Soft15,
    Soft16,
    Slide,
    Copy,
    Paste,
    Count
};

constexpr int MidiCommandCount = static_cast<int>(MidiCommandTarget::Count);

// Maschine's Controller Editor can configure a button as a real toggle: one
// physical press sends 0, the next sends 127, with no separate release
// message.  Both transitions are therefore command presses.  Keep this tiny
// decoder independent from WinMM so its behaviour stays covered on Linux CI.
inline bool midiToggleButtonPress(int previous, int value) {
    value = std::clamp(value, 0, 127);
    return previous < 0 || value != std::clamp(previous, 0, 127);
}

inline bool midiCommandUsesGate(MidiCommandTarget target) {
    return target == MidiCommandTarget::Shift || target == MidiCommandTarget::Select;
}

struct MidiCommandBinding {
    MidiMessageKind kind = MidiMessageKind::None;
    int channel = -1;
    int number = -1;
    MidiCcMode mode = MidiCcMode::Absolute;
    MidiButtonMode buttonMode = MidiButtonMode::Toggle;
    int lastValue = -1;
};

inline MidiButtonMode midiDefaultButtonMode(MidiCommandTarget target) {
    return midiCommandUsesGate(target) ? MidiButtonMode::Gate : MidiButtonMode::Toggle;
}

inline bool midiCommandTransition(MidiButtonMode mode, int previous, int value, bool& pressed) {
    value = std::clamp(value, 0, 127);
    pressed = value > 0;
    if (mode == MidiButtonMode::Toggle)
        return previous < 0 || value != std::clamp(previous, 0, 127);
    return previous < 0 ? pressed : pressed != (previous > 0);
}

inline int midiCcDelta(MidiCcMode mode, int value) {
    value = std::clamp(value, 0, 127);
    if (mode == MidiCcMode::Absolute)
        return 0;
    int delta = mode == MidiCcMode::Relative1
                    ? (value == 0 || value == 64 ? 0 : (value < 64 ? value : value - 128))
                    : value - 64;
    return std::clamp(delta, -16, 16);
}

inline int midiAbsoluteDelta(int previous, int value) {
    if (previous < 0)
        return 0;
    // Maschine's controller template exposes the 4D encoder as a bounded
    // absolute value. It keeps sending 0 or 127 for further physical ticks at
    // the end stops, so keep navigating instead of becoming unresponsive.
    if (value == previous && value == 0)
        return -1;
    if (value == previous && value == 127)
        return 1;
    return std::clamp(value - previous, -16, 16);
}

// Maschine templates commonly emit either 1/127 or 65/63 for one encoder
// tick. Decode both conventions before falling back to the selected mode.
inline int midiEncoderDelta(MidiCcMode mode, int previous, int value) {
    value = std::clamp(value, 0, 127);
    if (mode == MidiCcMode::Absolute)
        return midiAbsoluteDelta(previous, value);
    if (value == 1 || value == 65)
        return 1;
    if (value == 127 || value == 63)
        return -1;
    return midiCcDelta(mode, value);
}

// Endless display knobs can send fixed relative bytes or an absolute stream
// depending on the Controller Editor template. Decode per knob, independently
// of the main encoder and of the absolute LPD8 potentiometers.
inline int midiDisplayKnobDelta(MidiCcBinding& binding, int value) {
    value = std::clamp(value, 0, 127);
    const int previous = binding.lastValue;
    binding.lastValue = value;
    if (binding.mode == MidiCcMode::Relative1 || binding.mode == MidiCcMode::Relative65)
        return midiCcDelta(binding.mode, value);
    if (binding.mode == MidiCcMode::Auto) {
        const auto signedTick = [](int cc) {
            return cc == 1 || cc == 127;
        };
        const auto centeredTick = [](int cc) {
            return cc == 63 || cc == 65;
        };
        auto& detected = binding.detectedMode;
        if (detected == MidiCcMode::Auto) {
            if (signedTick(previous) && signedTick(value))
                detected = MidiCcMode::Relative1;
            else if (centeredTick(previous) && centeredTick(value))
                detected = MidiCcMode::Relative65;
            else if (value == 64 && (previous < 0 || centeredTick(previous)))
                return 0;
            else if (!(previous == 64 && centeredTick(value)) &&
                     ((previous >= 0 && std::abs(value - previous) == 1) ||
                      (!signedTick(value) && !centeredTick(value))))
                detected = MidiCcMode::Absolute;
        }
        // A continuous sweep can start near a relative code. Once it leaves
        // that range, follow the actual direction of the stream.
        if (detected == MidiCcMode::Relative1 && (value > 16 && value < 112))
            detected = MidiCcMode::Absolute;
        if (detected == MidiCcMode::Relative65 && (value < 48 || value > 80))
            detected = MidiCcMode::Absolute;
        if (detected == MidiCcMode::Relative1 || detected == MidiCcMode::Relative65)
            return midiCcDelta(detected, value);
    }

    if (previous < 0)
        return 0;
    int delta = midiAbsoluteDelta(previous, value);
    const int wrapDelta = value - previous + (value < previous ? 128 : -128);
    const int wrapDirection = wrapDelta > 0 ? 1 : -1;
    // A large CC jump alone does not establish that the encoder wraps. The
    // first crossing must continue a fine movement towards the old endpoint.
    if (std::abs(wrapDelta) <= 4 &&
        (binding.wraps || (binding.approachingWrap && binding.direction == wrapDirection))) {
        delta = wrapDelta;
        binding.wraps = true;
    }
    const int direction = (delta > 0) - (delta < 0);
    if (direction) {
        binding.direction = direction;
        binding.approachingWrap = std::abs(value - previous) <= 3;
    }
    return direction;
}

inline int maschineTemplateKnob(int cc) {
    if (cc >= 70 && cc <= 77)
        return cc - 70;
    if (cc >= 108 && cc <= 115)
        return 8 + cc - 108;
    return -1;
}

inline int maschineTemplateSoftButton(int cc) {
    if (cc >= 22 && cc <= 29)
        return cc - 22;
    if (cc >= 60 && cc <= 63)
        return 8 + cc - 60;
    if (cc >= 66 && cc <= 69)
        return 12 + cc - 66;
    return -1;
}

// Logical KICK commands. Windows mouse, keyboard and MIDI adapters all emit
// these events instead of talking directly to the audio engine.
enum class SurfaceAction {
    PadPress,
    StepToggle,
    PlayPause,
    Stop,
    TempoDelta,
    CenterTurn,
    CenterPush,
    CenterUp,
    CenterDown,
    CenterLeft,
    CenterRight,
    QLinkTurn,
    QLinkSet,
    FocusNext,
    PagePrevious,
    PageNext,
    Shift,
    Back,
    Copy,
    Paste,
    Erase
};

struct SurfaceEvent {
    SurfaceAction action = SurfaceAction::PadPress;
    int index = 0;
    int value = 0;
    int display = 0;
    bool pressed = true;
};

enum class DisplayModule {
    Menu,
    Sample,
    Inserts,
    Browser,
    Mixer,
    TrackMute,
    PadMixer,
    PadMute,
    Sequencer,
    PadPerform,
    Chords,
    NextSequence,
    Programs,
    Keygroups,
    Events,
    ListEdit,
    ColorEditor,
    EditOperations,
    Song,
    Tempo,
    MidiControl,
    Macros,
    NoteRepeat,
    FixedVelocity,
    Swing,
    Variation,
    Looper,
    Sampler,
    MidiProgram,
    AudioTimeline,
    QLinks,
    Routing,
    Metronome,
    LoopPoints,
    LpdPage,
    Volume,
    LpdMidiControl,
    PadOverview,
    InsertPads,
    InsertCatalog,
    Settings,
    MacroMotion
};

// A display is only a view onto the shared engine state. Two bindings can show
// different pages of one effect, or two entirely different modules, without
// creating duplicate effects or audio processors.
struct DisplayBinding {
    DisplayModule module = DisplayModule::Menu;
    int pad = 0;
    int slot = 0;
    int page = 0;
    bool followsSelectedPad = true;

    int parameterForKnob(int knob) const {
        return knob >= 0 && knob < SurfaceQLinks ? page * SurfaceQLinks + knob : -1;
    }
};

class SurfaceState {
public:
    SurfaceState() {
        displays[0] = {DisplayModule::Menu, 0, 0, 0, true};
        displays[1] = {DisplayModule::Menu, 0, 0, 0, true};
    }

    int selectedPad = 0;
    // Each Windows display keeps its own cursor. Changing the keyboard focus
    // must not move or reset the other display's selection.
    std::array<int, SurfaceDisplays> menuSelections{0, 0};
    int focusedDisplay = 0;
    bool shift = false;
    std::array<DisplayBinding, SurfaceDisplays> displays{};

    void selectPad(int pad) {
        selectedPad = std::clamp(pad, 0, SurfacePads - 1);
        for (auto& binding : displays)
            if (binding.followsSelectedPad)
                binding.pad = selectedPad;
    }

    void bindDisplayToSelectedPad(int display, DisplayModule module) {
        bindDisplay(display, module, selectedPad, 0, 0, true);
    }

    void openSection(DisplayModule left, DisplayModule right, int focus = 0) {
        bindDisplay(0, left);
        bindDisplay(1, right);
        focusDisplay(focus);
    }

    // Every screen declares its complete binding when it opens.  This avoids
    // inheriting a stale pad-follow policy, slot or page from the module that
    // previously occupied the same physical display.
    void bindDisplay(int display, DisplayModule module, int pad = 0, int slot = 0, int page = 0,
                     bool followsSelectedPad = false) {
        displays[std::clamp(display, 0, SurfaceDisplays - 1)] = {module, std::clamp(pad, 0, SurfacePads - 1),
                                                                 std::max(0, slot), std::max(0, page),
                                                                 followsSelectedPad};
    }

    void focusDisplay(int display) { focusedDisplay = std::clamp(display, 0, SurfaceDisplays - 1); }

    void setDisplayPage(int display, int page) {
        displays[std::clamp(display, 0, SurfaceDisplays - 1)].page = std::max(0, page);
    }
};

} // namespace lab
