// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <array>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include <utility>
#include <iosfwd>

namespace lab {
constexpr int Pads = 16, Groups = 8, Programs = 16, PadLayers = 4, PadColors = 18, Steps = 16, Block = 256,
              Rate = 48000, InsertSlots = 4, InsertParameters = 16;
constexpr float MasterCeiling = 0.89125094f; // -1 dBFS sample-peak ceiling.
constexpr int Sequences = 16, LegacyBars = 4, MaxBars = 100, MaxSequenceSteps = Steps * MaxBars,
              MaxSongSteps = 32;
constexpr int AutomationUnset = -1, AutomationResolution = 1000, MaxEffectAutomationLanes = 32;
constexpr int TimingOffsetLimit = 50; // Percent of the adjacent grid interval.
constexpr int SendBuses = 4;
constexpr int MaxCaptureBars = 16;
enum class ProgramType {
    Drum = 0,
    Keygroup = 1,
    Clip = 2,
    Midi = 3,
    Audio = 4
};
enum class EmptyPadColorMode {
    Off = 0,
    Dim = 1
};
enum class PadOffColorMode {
    Off = 0,
    Dim = 1
};
enum class PadOnColorMode {
    Off = 0,
    Velocity = 1,
    Full = 2
};
enum class SamplePlayType {
    OneShot = 0,
    NoteOff = 1,
    NoteOn = 2
};
enum class LayerPlayType {
    Cycle = 0,
    Velocity = 1,
    Random = 2
};
struct KeyZone {
    int root = 60, low = 0, high = 127;
};
struct TrackData {
    std::string name;
    ProgramType program = ProgramType::Drum;
    int sourcePad = 0;
    double level = 1;
    double pan = 0;
    bool mute = false;
    bool solo = false;
    bool armed = false;
    std::array<double, SendBuses> sends{};
    int programOverride = -1; // -1 inherits the sequence Program and pad number.
};
// Values 1 and 2 are kept stable for KICKLAB 3 projects written by 0.2.3.
enum class InsertEffect {
    None = 0,
    Lowpass = 1,
    PurestDrive = 2,
    Highpass = 3,
    Isolator = 4,
    Tube2 = 5,
    Mojo = 6,
    DrumSlam = 7,
    ButterComp2 = 8,
    SoftGate = 9,
    Chorus = 10,
    StarChild = 11,
    Reverb = 12,
    Loud = 13,
    Mackity = 14,
    Baxandall2 = 15,
    Biquad2 = 16,
    Pressure5 = 17,
    Pop2 = 18,
    AutoPan = 19,
    ChorusEnsemble = 20,
    PurestEcho = 21,
    TapeDelay2 = 22,
    Chamber2 = 23,
    Galactic = 24,
    DeRez2 = 25,
    BitGlitter = 26,
    PurestGain = 27,
    EveryTrim = 28,
    GlitchShifter = 29,
    TremoSquare = 30,
    Fracture = 31,
#define KICK_EFFECT(name, category, tail) name,
#include "airwindows_catalog.inc"
#undef KICK_EFFECT
    Count
};
enum class QLinkParameter {
    None,
    Master,
    TrackLevel,
    TrackPan,
    PadGain,
    PadPan,
    Pitch,
    Attack,
    Decay,
    Sustain,
    Release,
    Insert
};
inline constexpr int CustomQLinks = 16;
struct QLinkTarget {
    QLinkParameter parameter = QLinkParameter::None;
    int pad = 0, slot = 0, control = 0;
    InsertEffect effect = InsertEffect::None;
};
enum class MacroWave {
    Off,
    Sine,
    Triangle,
    Square,
    Saw
};
struct MacroMotion {
    double value = -1., rate = 1., depth = 0., curve = 0.;
    MacroWave wave = MacroWave::Off;
};
enum class MasterControl {
    InputGain,
    Low,
    Mid,
    MidFrequency,
    High,
    Threshold,
    Ratio,
    Attack,
    Release,
    LimiterGain,
    Ceiling,
    LimiterRelease,
    Count
};
enum class MasterStage {
    Gain,
    Eq,
    Compressor,
    Limiter,
    Count
};
struct MasterSettings {
    std::array<double, int(MasterControl::Count)> values{.5, .5, .5, .5, .5, .5, .25, .25, .35, .5, .85, .35};
    std::array<bool, int(MasterStage::Count)> enabled{};
    bool isDefault() const {
        const MasterSettings defaults;
        return values == defaults.values && enabled == defaults.enabled;
    }
};
struct PerformanceScene {
    std::array<double, CustomQLinks> values;
    PerformanceScene() { values.fill(-1.); }
    bool hasValues() const {
        return std::any_of(values.begin(), values.end(), [](double value) { return value >= 0.; });
    }
};
double masterControlUnits(MasterControl control, double normalized);
struct ProgramInfo {
    std::string name;
    ProgramType type = ProgramType::Drum;
    bool used = false;
    EmptyPadColorMode emptyPadColor = EmptyPadColorMode::Off;
    PadOffColorMode padOffColor = PadOffColorMode::Dim;
    PadOnColorMode padOnColor = PadOnColorMode::Velocity;
    // Older projects used the Keygroup type for single-pad transposition.
    bool keyZones = false;
    int clipLaunchDivision = 4; // 0 immediate, 1 bar, 4 beat, 16 step
    int midiChannel = 1, midiFirstNote = 36;
    bool customQLinks = false;
    std::array<QLinkTarget, CustomQLinks> qLinks{};
};
struct InsertState {
    InsertEffect effect = InsertEffect::None;
    bool bypass = false;
    std::array<double, InsertParameters> parameters{};
};
struct SendReturn {
    double level = 1.;
    std::array<InsertState, InsertSlots> inserts{};
    bool active() const {
        return std::any_of(inserts.begin(), inserts.end(), [](const auto& insert) {
            return insert.effect != InsertEffect::None && !insert.bypass;
        });
    }
};
struct InsertEffectInfo {
    InsertEffect effect;
    const char* name;
    const char* category;
    int parameterCount;
    std::array<const char*, InsertParameters> parameterNames;
    std::array<double, InsertParameters> defaults;
    int tailBlocks;
};
inline constexpr std::size_t InsertEffectCount = static_cast<int>(InsertEffect::Count) - 1;
const std::array<InsertEffectInfo, InsertEffectCount>& insertEffectCatalog();
InsertState defaultInsertState(InsertEffect effect);
struct EnvelopeSettings {
    double attack = 0, hold = 0, decay = .25, sustain = 0, release = .1;
};
enum class VoiceFilter {
    Off,
    LowPass,
    HighPass,
    BandPass
};
struct PadEdit {
    double start = 0, end = 1, gain = 1, semitones = 0, fadeMs = 2;
    // Program-level mixer values. These belong to the pad sound, independently
    // of the sequence Track Mixer.
    double pan = 0;
    bool mute = false;
    double attack = 0, decay = 0, sustain = 1, release = 0;
    double hold = 0;
    EnvelopeSettings pitchEnvelope, filterEnvelope;
    double pitchDepth = 0, filterDepth = 0;
    VoiceFilter voiceFilter = VoiceFilter::Off;
    double cutoffHz = 8000, resonance = 0;
    // Loop Sync changes playback speed so a loop recorded at sourceBpm follows
    // the project tempo. It remains opt-in for ordinary one-shots.
    bool loopSync = false;
    double sourceBpm = 120;
    bool warp = false;
    int lfoShape = 0; // 0 off, 1 sine, 2 triangle, 3 square, 4 saw.
    double lfoRate = 1, lfoPitch = 0, lfoFilter = 0, lfoLevel = 0, lfoPan = 0;
    SamplePlayType samplePlay = SamplePlayType::OneShot;
    LayerPlayType layerPlay = LayerPlayType::Velocity;
    int chokeGroup = -1;
    int color = 0;
    bool insertsBypass = false;
    std::array<InsertState, InsertSlots> inserts{};
    PadEdit() {
        inserts[0] = defaultInsertState(InsertEffect::Lowpass);
        inserts[0].bypass = true;
        inserts[1] = defaultInsertState(InsertEffect::PurestDrive);
        inserts[1].bypass = true;
    }
};
struct PadLayerInfo {
    std::string name = "Vide", path;
    double duration = 0;
    int velocityStart = 1, velocityEnd = 127;
    bool reverse = false, loaded = false;
};
struct StepEvent {
    int velocity = 127;
    int probability = 100;
    int ratchet = 1;
    int length = 1;
    int timingOffset = 0;
    bool operator==(const StepEvent& other) const {
        return velocity == other.velocity && probability == other.probability && ratchet == other.ratchet &&
               length == other.length && timingOffset == other.timingOffset;
    }
};
inline constexpr int MelodyPolyphony = 8;
inline constexpr int PadChordVoices = 4;
using MelodyNotes = std::array<int, PadChordVoices>;
inline constexpr MelodyNotes NoMelodyNotes = {-1, -1, -1, -1};
enum class ChordBank {
    Free,
    Degrees,
    Progressions
};
struct ChordSettings {
    ChordBank bank = ChordBank::Free;
    int tonic = 60;
    bool minor = false, sevenths = false;
    bool isDefault() const { return bank == ChordBank::Free && tonic == 60 && !minor && !sevenths; }
};
struct HarmonyNote {
    int step = 0, note = 0;
    StepEvent event;
};
struct LiveMelodyNote {
    uint64_t id = 0;
    int pad = -1, sequence = -1, step = -1;
    explicit operator bool() const { return id != 0; }
};
struct HostedNote {
    int pad = -1;
    LiveMelodyNote melody;
};
enum class TrackAutomationParameter {
    Level = 0,
    Pan = 1
};
enum class LoopCaptureState {
    Empty,
    Armed,
    Recording,
    Ready
};
enum class MetronomeMode {
    Off,
    Play,
    Record,
    Both
};
struct MetronomeSettings {
    MetronomeMode mode = MetronomeMode::Off;
    int division = 0; // 0 follows the beat in the current time signature.
    int countInBars = 0;
    double level = .35;
    bool isDefault() const {
        return mode == MetronomeMode::Off && division == 0 && countInBars == 0 && level == .35;
    }
};
struct LoopCaptureInfo {
    LoopCaptureState state = LoopCaptureState::Empty;
    int frames = 0, total = 0;
    bool canUndo = false, canRedo = false;
};
enum class SampleEditAction {
    KeepRegion,
    Reverse,
    FadeIn,
    FadeOut,
    DeleteRegion,
    Silence,
    Normalize,
    StereoToMono,
    StretchToTempo
};
enum class SampleSplitMode {
    Equal,
    Beat,
    Threshold
};

// Snapshots share the populated part of each lane. Only a writer detaches it.
// The render path reads existing storage or the lane's default value.
template <class T, int Default = 0> class StepLane {
public:
    int size() const { return data ? int(data->size()) : 0; }
    const T& operator[](int step) const { return step >= 0 && step < size() ? (*data)[step] : emptyValue; }
    T& entry(int step) {
        if (!data)
            data = std::make_shared<std::vector<T>>();
        else if (!data.unique())
            data = std::make_shared<std::vector<T>>(*data);
        if (step >= size())
            data->resize(step + 1, emptyValue);
        return (*data)[step];
    }
    const T& entry(int step) const { return (*this)[step]; }
    void set(int step, T value) {
        if ((*this)[step] == value)
            return;
        entry(step) = value;
    }
    void clear() { data.reset(); }

private:
    static inline const T emptyValue = []() {
        if constexpr (Default != 0)
            return T(Default);
        else
            return T{};
    }();
    std::shared_ptr<std::vector<T>> data;
};

class AutomationPoints {
public:
    int operator[](int step) const {
        if (!data)
            return AutomationUnset;
        const auto point = lowerBound(*data, step);
        return point != data->end() && point->step == step ? point->value : AutomationUnset;
    }
    void set(int step, int value) {
        if ((*this)[step] == value)
            return;
        if (!data)
            data = std::make_shared<std::vector<Point>>();
        else if (!data.unique())
            data = std::make_shared<std::vector<Point>>(*data);
        auto point = lowerBound(*data, step);
        if (point != data->end() && point->step == step) {
            if (value == AutomationUnset)
                data->erase(point);
            else
                point->value = value;
        } else
            data->insert(point, {step, value});
    }
    int count() const { return data ? int(data->size()) : 0; }
    int extent() const { return count() ? data->back().step + 1 : 0; }
    void clear() { data.reset(); }
    int held(int step, int limit, int stepsPerBar) const {
        if (!count())
            return AutomationUnset;
        const auto first = data->cbegin();
        const auto split = lowerBound(std::as_const(*data), step + 1);
        const auto end = lowerBound(std::as_const(*data), limit);
        const auto findActive = [&](auto from, auto until) {
            while (until != from) {
                --until;
                if (until->step % Steps < stepsPerBar)
                    return until->value;
            }
            return AutomationUnset;
        };
        const auto previous = findActive(first, split);
        return previous != AutomationUnset ? previous : findActive(split, end);
    }

private:
    struct Point {
        int step, value;
    };
    template <class Points> static auto lowerBound(Points& points, int step) -> decltype(points.begin()) {
        return std::lower_bound(points.begin(), points.end(), step,
                                [](const Point& point, int target) { return point.step < target; });
    }
    std::shared_ptr<std::vector<Point>> data;
};

struct TrackAutomation {
    // -1 means that no point exists at this step. Values use a fixed 0..1000
    // range so projects are deterministic and the audio thread never needs to
    // allocate while reading automation.
    AutomationPoints level, pan;
};
struct EffectAutomationLane {
    // Sparse sequence-local lane.  Thirty-two simultaneous automated FX
    // parameters are enough for a performance while keeping Snapshot small
    // and deterministic (the audio thread never allocates).
    int pad = -1, slot = 0, parameter = 0;
    AutomationPoints values;
};
enum class PerformanceMode {
    Drum = 0,
    Chromatic = 1,
    Major = 2,
    Minor = 3
};
struct TimeSignature {
    int numerator = 4, denominator = 4;
    constexpr int stepsPerBeat() const {
        int subdivisions = 16 / denominator;
        while (numerator * subdivisions > Steps)
            subdivisions /= 2;
        return subdivisions;
    }
    constexpr int stepsPerBar() const { return numerator * stepsPerBeat(); }
    double quarterNotes() const { return 4. * numerator / denominator; }
};
inline constexpr std::array<TimeSignature, 13> TimeSignatures{{{4, 4},
                                                               {2, 4},
                                                               {3, 4},
                                                               {5, 4},
                                                               {6, 4},
                                                               {7, 4},
                                                               {3, 8},
                                                               {5, 8},
                                                               {6, 8},
                                                               {7, 8},
                                                               {9, 8},
                                                               {11, 8},
                                                               {12, 8}}};
inline constexpr int MaxAudioRegions = 32;
struct AudioRegion {
    int pad = 0, step = 0, length = 1;
    double offset = 0, level = 1;
};
struct MelodyLane {
    StepLane<int, -1> melody;
    StepLane<StepEvent> melodyEvents;
    // Additional notes in the same step, sorted by step.
    std::vector<HarmonyNote> harmony;
    auto harmonyAt(int step) {
        return std::lower_bound(harmony.begin(), harmony.end(), step,
                                [](const HarmonyNote& note, int target) { return note.step < target; });
    }
    auto harmonyAt(int step) const {
        return std::lower_bound(harmony.begin(), harmony.end(), step,
                                [](const HarmonyNote& note, int target) { return note.step < target; });
    }
    template <class Visit> void forMelodyNotes(int step, Visit visit) const {
        if (melody[step] >= 0)
            visit(melody[step], melodyEvents[step]);
        for (auto it = harmonyAt(step); it != harmony.end() && it->step == step; ++it)
            visit(it->note, it->event);
    }
    template <class Lane>
    static auto findMelodyEvent(Lane& sequence, int step,
                                int note) -> decltype(&sequence.melodyEvents.entry(step)) {
        if (sequence.melody[step] >= 0 && (note < 0 || sequence.melody[step] == note))
            return &sequence.melodyEvents.entry(step);
        for (auto it = sequence.harmonyAt(step); it != sequence.harmony.end() && it->step == step; ++it)
            if (it->note == note)
                return &it->event;
        return nullptr;
    }
    StepEvent* melodyEvent(int step, int note) { return findMelodyEvent(*this, step, note); }
    const StepEvent* melodyEvent(int step, int note) const { return findMelodyEvent(*this, step, note); }
    bool putMelodyNote(int step, int note, StepEvent event) {
        if (auto* existing = melodyEvent(step, note)) {
            *existing = event;
            return true;
        }
        if (melody[step] < 0) {
            melody.set(step, note);
            melodyEvents.set(step, event);
            return true;
        }
        const auto next = harmonyAt(step + 1);
        if (next - harmonyAt(step) >= MelodyPolyphony - 1)
            return false;
        harmony.insert(next, {step, note, event});
        return true;
    }
    bool removeMelodyNote(int step, int note) {
        auto it = harmonyAt(step);
        if (melody[step] >= 0 && (note < 0 || melody[step] == note)) {
            if (it != harmony.end() && it->step == step) {
                melody.set(step, it->note);
                melodyEvents.set(step, it->event);
                harmony.erase(it);
            } else {
                melody.set(step, -1);
                melodyEvents.set(step, {});
            }
            return true;
        }
        for (; it != harmony.end() && it->step == step; ++it) {
            if (it->note == note) {
                harmony.erase(it);
                return true;
            }
        }
        return false;
    }
    int clear(int first, int end) {
        const auto firstNote = harmonyAt(first), lastNote = harmonyAt(end);
        int count = int(lastNote - firstNote);
        harmony.erase(firstNote, lastNote);
        for (int step = first; step < end; ++step) {
            if (melody[step] >= 0)
                ++count;
            melody.set(step, -1);
            melodyEvents.set(step, {});
        }
        return count;
    }
    void copyBarFrom(const MelodyLane& source, int first, int destination) {
        if (this == &source && first == destination)
            return;
        std::vector<HarmonyNote> extra(source.harmonyAt(first), source.harmonyAt(first + Steps));
        for (auto& note : extra)
            note.step += destination - first;
        const auto startNotes = harmonyAt(destination);
        const auto endNotes = harmonyAt(destination + Steps);
        const auto insertion = harmony.erase(startNotes, endNotes);
        harmony.insert(insertion, extra.begin(), extra.end());
        for (int step = 0; step < Steps; ++step) {
            melody.set(destination + step, source.melody[first + step]);
            melodyEvents.set(destination + step, source.melodyEvents[first + step]);
        }
    }
};
struct TrackMelodyLane {
    int track = 0;
    MelodyLane notes;
};
struct SequenceData : MelodyLane {
    std::string name;
    // A pattern contains events only. Its sounds and pad settings live in the
    // independently reusable Program referenced here.
    int program = 0;
    int bars = 1;
    int loopFirst = 0, loopEnd = 0; // 0 end means the whole pattern. Otherwise end is exclusive.
    int swing = 50;
    double localTempo = 0; // zero follows the project tempo
    int signature = 0;
    std::array<double, MaxBars> barTempos{}; // a marker takes effect from its bar
    PerformanceMode mode = PerformanceMode::Drum;
    int sourcePad = 12;
    int rootNote = 48;
    ChordSettings chords;
    std::array<StepLane<uint8_t>, Pads> drum{};
    std::array<StepLane<StepEvent>, Pads> drumEvents{};
    // A project made before KICKLAB 28 keeps the base MelodyLane. Additional
    // lanes only allocate storage when a track is explicitly edited.
    int editMelodyTrack = -1;
    std::vector<TrackMelodyLane> trackMelodies;
    std::vector<AudioRegion> audioRegions;
    std::array<TrackData, Pads> tracks{};
    std::array<TrackAutomation, Pads> trackAutomation{};
    std::array<EffectAutomationLane, MaxEffectAutomationLanes> effectAutomation{};
    std::array<AutomationPoints, CustomQLinks> macroAutomation{};
    SequenceData() {
        for (int track = 0; track < Pads; ++track) {
            tracks[track].name = "Track " + std::to_string(track + 1);
            tracks[track].sourcePad = track;
        }
    }
    TimeSignature meter() const { return TimeSignatures[signature]; }
    int firstPlaybackBar(bool song = false) const { return !song && loopEnd ? loopFirst : 0; }
    int endPlaybackBar(bool song = false) const { return !song && loopEnd ? loopEnd : bars; }
    bool activeStep(int step) const {
        return step >= 0 && step < bars * Steps && step % Steps < meter().stepsPerBar();
    }
    const MelodyLane* melodyLane(int track) const {
        if (track < 0)
            return this;
        const auto found = std::find_if(trackMelodies.begin(), trackMelodies.end(),
                                        [&](const auto& lane) { return lane.track == track; });
        return found == trackMelodies.end() ? nullptr : &found->notes;
    }
    MelodyLane* melodyLane(int track) {
        return const_cast<MelodyLane*>(std::as_const(*this).melodyLane(track));
    }
    MelodyLane& ensureMelodyLane(int track) {
        if (auto* lane = melodyLane(track))
            return *lane;
        return trackMelodies.emplace_back(TrackMelodyLane{track, {}}).notes;
    }
    const MelodyLane& editMelody() const {
        if (auto* lane = melodyLane(editMelodyTrack))
            return *lane;
        return *this;
    }
    MelodyLane& editMelody() { return ensureMelodyLane(editMelodyTrack); }
    int melodySourceTrack() const { return editMelodyTrack < 0 ? sourcePad : editMelodyTrack; }
    int storedBars() const {
        int extent = std::max({bars * Steps, melody.size(), melodyEvents.size()});
        for (int track = 0; track < Pads; ++track)
            extent = std::max({extent, drum[track].size(), drumEvents[track].size(),
                               trackAutomation[track].level.extent(), trackAutomation[track].pan.extent()});
        for (const auto& lane : effectAutomation)
            extent = std::max(extent, lane.values.extent());
        for (const auto& lane : macroAutomation)
            extent = std::max(extent, lane.extent());
        for (const auto& lane : trackMelodies)
            extent = std::max({extent, lane.notes.melody.size(), lane.notes.melodyEvents.size()});
        for (const auto& region : audioRegions)
            extent = std::max({extent, region.step + 1, region.length});
        for (int bar = MaxBars - 1; bar >= 0; --bar) {
            if (barTempos[bar] == 0)
                continue;
            extent = std::max(extent, (bar + 1) * Steps);
            break;
        }
        return (extent + Steps - 1) / Steps;
    }
};
struct SongStep {
    int sequence = 0;
    int repeats = 1;
};
struct BlockSlide {
    std::array<int, 2> blocks{0, 1};
    double position = 0.;
    bool enabled = false;
};
enum class EditScope {
    Kit,
    Pad,
    Sequence,
    Bar,
    Track,
    Note,
    Inserts,
    Insert,
    Macro
};
struct EditTarget {
    EditScope scope = EditScope::Kit;
    int sequence = 0;
    int pad = 0;
    int track = 0;
    int bar = 0;
    int step = 0;
    int note = -1;
    int slot = 0;
};
MelodyNotes chordForPad(const SequenceData& sequence, int pad, int playedNote = -1);
int sequencerNote(const SequenceData& sequence, int pad);
const char* insertEffectName(InsertEffect effect);
int insertParameterCount(InsertEffect effect);
const char* insertParameterName(InsertEffect effect, int parameter);
struct Snapshot {
    std::array<std::string, Pads> names{}, paths{};
    // Projection of the selected sequence and visible bar for the Windows grid.
    std::array<std::array<bool, Steps>, Pads> pattern{};
    std::array<int, Steps> melody{};
    std::array<SequenceData, Sequences> sequences{};
    std::array<ProgramInfo, Programs> programs{};
    std::array<SendReturn, SendBuses> returns{};
    MasterSettings masterFx;
    std::array<QLinkTarget, CustomQLinks> performanceMacros{};
    std::array<MacroMotion, CustomQLinks> macroMotion{};
    std::array<PerformanceScene, 2> performanceScenes{};
    double sceneBlend = 0.;
    BlockSlide blockSlide;
    MetronomeSettings metronome;
    int countInBeats = 0;
    std::array<SongStep, MaxSongSteps> song{};
    std::array<std::vector<float>, Pads> waveforms{};
    std::array<std::array<PadLayerInfo, PadLayers>, Pads> layers{};
    std::array<KeyZone, Pads> keyZones{};
    std::array<bool, Pads> active{};
    std::array<bool, Pads> queuedClips{};
    std::array<PadEdit, Pads> edits{};
    std::array<double, Pads> durations{}, progress{};
    std::array<float, Pads> trackPeaks{}, trackMeters{};
    double tempo = 120, volume = .65;
    double hostTempo = 0; // Transient override, never written to a KICK Lab project.
    bool playing = false, songPlaying = false, noteRepeat = false, arpeggiator = false;
    int repeatDivision = 16;
    int step = -1, playBar = 0, viewBar = 0, sequence = 0, queuedSequence = -1, group = 0, queuedGroup = -1;
    int program = 0, queuedProgram = -1;
    int selectedTrack = 0;
    int songLength = 0, songPosition = -1, songRepeat = 0;
    // mixPeak is the summed floating-point bus before the Master fader;
    // preLimiterPeak is after that fader; peak is the final limited output.
    float mixPeak = 0, peak = 0, preLimiterPeak = 0, limiterReductionDb = 0;
    float compressorReductionDb = 0, masterLimiterReductionDb = 0;
    double playbackTempo(int index) const {
        return sequences[index].localTempo > 0 ? sequences[index].localTempo : tempo;
    }
    double playbackTempo() const { return hostTempo > 0 ? hostTempo : playbackTempo(sequence); }
    double tempoAtBar(int index, int bar) const {
        if (hostTempo > 0)
            return hostTempo;
        for (int i = bar; i >= 0; --i)
            if (sequences[index].barTempos[i] > 0)
                return sequences[index].barTempos[i];
        return playbackTempo(index);
    }
    double barFrames(int index, int bar) const {
        return sequences[index].meter().quarterNotes() * Rate * 60. / tempoAtBar(index, bar);
    }
};
double customQLinkValue(const Snapshot& snapshot, int index);
struct ProjectFile;
class Engine {
public:
    Engine();
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;
    bool load(int pad, const std::string& path, std::string& error, bool preserveEdit = false);
    bool loadLayer(int pad, int layer, const std::string& path, std::string& error);
    bool relocateSampleReferences(const std::string& from, const std::string& to, bool directory,
                                  int copiedPad = -1);
    bool editSample(int pad, SampleEditAction action, const std::string& folder, std::string& error);
    bool splitSampleRegion(int pad, int slices, const std::string& folder, std::string& error);
    int splitSampleRegion(int pad, SampleSplitMode mode, int setting, const std::string& folder,
                          std::string& error);
    int assignSampleSlices(int pad, SampleSplitMode mode, int setting, const std::string& folder,
                           int& program, std::string& error);
    int splitSampleAtMarkers(int pad, const std::vector<double>& markers, const std::string& folder,
                             int* program, std::string& error);
    bool canUndoSampleEdit(int pad);
    bool undoSampleEdit(int pad, std::string& error);
    struct PreviewSample;
    static std::shared_ptr<const PreviewSample> readPreview(const std::string& path, std::string& error);
    void playPreview(const PreviewSample& sample);
    bool preview(const std::string& path, std::string& error);
    void stopPreview();
    void trigger(int pad);
    void triggerPitch(int pad, int semitones);
    void triggerVelocity(int pad, int semitones, int velocity);
    void release(int pad);
    void releasePerformancePad(int performancePad);
    void setEdit(int pad, const PadEdit& edit, int program = -1);
    void setLayerVelocityRange(int pad, int layer, int start, int end);
    void setLayerReverse(int pad, int layer, bool reverse);
    void setPadLevel(int pad, double level);
    void setPadPan(int pad, double pan);
    PadEdit padEdit(int pad, int program = -1);
    void setPadMute(int pad, bool mute);
    void togglePadMute(int pad);
    void setInsertEffect(int pad, int slot, InsertEffect effect);
    void setInsertBypass(int pad, int slot, bool bypass);
    void setInsertsBypass(int pad, bool bypass);
    void setInsertParameter(int pad, int slot, int parameter, double value);
    void toggle(int pad, int step, int sequence = -1, int bar = -1);
    void setStepEvent(int track, int absoluteStep, const StepEvent& event, bool melodic = false,
                      int note = -1, int sequence = -1);
    bool insertStepEvent(int trackOrNote, int absoluteStep, bool melodic = false);
    bool moveStepEvent(int sourceTrack, int sourceStep, int destinationTrackOrNote, int destinationStep,
                       bool melodic = false, int sourceNote = -1);
    bool deleteStepEvent(int track, int absoluteStep, bool melodic = false, int note = -1);
    void clearPattern();
    void demoPattern();
    void resetProject();
    void selectSequence(int sequence);
    void queueSequence(int sequence);
    void copySequence(int source, int destination);
    bool createDrumVariation(int source, int destination, int track, int fillsPerBar, unsigned seed);
    // Copy one complete 16-step bar, including all drum tracks, melodic notes
    // and their Events metadata.  Programs/kits remain independent.
    bool copyBar(int sourceSequence, int sourceBar, int destinationSequence, int destinationBar);
    bool clearBar(int sequence, int bar);
    int createProgram(const std::string& name, ProgramType type = ProgramType::Drum);
    void setClipLaunchDivision(int division);
    void setMidiProgram(int channel, int firstNote);
    void setCustomQLinksEnabled(bool enabled);
    bool customQLinksEnabled();
    bool setQLinkTarget(int index, QLinkTarget target, int expectedProgram = -1);
    bool setCustomQLink(int index, double value, bool relative, int automationStep = -1);
    int readMidiOutput(uint32_t* messages, int capacity);
    int addAudioRegion(int pad, int absoluteStep);
    bool setAudioRegion(int index, const AudioRegion& region);
    bool deleteAudioRegion(int index);
    int duplicateProgram(int source, const std::string& name = "");
    bool renameProgram(int program, const std::string& name);
    bool deleteProgram(int program);
    bool assignProgramToSequence(int sequence, int program);
    bool setKeyZone(int pad, KeyZone zone);
    bool copyProgramPad(int sourcePad, int destinationPad, std::string& error);
    bool copyPadToClipboard(int sourcePad);
    bool pastePadFromClipboard(int destinationPad, std::string& error);
    bool deleteProgramPad(int pad);
    struct EditContents;
    std::shared_ptr<const EditContents> captureEdit(EditTarget target);
    bool applyEdit(EditTarget target, const EditContents* contents, std::string& error);
    bool loadForSequence(int sequence, int pad, const std::string& path, std::string& error);
    bool exportPadWav(int sequence, int pad, const std::string& path, std::string& error);
    int eraseNotes(int sequence, int track, int firstStep, int lastStep);
    void setProgramPadColor(int pad, int color, bool allPads = false);
    void resetProgramPadColors();
    void setProgramColorModes(EmptyPadColorMode emptyMode, PadOffColorMode offMode, PadOnColorMode onMode);
    void setSequenceBars(int bars, int sequence = -1);
    void setSequenceLoop(int firstBar, int endBar);
    void setSequenceSwing(int swing);
    void setTimeSignature(int index);
    void setBarTempo(int bar, double tempo);
    void setLocalTempoEnabled(bool enabled);
    void setPlaybackTempo(double tempo);
    void setViewBar(int bar);
    void setGroup(int group);
    void setPerformanceMode(PerformanceMode mode);
    void setMelodicSourcePad(int pad);
    bool selectMelodyTrack(int track);
    void setRootNote(int note);
    void setChordSettings(ChordSettings settings);
    void selectTrack(int track);
    void setTrackLevel(int track, double level, int sequence = -1);
    void setTrackPan(int track, double pan, int sequence = -1);
    TrackData trackData(int track);
    void setTrackMute(int track, bool mute);
    void setTrackSolo(int track, bool solo);
    void setTrackArmed(int track, bool armed);
    void setTrackProgram(int track, ProgramType program);
    bool assignTrackProgram(int track, int program, int sourcePad);
    void setTrackSend(int track, int bus, double level);
    void setReturnLevel(int bus, double level);
    void setReturnEffect(int bus, InsertEffect effect, int slot = 0);
    void setReturnParameter(int bus, int parameter, double value, int slot = 0);
    void setReturnBypass(int bus, int slot, bool bypass);
    void setTrackAutomationPoint(int track, int absoluteStep, TrackAutomationParameter parameter,
                                 double value, int sequence = -1);
    void clearTrackAutomationPoint(int track, int absoluteStep, TrackAutomationParameter parameter);
    void clearTrackAutomation(int track, TrackAutomationParameter parameter);
    void setEffectAutomationPoint(int pad, int slot, int parameter, int absoluteStep, double value,
                                  int sequence = -1);
    void clearEffectAutomationPoint(int pad, int slot, int parameter, int absoluteStep);
    void clearEffectAutomation(int pad, int slot, int parameter);
    void resetMeters();
    int performanceNote(int performancePad) const;
    // Records onto the running sequence, snapped to 1/4, 1/8 or 1/16.
    // note < 0 records a drum hit on pad; otherwise it records the MIDI note.
    bool recordHit(int pad, int note, int quantizeDivision, int velocity = 127);
    LiveMelodyNote pressMelody(int pad, int note, int rootNote, int velocity, int quantizeDivision,
                               bool record);
    std::array<LiveMelodyNote, PadChordVoices> pressMelodyNotes(int pad, const MelodyNotes& notes,
                                                                int rootNote, int velocity,
                                                                int quantizeDivision, bool record);
    bool releaseMelody(LiveMelodyNote note);
    void finishMelodyRecording();
    void addSongStep(int sequence, int repeats);
    void editSongStep(int position, int sequence, int repeats);
    void deleteSongStep(int position);
    void clearSong();
    void playSong();
    void setPlaying(bool);
    void stop();
    void followHost(double bpm, bool playing, double quarterNotes, bool discontinuity);
    HostedNote pressHostedNote(int pitch, int velocity);
    void releaseHostedNote(HostedNote note);
    void setMetronome(MetronomeSettings settings);
    void setRecordArmed(bool armed);
    void setTempo(double);
    void setVolume(double);
    void setMasterControl(MasterControl, double);
    void setMasterStage(MasterStage, bool);
    bool setPerformanceMacroTarget(int, QLinkTarget, int expectedProgram = -1);
    bool setPerformanceMacro(int, double, bool relative = false, int automationStep = -1);
    bool setMacroMotion(int, MacroMotion);
    void clearMacroAutomation(int, int sequence = -1);
    bool capturePerformanceScene(int);
    bool blendPerformanceScenes(double);
    bool configureBlockSlide(BlockSlide slide);
    bool setBlockSlidePosition(double position);
    void setNoteRepeat(bool enabled, bool arpeggiator = false);
    void setRepeatDivision(int division);
    void setRepeatVoice(int pad, int semitones, bool held, int velocity = 127);
    void holdArpeggioNote(int sourcePad, int note, bool held);
    uint64_t holdArpeggioNotes(int sourcePad, const MelodyNotes& notes, int velocity = 127);
    void releaseArpeggioNotes(const MelodyNotes& notes, uint64_t generation);
    Snapshot snapshot();
    Snapshot editingSnapshot(int sequence, int bar);
    // Fill an existing object so the Windows paint path can keep the large
    // project projection on the heap instead of constructing it on its stack.
    void snapshotInto(Snapshot& destination, int sequence = -1, int bar = -1);
    // Refresh only transport, meters and voice progress. Returns false when a
    // Program/sequence/view change requires a new complete projection.
    bool refreshRuntimeSnapshot(Snapshot& destination);
    // Exactly Block stereo frames; UI waveform copies do not hold render locks.
    void render(float* interleaved);
    bool save(const std::string&, std::string& error);
    bool save(std::ostream&, std::string& error);
    // Saves or replaces only the sixteen pads of the active Drum Program.
    // Patterns, Song and global project state are not part of a kit. Paths
    // inside sampleRoot are stored relatively.
    bool saveKit(const std::string&, const std::string& sampleRoot, std::string& error, int sequence = -1);
    bool openKit(const std::string&, const std::string& sampleRoot, std::string& error, int sequence = -1);
    static std::vector<std::string> kitSamples(const std::string&, const std::string& sampleRoot,
                                               std::string& error);
    // Renders exactly one cycle of the currently active sequence through the
    // real mixer and insert chain, as stereo 48 kHz / 24-bit PCM.
    bool exportCurrentPatternWav(const std::string&, std::string& error);
    bool armLoopCapture(int bars, bool overdub, std::string& error);
    void cancelLoopCapture();
    void clearLoopCapture();
    bool stepLoopHistory(bool redo);
    LoopCaptureInfo loopCaptureInfo();
    std::string saveInputCapture(const std::vector<int16_t>& samples, int channels, const std::string& folder,
                                 std::string& error);
    std::string saveLoopCapture(const std::string& folder, bool reverse, std::string& error);
    bool exportSongWav(const std::string&, std::string& error);
    bool open(const std::string&, std::string& error, const std::string& sampleRoot = {});
    bool open(std::istream&, std::string& error, const std::string& sampleRoot = {});
    bool importKickProject(const std::string&, std::string& error, std::vector<std::string>& warnings,
                           const std::string& sampleRoot = {});

private:
    void renderBlock(float* interleaved, bool dry);
    bool applyProjectFile(ProjectFile& project, std::string& error, const std::string& sampleRoot);
    int createSampleSlices(int pad, SampleSplitMode mode, int setting, const std::string& folder,
                           int* program, std::string& error, const std::vector<double>* markers = nullptr);
    bool exportWav(const std::string&, std::string& error, bool song);
    bool setMappedQLink(int, double, bool, int, bool performance);
    bool loadLayerImpl(int pad, int layer, const std::string& path, std::string& error, bool resetEdit);
    struct Impl;
    std::unique_ptr<Impl> impl;
};
double qLinkValue(const Snapshot&, const QLinkTarget&);
} // namespace lab
