// SPDX-License-Identifier: AGPL-3.0-or-later
#include "engine.hpp"
#include "master_fx.hpp"
#include "project_file.hpp"
#include "sample_library.hpp"
#include <random>
#include <thread> // Missing from the original AudIO amalgamation.
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <cmath>
#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
#include <optional>
#include <stdexcept>
#include "AudIO.cpp"
// DawInserts normally gets this shared empty value from DawEngine.cpp.  The
// Windows prototype deliberately keeps the much larger DAW core disabled.
namespace AudIO {
const std::string _emptyStr{""};
}
#include "Daw/DawInserts.cpp"
#include "Objects/PlayBack.cpp"
#include "pad_voice.hpp"

void linkKickEffects1();
void linkKickEffects2();
void linkKickEffects3();
void linkKickEffects4();
void linkKickEffects5();
void linkKickEffects6();
void linkKickEffects7();

namespace lab {
double masterControlUnits(MasterControl control, double normalized) {
    switch (control) {
        case MasterControl::InputGain:
        case MasterControl::LimiterGain:
            return (normalized - .5) * 36.;
        case MasterControl::Low:
        case MasterControl::Mid:
        case MasterControl::High:
            return (normalized - .5) * 24.;
        case MasterControl::MidFrequency:
            return 180. * std::pow(25., normalized);
        case MasterControl::Threshold:
            return -48. + normalized * 48.;
        case MasterControl::Ratio:
            return std::pow(20., normalized);
        case MasterControl::Attack:
            return .5 * std::pow(200., normalized);
        case MasterControl::Release:
        case MasterControl::LimiterRelease:
            return 15. * std::pow(100., normalized);
        case MasterControl::Ceiling:
            return -12. + 11.9 * normalized;
        default:
            return 0.;
    }
}
static_assert(InsertEffectCount == 200);
const std::array<InsertEffectInfo, InsertEffectCount>& insertEffectCatalog() {
    static const auto catalog = [] {
        linkKickEffects1();
        linkKickEffects2();
        linkKickEffects3();
        linkKickEffects4();
        linkKickEffects5();
        linkKickEffects6();
        linkKickEffects7();
        std::array<InsertEffectInfo, InsertEffectCount> entries = {{
            {InsertEffect::Lowpass,
             "Lowpass",
             "Filter",
             3,
             {"Lowpass", "Soft/Hard", "Dry/Wet"},
             {1, .5, 1},
             32},
            {InsertEffect::PurestDrive, "PurestDrive", "Saturation", 1, {"Drive", "", ""}, {0, 0, 0}, 32},
            {InsertEffect::Highpass,
             "Highpass",
             "Filter",
             3,
             {"Highpass", "Loose/Tight", "Dry/Wet"},
             {0, .5, 1},
             32},
            {InsertEffect::Isolator, "Isolator", "Filter", 3, {"Freq", "High", "Low"}, {1, 0, 1}, 32},
            {InsertEffect::Tube2, "Tube2", "Saturation", 2, {"Input", "Tube", ""}, {.5, .5, 0}, 32},
            {InsertEffect::Mojo, "Mojo", "Saturation", 1, {"Input", "", ""}, {.5, 0, 0}, 32},
            {InsertEffect::DrumSlam,
             "DrumSlam",
             "Dynamics",
             3,
             {"Drive", "Output", "Dry/Wet"},
             {0, 1, 1},
             32},
            {InsertEffect::ButterComp2,
             "ButterComp2",
             "Dynamics",
             3,
             {"Compress", "Output", "Dry/Wet"},
             {0, .5, 1},
             32},
            {InsertEffect::SoftGate,
             "SoftGate",
             "Dynamics",
             3,
             {"Thresh", "Darken", "Silence"},
             {.5, .5, 0},
             32},
            {InsertEffect::Chorus, "Chorus", "Ambience", 3, {"Speed", "Range", "Dry/Wet"}, {.5, .5, .5}, 96},
            {InsertEffect::StarChild,
             "StarChild",
             "Ambience",
             3,
             {"Sustain", "Grain", "Dry/Wet"},
             {1, .7, .2},
             750},
            {InsertEffect::Reverb, "Reverb", "Reverb", 2, {"Big", "Wet", ""}, {.5, .5, 0}, 750},
            {InsertEffect::Loud,
             "Loud",
             "Distortion",
             3,
             {"Boost", "Output Level", "Dry/Wet"},
             {0, 1, 1},
             32},
            {InsertEffect::Mackity, "Mackity", "Distortion", 2, {"In Trim", "Out Pad"}, {.1, 1}, 32},
            {InsertEffect::Baxandall2, "Baxandall2", "EQ", 2, {"Treble", "Bass"}, {.5, .5}, 32},
            {InsertEffect::Biquad2,
             "Biquad2",
             "Filter",
             5,
             {"Type", "Freq", "Q", "Output", "Inv/Wet"},
             {1, .5, .5, 1, 1},
             32},
            {InsertEffect::Pressure5,
             "Pressure5",
             "Dynamics",
             6,
             {"Pressure", "Speed", "Mewiness", "PawClaw", "Output", "Dry/Wet"},
             {0, .25, 1, .5, .5, 1},
             32},
            {InsertEffect::Pop2,
             "Pop2",
             "Dynamics",
             5,
             {"Compress", "Attack", "Release", "Drive", "Dry/Wet"},
             {.5, .5, .5, .5, 1},
             32},
            {InsertEffect::AutoPan,
             "AutoPan",
             "Modulation",
             4,
             {"Rate", "Phase", "Width", "Dry/Wet"},
             {.1, .5, 0, 1},
             32},
            {InsertEffect::ChorusEnsemble,
             "ChorusEnsemble",
             "Modulation",
             3,
             {"Speed", "Range", "Dry/Wet"},
             {.5, .5, .8},
             96},
            {InsertEffect::PurestEcho,
             "PurestEcho",
             "Delay",
             5,
             {"Time", "Tap 1", "Tap 2", "Tap 3", "Tap 4"},
             {1, 1, 0, 0, 0},
             1500},
            {InsertEffect::TapeDelay2,
             "TapeDelay2",
             "Delay",
             6,
             {"Time", "Regen", "Freq", "Reso", "Flutter", "Dry/Wet"},
             {1, 0, .5, 0, 0, 1},
             1500},
            {InsertEffect::Chamber2,
             "Chamber2",
             "Reverb",
             4,
             {"Delay", "Regen", "Thick", "Wet"},
             {.34, .31, .28, .25},
             1500},
            {InsertEffect::Galactic,
             "Galactic",
             "Reverb",
             5,
             {"Replace", "Brightness", "Detune", "Bigness", "Dry/Wet"},
             {.5, .5, .5, 1, 1},
             1500},
            {InsertEffect::DeRez2,
             "DeRez2",
             "Lo-Fi",
             4,
             {"Rate", "Resolution", "Hard", "Dry/Wet"},
             {1, 1, 1, 1},
             32},
            {InsertEffect::BitGlitter,
             "BitGlitter",
             "Lo-Fi",
             4,
             {"Input", "Glitter", "Output", "Dry/Wet"},
             {.5, 0, .5, 1},
             32},
            {InsertEffect::PurestGain, "PurestGain", "Utility / Gain", 2, {"Gain", "Slow Fade"}, {.5, 1}, 32},
            {InsertEffect::EveryTrim,
             "EveryTrim",
             "Utility / Gain",
             5,
             {"Left", "Right", "Mid", "Side", "Master"},
             {.5, .5, .5, .5, .5},
             32},
            {InsertEffect::GlitchShifter,
             "GlitchShifter",
             "Pitch / Glitch",
             5,
             {"Note", "Trim", "Tighten", "Feedback", "Dry/Wet"},
             {.5, .5, .5, 0, 1},
             256},
            {InsertEffect::TremoSquare, "TremoSquare", "Rhythmic", 2, {"Frequency", "Dry/Wet"}, {.5, 1}, 32},
            {InsertEffect::Fracture,
             "Fracture",
             "Creative",
             4,
             {"Drive", "Fracture", "Output", "Dry/Wet"},
             {.25, .5, .5, 1},
             32},
#define KICK_EFFECT(name, category, tail) {InsertEffect::name, #name, category, 0, {}, {}, tail},
#include "airwindows_catalog.inc"
#undef KICK_EFFECT
        }};
        static std::array<std::array<std::string, InsertParameters>, InsertEffectCount - 31> names;
        for (std::size_t index = 31; index < entries.size(); ++index) {
            auto& effect = entries[index];
            auto processor = CREATE_OBJECT(effect.name);
            if (!processor)
                throw std::runtime_error(std::string("Effet absent du moteur : ") + effect.name);
            const auto& parameters = processor->getParameters();
            if (parameters.size() > InsertParameters)
                throw std::runtime_error(std::string("Trop de paramètres : ") + effect.name);
            effect.parameterCount = int(parameters.size());
            for (int i = 0; i < effect.parameterCount; ++i) {
                auto& name = names[index - 31][i];
                name = parameters[i].name;
                if (name.empty())
                    name = "Param " + std::to_string(i + 1);
                effect.parameterNames[i] = name.c_str();
                effect.defaults[i] = std::clamp<double>(parameters[i].value, 0., 1.);
            }
            // Their wet-only factory settings can be silent before an
            // excitation or until the long delay fills. Start with dry signal
            // audible when these effects are inserted on a pad.
            if (effect.effect == InsertEffect::Air2)
                effect.defaults[4] = .65;
            if (effect.effect == InsertEffect::BrightAmbience3)
                effect.defaults[3] = .65;
            if (effect.effect == InsertEffect::Lowpass2)
                effect.defaults[0] = .8;
            if (effect.effect == InsertEffect::DubCenter)
                effect.defaults[9] = .65;
        }
        return entries;
    }();
    return catalog;
}
const InsertEffectInfo* effectInfo(InsertEffect effect) {
    const int id = static_cast<int>(effect);
    return id > 0 && id < static_cast<int>(InsertEffect::Count) ? &insertEffectCatalog()[id - 1] : nullptr;
}
const char* insertEffectName(InsertEffect effect) {
    auto info = effectInfo(effect);
    return info ? info->name : "";
}
int insertParameterCount(InsertEffect effect) {
    auto info = effectInfo(effect);
    return info ? info->parameterCount : 0;
}
const char* insertParameterName(InsertEffect effect, int parameter) {
    auto info = effectInfo(effect);
    return info && parameter >= 0 && parameter < info->parameterCount ? info->parameterNames[parameter] : "";
}
InsertState defaultInsertState(InsertEffect effect) {
    InsertState state;
    state.effect = effect;
    if (auto info = effectInfo(effect))
        for (int parameter = 0; parameter < info->parameterCount; ++parameter)
            state.parameters[parameter] = info->defaults[parameter];
    return state;
}
namespace {
unsigned u16(const std::vector<uint8_t>& v, size_t i) {
    return v.at(i) | (unsigned(v.at(i + 1)) << 8);
}
unsigned u32(const std::vector<uint8_t>& v, size_t i) {
    return u16(v, i) | (u16(v, i + 2) << 16);
}
std::shared_ptr<AudioFile<float>> decode(const std::string& path, int* originalFrames = nullptr) {
    std::ifstream in(std::filesystem::u8path(path), std::ios::binary | std::ios::ate);
    if (!in)
        throw std::runtime_error("Impossible d'ouvrir ce fichier.");
    auto length = in.tellg();
    if (length < 44 || length > 64 * 1024 * 1024)
        throw std::runtime_error("WAV invalide ou trop volumineux (maximum 64 Mo).");
    std::vector<uint8_t> raw(static_cast<size_t>(length));
    in.seekg(0);
    if (!in.read(reinterpret_cast<char*>(raw.data()), length))
        throw std::runtime_error("Lecture du fichier impossible.");
    in.close();
    if (memcmp(raw.data(), "RIFF", 4) || memcmp(raw.data() + 8, "WAVE", 4))
        throw std::runtime_error("Utilise un WAV RIFF PCM 16/24/32 bits ou flottant 32 bits.");
    // Some writers leave a placeholder or append bytes outside the RIFF body.
    const auto riffSize = u32(raw, 4);
    size_t riffEnd = raw.size();
    if (riffSize != 0 && riffSize != 0xffffffffu) {
        if (riffSize < 4 || riffSize > raw.size() - 8)
            throw std::runtime_error("Taille RIFF invalide ou WAV tronque.");
        riffEnd = 8 + size_t(riffSize);
    }
    size_t fmt = 0, data = 0, bytes = 0;
    bool seenFmt = false, seenData = false;
    for (size_t p = 12; p + 8 <= riffEnd;) {
        size_t n = u32(raw, p + 4);
        if (n > riffEnd - p - 8)
            throw std::runtime_error("WAV tronque.");
        if (!memcmp(raw.data() + p, "fmt ", 4)) {
            if (seenFmt || n < 16)
                throw std::runtime_error("Format WAV invalide.");
            fmt = p;
            seenFmt = true;
        }
        if (!memcmp(raw.data() + p, "data", 4)) {
            if (seenData)
                throw std::runtime_error("Plusieurs blocs audio non pris en charge.");
            data = p;
            bytes = n;
            seenData = true;
        }
        p += 8 + n + (n & 1);
    }
    if (!fmt || !data)
        throw std::runtime_error("Blocs WAV manquants.");
    unsigned encoding = u16(raw, fmt + 8), ch = u16(raw, fmt + 10), rate = u32(raw, fmt + 12),
             bits = u16(raw, fmt + 22);
    if (encoding == 0xfffe) {
        const size_t fmtBytes = u32(raw, fmt + 4);
        if (fmtBytes < 40 || u16(raw, fmt + 24) < 22)
            throw std::runtime_error("En-tête WAV Extensible incomplet.");
        static const uint8_t guidTail[12] = {0, 0, 16, 0, 128, 0, 0, 170, 0, 56, 155, 113};
        if (std::memcmp(raw.data() + fmt + 36, guidTail, 12))
            throw std::runtime_error("Sous-format WAV Extensible non pris en charge.");
        encoding = u16(raw, fmt + 32);
    }
    if ((encoding != 1 && encoding != 3) || (encoding == 3 && bits != 32) ||
        (bits != 16 && bits != 24 && bits != 32) || ch < 1 || ch > 2 || rate < 8000 || rate > 192000)
        throw std::runtime_error("WAV mono/stereo PCM 16/24/32 ou flottant 32 requis (8 a 192 kHz).");
    unsigned align = ch * bits / 8;
    if (u16(raw, fmt + 20) != align || u32(raw, fmt + 16) != rate * align || bytes % align || bytes == 0 ||
        bytes / align > rate * 60)
        throw std::runtime_error("WAV incoherent, vide ou de plus de 60 secondes.");
    // Feed a canonical header to the bundled decoder; omit optional metadata.
    std::vector<uint8_t> canonical(44 + bytes + (bytes & 1), 0);
    auto put16 = [&](size_t o, unsigned n) {
        canonical[o] = n & 255;
        canonical[o + 1] = (n >> 8) & 255;
    };
    auto put32 = [&](size_t o, unsigned n) {
        put16(o, n & 65535);
        put16(o + 2, n >> 16);
    };
    memcpy(canonical.data(), "RIFF", 4);
    put32(4, unsigned(canonical.size() - 8));
    memcpy(canonical.data() + 8, "WAVEfmt ", 8);
    put32(16, 16);
    put16(20, encoding);
    put16(22, ch);
    put32(24, rate);
    put32(28, rate * align);
    put16(32, align);
    put16(34, bits);
    memcpy(canonical.data() + 36, "data", 4);
    put32(40, unsigned(bytes));
    memcpy(canonical.data() + 44, raw.data() + data + 8, bytes);
    AudioFile<float> source;
    if (!source.loadFromMemory(canonical))
        throw std::runtime_error("Le decodeur AudioFile ne peut pas lire ce WAV.");
    size_t frames = source.getNumSamplesPerChannel();
    if (originalFrames)
        *originalFrames = int(frames);
    size_t target = std::max<size_t>(1, static_cast<size_t>(std::llround(double(frames) * Rate / rate)));
    auto result = std::make_shared<AudioFile<float>>();
    result->setAudioBufferSize(2, int(target));
    result->setSampleRate(Rate);
    for (int c = 0; c < 2; ++c)
        for (size_t n = 0; n < target; ++n) {
            double pos = double(n) * rate / Rate;
            size_t a = std::min<size_t>(size_t(pos), frames - 1), b = std::min(a + 1, frames - 1);
            float value = float(source.samples[std::min<unsigned>(c, ch - 1)][a] * (1 - (pos - a)) +
                                source.samples[std::min<unsigned>(c, ch - 1)][b] * (pos - a));
            if (!std::isfinite(value))
                throw std::runtime_error("Le WAV contient des valeurs audio non finies.");
            result->samples[c][n] = std::clamp(value, -1.f, 1.f);
        }
    return result;
}
bool detectLoopAndBpm(const std::string& path, double duration, double projectTempo, double& bpm) {
    const auto toLower = [](std::string text) {
        std::transform(text.begin(), text.end(), text.begin(),
                       [](unsigned char c) { return char(std::tolower(c)); });
        return text;
    };
    const auto lower = toLower(std::filesystem::u8path(path).stem().u8string());
    // A library folder such as XloopsX can classify a file as a loop, but pack
    // directory names and dates must never be interpreted as the file's tempo.
    const bool loopName = toLower(path).find("loop") != std::string::npos;
    bool named = false;
    double namedBpm = 0;
    for (size_t begin = 0; begin < lower.size();) {
        while (begin < lower.size() && !std::isdigit(static_cast<unsigned char>(lower[begin])))
            ++begin;
        if (begin >= lower.size())
            break;
        size_t end = begin;
        while (end < lower.size() && std::isdigit(static_cast<unsigned char>(lower[end])))
            ++end;
        if (end - begin > 3) {
            begin = end;
            continue;
        }
        int value = 0;
        for (size_t digit = begin; digit < end; ++digit)
            value = value * 10 + (lower[digit] - '0');
        const size_t nearEnd = std::min(lower.size(), end + 4);
        const bool marked = lower.substr(end, nearEnd - end).find("bpm") != std::string::npos ||
                            (begin >= 3 && lower.substr(begin - 3, 3) == "bpm");
        if (value >= 40 && value <= 240 && (marked || loopName)) {
            named = true;
            namedBpm = value;
            if (marked)
                break;
        }
        begin = end;
    }
    if (named) {
        bpm = namedBpm;
        return true;
    }
    if (!loopName || duration <= 0)
        return false;
    double best = projectTempo, bestDistance = 1e9;
    for (int bars : {1, 2, 4, 8, 16}) {
        const double candidate = bars * 4. * 60. / duration;
        if (candidate < 40 || candidate > 240)
            continue;
        const double distance = std::abs(std::log(candidate / projectTempo));
        if (distance < bestDistance) {
            bestDistance = distance;
            best = candidate;
        }
    }
    bpm = std::clamp(best, 40., 240.);
    return true;
}
bool safeRelativePath(const std::filesystem::path& path) {
    if (path.empty() || path.is_absolute())
        return false;
    for (const auto& part : path)
        if (part == "..")
            return false;
    return true;
}
bool validClipDivision(int division) {
    return division == 0 || division == 1 || division == 4 || division == 16;
}
void writePadSettings(std::ostream& stream, const PadEdit& edit) {
    stream << ' ' << edit.start << ' ' << edit.end << ' ' << edit.gain << ' ' << edit.semitones << ' '
           << edit.fadeMs << ' ' << edit.attack << ' ' << edit.decay << ' ' << edit.sustain << ' '
           << edit.release << ' ' << edit.loopSync << ' ' << edit.sourceBpm << ' ' << edit.insertsBypass;
    for (const auto& insert : edit.inserts) {
        const int count = insertParameterCount(insert.effect);
        stream << ' ' << int(insert.effect) << ' ' << insert.bypass << ' ' << count;
        for (int parameter = 0; parameter < count; ++parameter)
            stream << ' ' << insert.parameters[parameter];
    }
}
bool readPadSettings(std::istream& stream, PadEdit& edit, std::string& error) {
    if (!(stream >> edit.start >> edit.end >> edit.gain >> edit.semitones >> edit.fadeMs >> edit.attack >>
          edit.decay >> edit.sustain >> edit.release >> edit.loopSync >> edit.sourceBpm >>
          edit.insertsBypass)) {
        error = "Reglages du pad incomplets.";
        return false;
    }
    for (auto& insert : edit.inserts) {
        int effect = 0, count = 0;
        bool bypass = false;
        if (!(stream >> effect >> bypass >> count) || effect < int(InsertEffect::None) ||
            effect >= int(InsertEffect::Count) || count < 0 || count > InsertParameters ||
            count != insertParameterCount(InsertEffect(effect))) {
            error = "Insert de kit invalide.";
            return false;
        }
        InsertState parsed;
        parsed.effect = InsertEffect(effect);
        parsed.bypass = bypass;
        for (int parameter = 0; parameter < count; ++parameter) {
            if (!(stream >> parsed.parameters[parameter]) || !std::isfinite(parsed.parameters[parameter]) ||
                parsed.parameters[parameter] < 0 || parsed.parameters[parameter] > 1) {
                error = "Parametre d'insert de kit invalide.";
                return false;
            }
        }
        insert = parsed;
    }
    const double values[] = {edit.start,  edit.end,   edit.gain,    edit.semitones, edit.fadeMs,
                             edit.attack, edit.decay, edit.sustain, edit.release,   edit.sourceBpm};
    for (double value : values)
        if (!std::isfinite(value)) {
            error = "Reglages du kit non finis.";
            return false;
        }
    if (edit.start < 0 || edit.end > 1 || edit.end - edit.start < .000999 || edit.gain < 0 || edit.gain > 2 ||
        edit.semitones < -24 || edit.semitones > 24 || edit.fadeMs < 0 || edit.fadeMs > 20 ||
        edit.attack < 0 || edit.attack > 1 || edit.decay < 0 || edit.decay > 1 || edit.sustain < 0 ||
        edit.sustain > 1 || edit.release < 0 || edit.release > 1 || edit.sourceBpm < 40 ||
        edit.sourceBpm > 240) {
        error = "Reglages du kit hors limites.";
        return false;
    }
    return true;
}
bool extendedPadSettings(const PadEdit& edit) {
    return edit.warp || edit.lfoShape || edit.lfoRate != 1 || edit.lfoPitch || edit.lfoFilter ||
           edit.lfoLevel || edit.lfoPan;
}
void writeExtendedPadSettings(std::ostream& stream, const PadEdit& edit) {
    stream << ' ' << edit.warp << ' ' << edit.lfoShape << ' ' << edit.lfoRate << ' ' << edit.lfoPitch << ' '
           << edit.lfoFilter << ' ' << edit.lfoLevel << ' ' << edit.lfoPan;
}
bool readExtendedPadSettings(std::istream& stream, PadEdit& edit) {
    if (!(stream >> edit.warp >> edit.lfoShape >> edit.lfoRate >> edit.lfoPitch >> edit.lfoFilter >>
          edit.lfoLevel >> edit.lfoPan))
        return false;
    const auto range = [](double value, double min, double max) {
        return std::isfinite(value) && value >= min && value <= max;
    };
    return edit.lfoShape >= 0 && edit.lfoShape <= 4 && range(edit.lfoRate, .1, 20.) &&
           range(edit.lfoPitch, 0., 12.) && range(edit.lfoFilter, 0., 1.) && range(edit.lfoLevel, 0., 1.) &&
           range(edit.lfoPan, 0., 1.);
}
bool envelopeSettingsChanged(const EnvelopeSettings& value) {
    const EnvelopeSettings defaults;
    return value.attack != defaults.attack || value.hold != defaults.hold || value.decay != defaults.decay ||
           value.sustain != defaults.sustain || value.release != defaults.release;
}
bool voiceEnvelopeSettings(const PadEdit& edit) {
    return edit.hold != 0. || edit.pitchDepth != 0. || edit.filterDepth != 0. ||
           edit.voiceFilter != VoiceFilter::Off || edit.cutoffHz != 8000. || edit.resonance != 0. ||
           envelopeSettingsChanged(edit.pitchEnvelope) || envelopeSettingsChanged(edit.filterEnvelope);
}
bool validEnvelopeSettings(const EnvelopeSettings& value) {
    const double values[] = {value.attack, value.hold, value.decay, value.sustain, value.release};
    return std::all_of(std::begin(values), std::end(values),
                       [](double x) { return std::isfinite(x) && x >= 0. && x <= 1.; });
}
bool validVoiceEnvelopeSettings(const PadEdit& edit) {
    const auto range = [](double value, double min, double max) {
        return std::isfinite(value) && value >= min && value <= max;
    };
    return edit.voiceFilter >= VoiceFilter::Off && edit.voiceFilter <= VoiceFilter::BandPass &&
           range(edit.hold, 0., 1.) && range(edit.pitchDepth, -48., 48.) &&
           range(edit.filterDepth, -1., 1.) && range(edit.cutoffHz, 20., 20000.) &&
           range(edit.resonance, 0., 1.) && validEnvelopeSettings(edit.pitchEnvelope) &&
           validEnvelopeSettings(edit.filterEnvelope);
}
void writeVoiceEnvelopeSettings(std::ostream& stream, const PadEdit& edit) {
    stream << ' ' << edit.hold << ' ' << edit.pitchDepth << ' ' << edit.filterDepth << ' '
           << int(edit.voiceFilter) << ' ' << edit.cutoffHz << ' ' << edit.resonance;
    for (const auto envelope : {edit.pitchEnvelope, edit.filterEnvelope})
        stream << ' ' << envelope.attack << ' ' << envelope.hold << ' ' << envelope.decay << ' '
               << envelope.sustain << ' ' << envelope.release;
}
bool readVoiceEnvelopeSettings(std::istream& stream, PadEdit& edit) {
    int filterType = 0;
    if (!(stream >> edit.hold >> edit.pitchDepth >> edit.filterDepth >> filterType >> edit.cutoffHz >>
          edit.resonance))
        return false;
    edit.voiceFilter = VoiceFilter(filterType);
    for (auto* envelope : {&edit.pitchEnvelope, &edit.filterEnvelope})
        if (!(stream >> envelope->attack >> envelope->hold >> envelope->decay >> envelope->sustain >>
              envelope->release))
            return false;
    return validVoiceEnvelopeSettings(edit);
}
void writeStepEvent(std::ostream& stream, const StepEvent& event, bool timing) {
    stream << ' ' << event.velocity << ' ' << event.probability << ' ' << event.ratchet << ' '
           << event.length;
    if (timing)
        stream << ' ' << event.timingOffset;
}
bool readStepEvent(std::istream& stream, StepEvent& event, bool timing) {
    return bool(stream >> event.velocity >> event.probability >> event.ratchet >> event.length) &&
           (!timing || bool(stream >> event.timingOffset)) && event.timingOffset >= -TimingOffsetLimit &&
           event.timingOffset <= TimingOffsetLimit && event.velocity >= 1 && event.velocity <= 127 &&
           event.probability >= 0 && event.probability <= 100 && event.ratchet >= 1 && event.ratchet <= 8 &&
           event.length >= 1 && event.length <= 16;
}
} // namespace
struct Engine::Impl {
    struct PadLayer {
        std::string name = "Vide", path;
        std::vector<float> waveform;
        double duration = 0;
        std::shared_ptr<const AudioFile<float>> file;
        bool loaded = false;
        int velocityStart = 1, velocityEnd = 127;
        bool reverse = false;
    };
    struct SampleRegion {
        double start = 0, end = 1;
    };
    struct SampleUndo {
        std::string path;
        SampleRegion region;
        std::optional<double> sourceBpm;
    };
    struct SampleReplacement {
        int program, pad, layer;
        bool resetEdit = false;
        std::optional<double> detectedBpm;
        // An expected source identifies a waveform edit or undo. These
        // preserve playback settings and restore/update the region explicitly.
        std::string expectedSource;
        SampleRegion region;
        std::optional<SampleUndo> undo;
    };
    struct BankPad {
        std::array<PadLayer, PadLayers> layers{};
        PadEdit edit;
        KeyZone zone;
        std::unique_ptr<PadEffects> effects;
        int activeLayer = 0, cycleLayer = -1;
        std::optional<SampleUndo> sampleUndo;
    };
    std::unique_ptr<AudIO::Design> graph;
    std::unique_ptr<AudIO::Buffer<float>> buffer;
    std::unique_ptr<AudIO::Buffer<float>> transitionBuffer;
    std::array<std::array<float, 2 * (Block + PadPlayback::transitionFadeFrames)>, 1 + SendBuses>
        outgoingAudio{};
    int outgoingFrames = 0, outgoingRead = 0;
    void discardOutgoingAudio() { outgoingFrames = outgoingRead = 0; }
    struct ReturnPlayback {
        std::unique_ptr<AudIO::Buffer<float>> buffer;
        std::unique_ptr<PadEffects> effects;
        int tail = 0;
    };
    std::array<ReturnPlayback, SendBuses> returns{};
    std::array<PadPlayback*, Pads> players{};
    std::array<PadPlayback*, Pads> routedPlayers{};
    std::array<int, Pads> routedPrograms{}, routedPads{};
    std::unique_ptr<PadPlayback> previewVoice;
    std::unique_ptr<AudIO::Buffer<float>> previewBuffer;
    PadPlayback* previewPlayer{};
    struct SlideDecks {
        std::array<std::unique_ptr<Engine>, 2> deck;
        double mix = 0., amount = 0.;
        bool running = false;
    };
    std::unique_ptr<SlideDecks> slideDecks;
    double transportQuarters = 0.;
    bool slideResync = true;
    // 1000 means no trigger; otherwise the value is a per-trigger semitone offset.
    std::array<std::atomic<int>, Pads> pendingPitch{};
    std::array<std::atomic<int>, Pads> pendingVelocity{};
    // Programs own the samples and pad processing. Patterns only reference a
    // Program, so the same kit can be reused by any number of patterns.
    std::array<std::array<BankPad, Pads>, Programs> banks{};
    std::unique_ptr<BankPad> padClipboard;
    Snapshot state;
    // Waveform/string copies belong to the UI, never the render lock.
    std::mutex mutex, metadataMutex, audioMutex, returnSettingsMutex;
    std::array<bool, Pads> loaded{};
    float currentVolume = .65f;
    MasterFx masterFx;
    bool applyQLink(const QLinkTarget&, double, bool, int, bool resetMeters = true);
    std::array<double, CustomQLinks> macroPhase{};
    std::array<bool, CustomQLinks> macroWasMoving{};
    void applyMacroMotion(const SequenceData& sequence, int step) {
        for (int index = 0; index < CustomQLinks; ++index) {
            const auto& motion = state.macroMotion[index];
            if (motion.value < 0. || state.performanceMacros[index].parameter == QLinkParameter::None)
                continue;
            const auto& points = sequence.macroAutomation[index];
            const bool moving = motion.wave != MacroWave::Off && motion.depth > 0.;
            const int point = step < 0
                                  ? AutomationUnset
                                  : points.held(step, sequence.bars * Steps, sequence.meter().stepsPerBar());
            if (!moving && point == AutomationUnset && !macroWasMoving[index])
                continue;
            macroWasMoving[index] = moving || point != AutomationUnset;
            double level = point == AutomationUnset ? motion.value : point / double(AutomationResolution);
            if (moving && step >= 0) {
                const double phase = macroPhase[index];
                double sample = 0.;
                switch (motion.wave) {
                    case MacroWave::Sine:
                        sample = std::sin(phase * 6.283185307179586);
                        break;
                    case MacroWave::Triangle:
                        sample = 1. - 4. * std::abs(phase - .5);
                        break;
                    case MacroWave::Square:
                        sample = phase < .5 ? 1. : -1.;
                        break;
                    case MacroWave::Saw:
                        sample = phase * 2. - 1.;
                        break;
                    default:
                        break;
                }
                level = std::clamp(level + .5 * motion.depth * sample, 0., 1.);
            }
            applyQLink(state.performanceMacros[index], std::pow(level, std::exp2(motion.curve)), false, -1,
                       false);
        }
    }
    float limiterGain = 1.f;
    std::array<int, Pads> trackMeterHold{};
    int mixMeterHold = 0, preMeterHold = 0, outMeterHold = 0;
    struct LoopTake {
        std::vector<float> audio;
        int tempo = 0;
    };
    static constexpr int LoopHistoryLimit = 4;
    LoopCaptureInfo capture;
    LoopTake loopInProgress, loopTake;
    std::vector<LoopTake> loopUndo, loopRedo;
    bool captureOverdub = false;

    void pushLoopHistory(std::vector<LoopTake>& history, LoopTake take) {
        constexpr size_t budget = 64 * 1024 * 1024 / sizeof(float);
        size_t samples = take.audio.size();
        for (const auto& item : history)
            samples += item.audio.size();
        while (!history.empty() && (history.size() >= LoopHistoryLimit || samples > budget)) {
            samples -= history.front().audio.size();
            history.erase(history.begin());
        }
        history.push_back(std::move(take));
    }
    void commitLoopCapture() {
        // Called from control operations. The render callback only fills the
        // new buffer and marks it ready, so history never allocates there.
        if (capture.state != LoopCaptureState::Ready || loopInProgress.audio.empty())
            return;
        pushLoopHistory(loopUndo, std::move(loopTake));
        loopRedo.clear();
        loopTake = std::exchange(loopInProgress, {});
    }
    void setCompletedLoopInfo() {
        const int frames = int(loopTake.audio.size() / 2);
        capture = {frames ? LoopCaptureState::Ready : LoopCaptureState::Empty, frames, frames};
        captureOverdub = false;
    }
    void resetLoopCapture() {
        capture = {};
        loopInProgress = {};
        loopTake = {};
        loopUndo.clear();
        loopRedo.clear();
        captureOverdub = false;
    }
    struct MetronomePlayback {
        static constexpr int ClickFrames = 960;
        std::array<std::array<float, ClickFrames>, 2> clicks{};
        double countFrames = 0, beatFrames = 0, untilBeat = 0;
        int position = ClickFrames, kind = 0;
        bool recordArmed = false;

        MetronomePlayback() {
            // The original click WAVs were omitted from the source release.
            // Two generated clicks keep the bar accent distinct from the beat.
            for (int accent = 0; accent < 2; ++accent)
                for (int n = 0; n < ClickFrames; ++n) {
                    const double time = double(n) / Rate;
                    clicks[accent][n] =
                        float(.5 * std::sin(6.283185307179586 * (accent ? 1760. : 1170.) * time) *
                              std::exp(-time * 260.));
                }
        }
        void reset() {
            position = ClickFrames;
            countFrames = beatFrames = untilBeat = 0;
        }
        void startCount(const Snapshot& state) {
            reset();
            if (!recordArmed || !state.metronome.countInBars)
                return;
            const auto& sequence = state.sequences[state.sequence];
            beatFrames = state.barFrames(state.sequence, sequence.firstPlaybackBar(state.songPlaying)) /
                         sequence.meter().numerator;
            countFrames =
                beatFrames * state.sequences[state.sequence].meter().numerator * state.metronome.countInBars;
        }
        bool shouldClick(MetronomeMode mode) const {
            return mode == MetronomeMode::Both ||
                   (recordArmed ? mode == MetronomeMode::Record : mode == MetronomeMode::Play);
        }
        int beatsRemaining() const { return countFrames > 0 ? int(std::ceil(countFrames / beatFrames)) : 0; }
        void mix(float* out, float level, int offset, bool accent) {
            if (offset < 0 && position >= ClickFrames)
                return;
            for (int n = 0; n < Block; ++n) {
                if (n == offset) {
                    position = 0;
                    kind = accent ? 1 : 0;
                }
                if (position >= ClickFrames)
                    continue;
                const float click = clicks[kind][position++] * level;
                for (int channel = 0; channel < 2; ++channel) {
                    auto& sample = out[2 * n + channel];
                    sample = std::clamp(sample + click, -MasterCeiling, MasterCeiling);
                }
            }
        }
    } metronome;
    double untilStep = 0, stepDuration = 0;
    struct TimedEvent {
        StepEvent event;
        double remaining = 0, interval = 0;
        int pad = 0, note = -1;
    };
    std::array<TimedEvent, 2 * (Pads + (Pads + 1) * MelodyPolyphony)> timedEvents{};
    int timedCount = 0, earlyStep = -1;
    struct MidiVoice {
        uint64_t token = 0;
        int channel = -1, gate = 0;
    };
    std::array<std::array<MidiVoice, 128>, 16> midiVoices{};
    std::array<uint32_t, 1024> midiMessages{};
    int midiMessageCount = 0;
    bool offlineRender = false;
    int nextStep = 0;
    int recordingSequence = -1, recordingStep = -1;
    double recordingClock = 0;
    uint64_t nextMelodyId = 0;
    struct HeldMelodyNote {
        uint64_t id = 0;
        int sequence = 0, step = 0, track = -1, note = -1;
        double pressedAt = 0, suppressThrough = -1;
    };
    std::vector<HeldMelodyNote> heldMelody;
    int preparedProgram = -1;
    std::array<std::unique_ptr<PadEffects>, Pads> preparedEffects{};
    int repeatPad = -1, repeatPitch = 0, repeatVelocity = 127, arpSource = 0, arpIndex = -1;
    std::array<std::atomic<int>, Pads> heldPitch{};
    std::array<int, Pads> ratchetRemaining{}, ratchetVelocity{}, gateRemaining{};
    std::array<double, Pads> ratchetUntil{}, ratchetInterval{};
    uint32_t randomState = 0x6d2b79f5u;
    double untilRepeat = 0;
    std::array<unsigned, 128> arpHeld{};
    std::array<int, 128> arpVelocity{};
    uint64_t arpGeneration = 1;
    std::array<std::array<std::array<int, InsertParameters>, InsertSlots>, Pads> appliedEffectAutomation{};
    Impl() {
        loopUndo.reserve(LoopHistoryLimit);
        loopRedo.reserve(LoopHistoryLimit);
        for (auto& pad : appliedEffectAutomation)
            for (auto& slot : pad)
                slot.fill(-2);
        // AudIO's pool is process-wide. Its storage must outlive every graph,
        // including the old graph while a replacement project is constructed.
        static constexpr int Blocks = 4096;
        static std::array<float, Blocks * Block> pool{};
        static const bool ready = [] {
            AudIO::MemoryPool<float>::get().initialize(pool.data(), Blocks, Block);
            return true;
        }();
        (void)ready;
        const AudIO::PatchQueue<float>::InitialGraphPatches initialPatches;
        graph = std::make_unique<AudIO::Design>(0, 2);
        auto bus = graph->createBus();
        for (int i = 0; i < Pads; ++i) {
            auto player = std::make_unique<PadPlayback>();
            players[i] = player.get();
            auto id = graph->createObject(std::move(player));
            if (!graph->sendToBus(bus, id, 1.f))
                throw std::runtime_error("Echec du routage AudIO.");
            state.names[i] = "Vide";
            pendingPitch[i].store(1000);
            pendingVelocity[i].store(127);
            heldPitch[i].store(0);
            for (int program = 0; program < Programs; ++program)
                implColor(program, i);
            state.edits[i] = banks[0][i].edit;
        }
        for (int i = 0; i < Programs; ++i) {
            state.programs[i].name = i < Groups ? "Drum Program " + std::string(1, char('A' + i))
                                                : "Program " + std::to_string(i + 1);
            state.programs[i].used = i < Groups;
        }
        for (int i = 0; i < Sequences; ++i) {
            state.sequences[i].name =
                i < Groups ? "Pattern " + std::string(1, char('A' + i)) : "Sequence " + std::to_string(i + 1);
            state.sequences[i].program = i < Groups ? i : 0;
        }
        routedPrograms.fill(-1);
        for (int track = 0; track < Pads; ++track) {
            auto player = std::make_unique<PadPlayback>();
            routedPlayers[track] = player.get();
            if (!graph->sendToBus(bus, graph->createObject(std::move(player)), 1.f))
                throw std::runtime_error("Echec du routage de piste AudIO.");
        }
        previewVoice = std::make_unique<PadPlayback>();
        previewPlayer = previewVoice.get();
        static_cast<AudIO::Object&>(*previewPlayer).prepareToPlay(Rate, Block);
        previewBuffer = std::make_unique<AudIO::Buffer<float>>(0, false, 2, true);
        // The graph is not live yet, so force its output to unity.  AudIO's
        // default non-forced route change starts at silence and ramps for
        // 12000 samples; that hidden startup fade made the mixer bus disagree
        // with the per-track meters and made short drum hits look too quiet.
        graph->setDesignOutput(bus, true);
        graph->setBypass(false);
        graph->prepareToPlay(Rate, Block);
        buffer = std::make_unique<AudIO::Buffer<float>>(0, false, 2, true);
        transitionBuffer = std::make_unique<AudIO::Buffer<float>>(0, false, 2, true);
        for (auto& send : returns)
            send.buffer = std::make_unique<AudIO::Buffer<float>>(0, false, 2, true);
    }
    bool captureOutgoingAudio(int boundary) {
        // Keep the part of this block before the boundary at full level, then
        // keep only a short tail. The preview and return effects stay live.
        constexpr int fade = PadPlayback::transitionFadeFrames;
        outgoingRead = 0;
        outgoingFrames = boundary + fade;
        for (auto& bus : outgoingAudio)
            std::fill_n(bus.begin(), outgoingFrames * 2, 0.f);
        const auto& sequence = state.sequences[state.sequence];
        for (int start = 0; start < outgoingFrames; start += Block) {
            const int count = std::min(Block, outgoingFrames - start);
            for (int track = 0; track < Pads; ++track) {
                const auto& sends = sequence.tracks[track].sends;
                for (auto* voice : {players[track], routedPlayers[track]}) {
                    if (!voice->renderTransition(*transitionBuffer))
                        continue;
                    for (int channel = 0; channel < 2; ++channel) {
                        const auto* samples = transitionBuffer->getOutputBuffer(channel);
                        for (int frame = 0; frame < count; ++frame) {
                            const int elapsed = start + frame - boundary;
                            const float gain = 1.f - float(std::max(0, elapsed)) / fade;
                            const int index = 2 * (start + frame) + channel;
                            const float sample = samples[frame] * gain;
                            outgoingAudio[0][index] += sample;
                            for (int bus = 0; bus < SendBuses; ++bus)
                                if (sends[bus] > 0.)
                                    outgoingAudio[bus + 1][index] += sample * float(sends[bus]);
                        }
                    }
                }
            }
        }
        return std::any_of(outgoingAudio[0].begin() + boundary * 2,
                           outgoingAudio[0].begin() + outgoingFrames * 2,
                           [](float value) { return std::abs(value) > 1e-6f; });
    }
    void mixOutgoingAudio(const std::array<AudIO::Buffer<float>*, SendBuses>& sends) {
        const int count = std::min(Block, outgoingFrames - outgoingRead);
        if (count == 0)
            return;
        for (int bus = 0; bus <= SendBuses; ++bus) {
            auto* target = bus == 0 ? buffer.get() : sends[bus - 1];
            if (!target)
                continue;
            for (int channel = 0; channel < 2; ++channel) {
                auto* samples = target->getOutputBuffer(channel);
                for (int frame = 0; frame < count; ++frame)
                    samples[frame] += outgoingAudio[bus][2 * (outgoingRead + frame) + channel];
            }
        }
        outgoingRead += count;
    }
    static std::unique_ptr<PadEffects> buildReturn(const SendReturn& send) {
        if (std::none_of(send.inserts.begin(), send.inserts.end(),
                         [](const auto& insert) { return insert.effect != InsertEffect::None; }))
            return {};
        PadEdit edit;
        edit.inserts = send.inserts;
        return std::make_unique<PadEffects>(edit);
    }
    void mixReturns() {
        for (int bus = 0; bus < SendBuses; ++bus) {
            auto& send = returns[bus];
            if (!send.effects || !state.returns[bus].active())
                continue;
            bool input = false;
            for (int channel = 0; channel < 2; ++channel) {
                const auto* samples = send.buffer->getOutputBuffer(channel);
                input |= std::any_of(samples, samples + Block,
                                     [](float value) { return std::abs(value) > 1e-12f; });
            }
            if (input)
                send.tail = send.effects->tailBlocks(true);
            else if (send.tail > 0)
                --send.tail;
            if (!send.tail)
                continue;
            send.effects->render(*send.buffer);
            const float level = float(state.returns[bus].level);
            for (int channel = 0; channel < 2; ++channel) {
                auto* mix = buffer->getOutputBuffer(channel);
                const auto* wet = send.buffer->getOutputBuffer(channel);
                for (int frame = 0; frame < Block; ++frame)
                    if (std::isfinite(wet[frame]))
                        mix[frame] += wet[frame] * level;
            }
        }
    }
    void implColor(int program, int pad) { banks[program][pad].edit.color = (pad / 4) % 4; }
    void cancelPreparedProgram() {
        if (preparedProgram >= 0 && preparedProgram < Programs)
            for (int pad = 0; pad < Pads; ++pad)
                if (preparedEffects[pad])
                    banks[preparedProgram][pad].effects = std::move(preparedEffects[pad]);
        preparedProgram = -1;
        state.queuedProgram = -1;
    }
    void prepareProgram(int requested) {
        requested = std::clamp(requested, 0, Programs - 1);
        if (requested == preparedProgram)
            return;
        cancelPreparedProgram();
        if (requested == state.program)
            return;
        preparedProgram = requested;
        for (int pad = 0; pad < Pads; ++pad) {
            auto& stored = banks[requested][pad].effects;
            preparedEffects[pad] =
                stored ? std::move(stored) : std::make_unique<PadEffects>(banks[requested][pad].edit);
        }
    }
    void activatePreparedProgram() {
        if (preparedProgram < 0 || preparedProgram >= Programs || preparedProgram == state.program) {
            cancelPreparedProgram();
            return;
        }
        const int requested = preparedProgram, previous = state.program;
        stopMidiVoices();
        for (int pad = 0; pad < Pads; ++pad) {
            players[pad]->stop();
            pendingPitch[pad].store(1000);
            ratchetRemaining[pad] = 0;
            gateRemaining[pad] = 0;
            auto& oldPad = banks[previous][pad];
            auto& oldLayer = oldPad.layers[oldPad.activeLayer];
            oldLayer.file = players[pad]->replaceFile({});
            oldLayer.loaded = loaded[pad];
            oldPad.effects = std::move(players[pad]->effects);
            auto& newPad = banks[requested][pad];
            newPad.activeLayer = std::clamp(newPad.activeLayer, 0, PadLayers - 1);
            auto& newLayer = newPad.layers[newPad.activeLayer];
            players[pad]->replaceFile(std::move(newLayer.file));
            loaded[pad] = newLayer.loaded;
            players[pad]->effects = std::move(preparedEffects[pad]);
            state.edits[pad] = newPad.edit;
            state.active[pad] = false;
            state.progress[pad] = 0;
            players[pad]->edit = newPad.edit;
            players[pad]->resetMix();
        }
        state.program = requested;
        preparedProgram = -1;
        state.queuedProgram = -1;
        for (auto& pad : appliedEffectAutomation)
            for (auto& slot : pad)
                slot.fill(-2);
    }
    bool midiProgram() const { return state.programs[state.program].type == ProgramType::Midi; }
    int midiPadNote(int pad, int pitch = 0) const {
        return std::clamp(state.programs[state.program].midiFirstNote + pad + pitch, 0, 127);
    }
    void sendMidi(int status, int data1, int data2) {
        if (offlineRender)
            return;
        if (midiMessageCount == int(midiMessages.size())) {
            midiMessageCount = 0;
            for (int channel = 0; channel < 16; ++channel)
                midiMessages[midiMessageCount++] = uint32_t((0xb0 | channel) | (120 << 8));
            midiVoices = {};
        }
        midiMessages[midiMessageCount++] = uint32_t(status | (data1 << 8) | (data2 << 16));
    }
    void stopMidiNote(int note, int channel = -1) {
        if (channel < 0)
            channel = state.programs[state.program].midiChannel - 1;
        auto& voice = midiVoices[channel][note];
        if (voice.channel >= 0)
            sendMidi(0x80 | channel, note, 0);
        voice = {};
    }
    void stopMidiVoices() {
        for (int channel = 0; channel < 16; ++channel)
            for (int note = 0; note < 128; ++note)
                stopMidiNote(note, channel);
    }
    void startMidiNote(int note, int velocity, int gate = 0, uint64_t token = 0, int program = -1) {
        if (offlineRender)
            return;
        const int channel = state.programs[program < 0 ? state.program : program].midiChannel - 1;
        stopMidiNote(note, channel);
        sendMidi(0x90 | channel, note, velocity);
        midiVoices[channel][note] = {token, channel, gate};
    }
    int selectLayer(int pad, int velocity, int program = -1) {
        auto& bank = banks[program < 0 ? state.program : program][pad];
        std::array<int, PadLayers> valid{};
        int count = 0;
        for (int layer = 0; layer < PadLayers; ++layer)
            if (bank.layers[layer].loaded)
                valid[count++] = layer;
        if (!count)
            return -1;
        if (bank.edit.layerPlay == LayerPlayType::Velocity) {
            for (int i = 0; i < count; ++i) {
                const auto& candidate = bank.layers[valid[i]];
                if (velocity >= candidate.velocityStart && velocity <= candidate.velocityEnd)
                    return valid[i];
            }
            return valid[0];
        }
        if (bank.edit.layerPlay == LayerPlayType::Cycle) {
            bank.cycleLayer = (bank.cycleLayer + 1) % count;
            return valid[bank.cycleLayer];
        }
        randomState = randomState * 1664525u + 1013904223u;
        return valid[(randomState >> 16) % uint32_t(count)];
    }
    int keyZoneForNote(int note, int program = -1) const {
        if (program < 0)
            program = state.program;
        int selected = -1, nearest = 128;
        for (int pad = 0; pad < Pads; ++pad) {
            const auto& bank = banks[program][pad];
            if (note < bank.zone.low || note > bank.zone.high)
                continue;
            const int distance = std::abs(bank.zone.root - note);
            if (distance >= nearest)
                continue;
            if (std::none_of(bank.layers.begin(), bank.layers.end(),
                             [](const auto& layer) { return layer.loaded; }))
                continue;
            selected = pad;
            nearest = distance;
        }
        return selected;
    }
    void triggerPad(int pad, int pitch, int velocity, bool extendedPitch = false, int delay = 0) {
        if (midiProgram()) {
            startMidiNote(midiPadNote(pad, pitch), velocity, 1);
            return;
        }
        auto& bank = banks[state.program][pad];
        const int layer = selectLayer(pad, velocity);
        if (layer < 0)
            return;
        if (bank.edit.mute)
            return;
        const bool clipLoop = state.programs[state.program].type == ProgramType::Clip &&
                              bank.edit.samplePlay == SamplePlayType::NoteOn;
        if (clipLoop && players[pad]->isLoopPlaying()) {
            players[pad]->release();
            return;
        }
        if (bank.edit.chokeGroup >= 0)
            for (int other = 0; other < Pads; ++other)
                if (other != pad && banks[state.program][other].edit.chokeGroup == bank.edit.chokeGroup)
                    players[other]->stop();
        if (layer != bank.activeLayer) {
            auto& previous = bank.layers[bank.activeLayer];
            previous.file = players[pad]->replaceFile({});
            previous.loaded = loaded[pad];
            bank.activeLayer = layer;
            auto& selected = bank.layers[layer];
            players[pad]->replaceFile(std::move(selected.file));
            loaded[pad] = selected.loaded;
        }
        const auto& selected = bank.layers[layer];
        const double velocityGain = bank.edit.layerPlay == LayerPlayType::Velocity ? 1. : velocity / 127.;
        players[pad]->trigger(pitch, velocityGain, selected.reverse, extendedPitch, clipLoop, delay);
    }
    int triggerMelody(int pad, int note, int root, int velocity, uint64_t token, const StepEvent& event = {},
                      double interval = 0., int delay = 0) {
        if (midiProgram()) {
            startMidiNote(note, velocity, token ? 0 : event.length, token);
            return pad;
        }
        const bool keygroup = state.programs[state.program].keyZones;
        if (keygroup) {
            const int zone = keyZoneForNote(note);
            if (zone < 0)
                return pad;
            pad = zone;
            root = banks[state.program][pad].zone.root;
        }
        auto& bank = banks[state.program][pad];
        if (bank.edit.mute)
            return pad;
        const int layer = selectLayer(pad, velocity);
        if (layer < 0)
            return pad;
        if (bank.edit.chokeGroup >= 0)
            for (int other = 0; other < Pads; ++other)
                if (other != pad && banks[state.program][other].edit.chokeGroup == bank.edit.chokeGroup)
                    players[other]->stop();
        auto& player = *players[pad];
        const auto& selected = bank.layers[layer];
        const auto* file = layer == bank.activeLayer ? player.file() : selected.file.get();
        if (file) {
            player.projectTempo =
                state.tempoAtBar(state.sequence, state.playing ? state.playBar : state.viewBar);
            const double gain = bank.edit.layerPlay == LayerPlayType::Velocity ? 1. : velocity / 127.;
            const int pitch = token && !keygroup ? std::clamp(note - root, -48, 48) : note - root;
            player.triggerMelody(file, pitch, gain, selected.reverse, token, event, interval, keygroup,
                                 nullptr, delay);
        }
        return pad;
    }
    PadPlayback& routedVoice(int track, int program, int pad) {
        auto& voice = *routedPlayers[track];
        const auto& edit = banks[program][pad].edit;
        bool differentEffects = false;
        for (int slot = 0; slot < InsertSlots; ++slot)
            differentEffects |= voice.effects->types[slot] != edit.inserts[slot].effect;
        if (differentEffects)
            voice.effects = std::make_unique<PadEffects>(edit);
        else
            voice.effects->sync(edit);
        voice.edit = edit;
        routedPrograms[track] = program;
        routedPads[track] = state.sequences[state.sequence].tracks[track].sourcePad;
        return voice;
    }
    std::shared_ptr<const AudioFile<float>> routedSample(int program, int pad, int layer) const {
        const auto& bank = banks[program][pad];
        if (program == state.program && layer == bank.activeLayer)
            return players[pad]->sharedFile();
        return bank.layers[layer].file;
    }
    BankPad capturePad(int pad, int program = -1) const {
        if (program < 0)
            program = state.program;
        const auto& source = banks[program][pad];
        BankPad copy;
        copy.edit = source.edit;
        copy.zone = source.zone;
        copy.layers = source.layers;
        copy.layers[source.activeLayer].file = routedSample(program, pad, source.activeLayer);
        return copy;
    }
    void installEditedPad(int program, int pad, BankPad& incoming) {
        auto& current = banks[program][pad];
        if (program == state.program) {
            auto& player = *players[pad];
            player.stop();
            pendingPitch[pad].store(1000);
            gateRemaining[pad] = ratchetRemaining[pad] = 0;
            current.layers[current.activeLayer].file = player.replaceFile(std::move(incoming.layers[0].file));
            current.effects = std::move(player.effects);
            player.effects = std::move(incoming.effects);
            player.edit = incoming.edit;
            player.resetMix();
            loaded[pad] = incoming.layers[0].loaded;
            state.edits[pad] = incoming.edit;
            state.active[pad] = false;
            state.progress[pad] = 0.;
            for (auto& slot : appliedEffectAutomation[pad])
                slot.fill(-2);
            clearPadMeters(pad);
        } else if (program == preparedProgram) {
            preparedEffects[pad].swap(incoming.effects);
            current.effects.swap(incoming.effects);
        }
        // Keep the retired sample and processor alive until the caller unlocks audio.
        std::swap(current, incoming);
    }
    bool replacePad(int program, int pad, BankPad incoming, std::string& error) {
        auto retiredEffects = std::make_unique<PadEffects>(incoming.edit);
        BankPad retiredBank;
        std::shared_ptr<const AudioFile<float>> retiredFile;
        {
            std::scoped_lock lock(mutex, metadataMutex, audioMutex);
            if (state.program != program) {
                error = "Le Program actif a changé. Sélectionne à nouveau le pad de destination.";
                return false;
            }
            auto& target = banks[program][pad];
            auto& player = *players[pad];
            player.stop();
            player.stopMelody();
            pendingPitch[pad].store(1000);
            ratchetRemaining[pad] = 0;
            gateRemaining[pad] = 0;
            retiredBank = std::move(target);
            retiredFile = player.replaceFile(std::move(incoming.layers[0].file));
            target = std::move(incoming);
            const auto& primary = target.layers[0];
            loaded[pad] = primary.loaded;
            player.edit = target.edit;
            player.effects.swap(retiredEffects);
            player.resetMix();
            state.names[pad] = primary.name;
            state.paths[pad] = primary.path;
            state.waveforms[pad] = primary.waveform;
            state.durations[pad] = primary.duration;
            state.edits[pad] = target.edit;
            state.active[pad] = false;
            state.progress[pad] = 0;
            for (int layer = 0; layer < PadLayers; ++layer) {
                const auto& item = target.layers[layer];
                state.layers[pad][layer] = {item.name,        item.path,    item.duration, item.velocityStart,
                                            item.velocityEnd, item.reverse, item.loaded};
            }
            for (auto& slot : appliedEffectAutomation[pad])
                slot.fill(-2);
        }
        return true;
    }
    int triggerTrack(int track, int note, const StepEvent& event, double interval, int delay,
                     uint64_t token = 0, int root = -1) {
        const auto& sequence = state.sequences[state.sequence];
        if (root < 0)
            root = sequence.rootNote;
        const auto& route = sequence.tracks[track];
        const int program = route.programOverride;
        if (program < 0) {
            if (note >= 0)
                return triggerMelody(track, note, root, event.velocity, token, event, interval, delay);
            triggerPad(track, 0, event.velocity, false, delay);
            return track;
        }
        const auto& definition = state.programs[program];
        if (definition.type == ProgramType::Midi) {
            const int key = note < 0 ? std::clamp(definition.midiFirstNote + route.sourcePad, 0, 127) : note;
            startMidiNote(key, event.velocity, token ? 0 : event.length, token, program);
            return track;
        }
        int pad = route.sourcePad;
        int pitch = note < 0 ? 0 : note - root;
        if (note >= 0 && definition.keyZones) {
            pad = keyZoneForNote(note, program);
            if (pad < 0)
                return track;
            pitch = note - banks[program][pad].zone.root;
        }
        auto& bank = banks[program][pad];
        if (bank.edit.mute)
            return track;
        const int layerIndex = selectLayer(pad, event.velocity, program);
        if (layerIndex < 0)
            return track;
        auto source = routedSample(program, pad, layerIndex);
        if (!source)
            return track;
        const bool backwards = bank.layers[layerIndex].reverse;
        auto& voice = routedVoice(track, program, pad);
        const double gain = bank.edit.layerPlay == LayerPlayType::Velocity ? 1. : event.velocity / 127.;
        if (note >= 0) {
            const auto* file = source.get();
            voice.triggerMelody(file, pitch, gain, backwards, token, event, interval, definition.keyZones,
                                nullptr, delay, std::move(source));
        } else {
            const bool loop =
                definition.type == ProgramType::Clip && bank.edit.samplePlay == SamplePlayType::NoteOn;
            if (loop && voice.isLoopPlaying()) {
                voice.release();
                return track;
            }
            if (voice.file() != source.get())
                voice.replaceFile(std::move(source));
            voice.trigger(0, gain, backwards, false, loop, delay);
        }
        return track;
    }
    void resetRoutedVoice(int track) {
        auto& voice = *routedPlayers[track];
        voice.stop();
        voice.replaceFile({});
        routedPrograms[track] = -1;
    }
    void triggerAudioRegion(const AudioRegion& region, int duration, int delay) {
        const auto& route = state.sequences[state.sequence].tracks[region.pad];
        const bool routed = route.programOverride >= 0;
        const int program = routed ? route.programOverride : state.program;
        const int pad = routed ? route.sourcePad : region.pad;
        if (state.programs[program].type != ProgramType::Audio)
            return;
        const auto& bank = banks[program][pad];
        const auto& layer = bank.layers[0];
        if (!layer.loaded || bank.edit.mute)
            return;
        auto source = routedSample(program, pad, 0);
        if (!source)
            return;
        auto& player = routed ? routedVoice(region.pad, program, pad) : *players[pad];
        StepEvent event;
        event.length = duration;
        const auto* file = source.get();
        player.triggerMelody(file, 0, 1., layer.reverse, 0, event, 0., false, &region, delay,
                             std::move(source));
    }
    void triggerArpeggio(int pad, int note, int root, int velocity) {
        if (state.sequences[state.sequence].tracks[pad].programOverride >= 0) {
            StepEvent event;
            event.velocity = velocity;
            triggerTrack(pad, note, event, 0., 0, 0, root);
            return;
        }
        if (midiProgram()) {
            startMidiNote(note, velocity, 1);
            return;
        }
        const bool keygroup = state.programs[state.program].keyZones;
        if (keygroup) {
            pad = keyZoneForNote(note);
            if (pad < 0)
                return;
            root = banks[state.program][pad].zone.root;
        }
        triggerPad(pad, note - root, velocity, keygroup);
    }
    void resetArpeggio() {
        arpHeld.fill(0);
        arpIndex = -1;
        ++arpGeneration;
    }
    // Caller holds mutex. Held peaks belong to the previous pad gain/FX.
    void clearPadMeters(int pad) {
        state.trackPeaks[pad] = state.trackMeters[pad] = 0;
        trackMeterHold[pad] = 0;
        state.mixPeak = state.preLimiterPeak = state.peak = state.limiterReductionDb = 0;
        mixMeterHold = preMeterHold = outMeterHold = 0;
    }
    // These helpers are called with mutex held.
    void queuePadPress(int pad, int pitch, int velocity) {
        heldPitch[pad].store(pitch);
        pendingVelocity[pad].store(velocity);
        const auto play = state.edits[pad].samplePlay;
        const auto& program = state.programs[state.program];
        if (program.type != ProgramType::Clip) {
            pendingPitch[pad].store(play == SamplePlayType::NoteOff ? 1000 : pitch);
            return;
        }
        // Two toggles before the same launch point cancel one another.
        const bool cancel = state.playing && program.clipLaunchDivision && play == SamplePlayType::NoteOn &&
                            pendingPitch[pad].load() != 1000;
        pendingPitch[pad].store(cancel ? 1000 : pitch);
    }
    void releasePad(int pad) {
        if (midiProgram()) {
            stopMidiNote(midiPadNote(pad, heldPitch[pad].load()));
            return;
        }
        if (state.programs[state.program].type == ProgramType::Clip)
            return;
        const auto play = state.edits[pad].samplePlay;
        pendingPitch[pad].store(1000);
        if (play == SamplePlayType::NoteOn)
            players[pad]->release();
        else if (play == SamplePlayType::NoteOff)
            triggerPad(pad, heldPitch[pad].load(), pendingVelocity[pad].exchange(127));
    }
    void cancelMelodyEdits(int sequence, int first = 0, int end = MaxSequenceSteps) {
        heldMelody.erase(std::remove_if(heldMelody.begin(), heldMelody.end(),
                                        [&](const auto& note) {
                                            return note.sequence == sequence && note.step >= first &&
                                                   note.step < end;
                                        }),
                         heldMelody.end());
    }
    auto findHeldMelody(int sequence, int step, int track, int note) {
        return std::find_if(heldMelody.begin(), heldMelody.end(), [&](const auto& held) {
            return held.sequence == sequence && held.step == step && held.track == track && held.note == note;
        });
    }
    void cancelMelodyNote(int sequence, int step, int track, int note) {
        const auto found = findHeldMelody(sequence, step, track, note);
        if (found != heldMelody.end())
            heldMelody.erase(found);
    }
    void discardExpiredMelody() {
        heldMelody.erase(std::remove_if(heldMelody.begin(), heldMelody.end(),
                                        [&](const auto& note) {
                                            return !note.id && note.suppressThrough < recordingClock;
                                        }),
                         heldMelody.end());
    }
    void reserveMelodyNote(HeldMelodyNote note) {
        discardExpiredMelody();
        const auto found = findHeldMelody(note.sequence, note.step, note.track, note.note);
        if (found == heldMelody.end())
            heldMelody.push_back(note);
        else
            *found = note;
    }
    bool consumeMelodySuppression(int sequence, int step, int track, int note) {
        const auto held = findHeldMelody(sequence, step, track, note);
        if (held == heldMelody.end())
            return false;
        const bool sounded = held->suppressThrough >= recordingClock;
        held->suppressThrough = -1;
        if (!held->id)
            heldMelody.erase(held);
        return sounded;
    }
    bool finishHeldMelody(HeldMelodyNote& held) {
        if (!held.id)
            return false;
        held.id = 0;
        auto* lane = state.sequences[held.sequence].melodyLane(held.track);
        auto* event = lane ? lane->melodyEvent(held.step, held.note) : nullptr;
        if (!event)
            return false;
        const int length =
            std::clamp(int(std::lround(std::clamp(recordingClock - held.pressedAt, 0., 16.))), 1, 16);
        const bool changed = event->length != length;
        event->length = length;
        return changed;
    }
    bool finishMelodyStep(int sequence, int step, uint64_t id) {
        const auto held = std::find_if(heldMelody.begin(), heldMelody.end(), [&](const auto& note) {
            return note.id == id && note.sequence == sequence && note.step == step;
        });
        if (held == heldMelody.end())
            return false;
        const bool changed = finishHeldMelody(*held);
        if (held->suppressThrough < recordingClock)
            heldMelody.erase(held);
        return changed;
    }
    void finishMelodyRecording(bool clearSuppression) {
        for (auto& note : heldMelody)
            finishHeldMelody(note);
        if (clearSuppression)
            heldMelody.clear();
        else
            discardExpiredMelody();
    }
    bool installSample(SampleReplacement target, const std::string& path,
                       std::shared_ptr<const AudioFile<float>> file, std::string& error);
    ~Impl() {
        graph->teardown();
        for (auto& send : returns)
            send.buffer.reset();
        buffer.reset();
        graph.reset();
    }
};
Engine::Engine() : impl(std::make_unique<Impl>()) {}
Engine::~Engine() = default;
void Engine::resetProject() {
    impl = std::make_unique<Impl>();
}
bool Engine::load(int pad, const std::string& path, std::string& error, bool preserveEdit) {
    return loadLayerImpl(pad, 0, path, error, !preserveEdit);
}
bool Engine::loadLayer(int pad, int layer, const std::string& path, std::string& error) {
    return loadLayerImpl(pad, layer, path, error, false);
}
bool Engine::relocateSampleReferences(const std::string& from, const std::string& to, bool directory,
                                      int copiedPad) {
    if (from.empty() || to.empty() || copiedPad >= Pads)
        return false;
    namespace fs = std::filesystem;
    const auto source = fs::absolute(fs::u8path(from)).lexically_normal();
    const auto destination = fs::absolute(fs::u8path(to)).lexically_normal();
    const auto relocate = [&](const std::string& path) {
        if (path.empty())
            return fs::path{};
        return pathAfterLibraryMove(fs::absolute(fs::u8path(path)), source, destination, directory);
    };
    bool changed = false;
    std::scoped_lock lock(impl->mutex, impl->metadataMutex);
    const int active = impl->state.program;
    for (int program = 0; program < Programs; ++program)
        for (int pad = 0; pad < Pads; ++pad) {
            if (copiedPad >= 0 && (program != active || pad != copiedPad))
                continue;
            auto& bank = impl->banks[program][pad];
            for (int layer = 0; layer < (copiedPad >= 0 ? 1 : PadLayers); ++layer) {
                auto& item = bank.layers[layer];
                const auto mapped = relocate(item.path);
                if (mapped.empty() || item.path == mapped.u8string())
                    continue;
                item.path = mapped.u8string();
                item.name = mapped.stem().u8string();
                if (program == active && layer == 0) {
                    impl->state.paths[pad] = item.path;
                    impl->state.names[pad] = item.name;
                }
                changed = true;
            }
            if (copiedPad < 0 && bank.sampleUndo) {
                const auto mapped = relocate(bank.sampleUndo->path);
                if (!mapped.empty())
                    bank.sampleUndo->path = mapped.u8string();
            }
        }
    return changed;
}
bool Engine::loadLayerImpl(int pad, int layer, const std::string& path, std::string& error, bool resetEdit) {
    if (pad < 0 || pad >= Pads || layer < 0 || layer >= PadLayers) {
        error = "Pad ou couche invalide.";
        return false;
    }
    try {
        int program;
        double projectTempo;
        {
            std::lock_guard<std::mutex> lock(impl->mutex);
            program = impl->state.program;
            if (impl->state.queuedProgram >= 0 && impl->state.queuedProgram != program) {
                error = "Attends l'activation du bloc avant de charger le WAV.";
                return false;
            }
            projectTempo = impl->state.playbackTempo();
        }
        auto file = decode(path);
        Impl::SampleReplacement target{program, pad, layer};
        target.resetEdit = resetEdit;
        double sourceBpm = 0;
        if (layer == 0 &&
            detectLoopAndBpm(path, double(file->samples[0].size()) / Rate, projectTempo, sourceBpm))
            target.detectedBpm = sourceBpm;
        return impl->installSample(std::move(target), path, std::move(file), error);
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}
bool Engine::Impl::installSample(SampleReplacement target, const std::string& path,
                                 std::shared_ptr<const AudioFile<float>> file, std::string& error) {
    const int program = target.program, pad = target.pad, layer = target.layer;
    std::vector<float> waveform(320, 0);
    const auto& samples = file->samples[0];
    for (size_t i = 0; i < samples.size(); ++i) {
        const size_t point = std::min<size_t>(319, i * 320 / samples.size());
        waveform[point] = std::max(waveform[point], std::abs(samples[i]));
    }
    auto layerName = std::filesystem::u8path(path).stem().u8string();
    auto layerPath = path;
    auto primaryName = layer == 0 ? layerName : std::string{};
    auto primaryPath = layer == 0 ? path : std::string{};
    auto primaryWaveform = layer == 0 ? waveform : std::vector<float>{};
    const double duration = double(samples.size()) / Rate;
    // Prepare the new chain before locking or publishing any pad change.
    auto replacementEffects = target.resetEdit ? std::make_unique<PadEffects>(PadEdit{}) : nullptr;
    std::shared_ptr<const AudioFile<float>> retired;
    {
        std::scoped_lock lock(mutex, metadataMutex, audioMutex);
        if (state.program != program) {
            error = "Le Program actif a changé pendant le chargement.";
            return false;
        }
        auto& bank = banks[program][pad];
        auto& destination = bank.layers[layer];
        if (!target.expectedSource.empty() && destination.path != target.expectedSource) {
            error = "Le sample du pad a changé pendant l'édition.";
            return false;
        }
        auto& player = *players[pad];
        player.stopMelody();
        const bool wasLoaded = destination.loaded;
        destination.name = std::move(layerName);
        destination.path = std::move(layerPath);
        destination.waveform = std::move(waveform);
        destination.duration = duration;
        destination.loaded = true;
        if (layer == bank.activeLayer) {
            retired = player.replaceFile(std::move(file));
            loaded[pad] = true;
        } else {
            retired = std::move(destination.file);
            destination.file = std::move(file);
        }
        if (!wasLoaded) {
            std::array<int, PadLayers> valid{};
            int count = 0;
            for (int i = 0; i < PadLayers; ++i)
                if (bank.layers[i].loaded)
                    valid[count++] = i;
            for (int i = 0; i < count; ++i) {
                bank.layers[valid[i]].velocityStart = 1 + i * 127 / count;
                bank.layers[valid[i]].velocityEnd = (i + 1) * 127 / count;
            }
        }
        if (layer == 0) {
            auto edit = target.resetEdit && !state.programs[program].keyZones ? PadEdit{} : bank.edit;
            edit.color = bank.edit.color;
            if (target.expectedSource.empty()) {
                edit.loopSync = target.detectedBpm.has_value();
                if (target.detectedBpm)
                    edit.sourceBpm = *target.detectedBpm;
            } else {
                edit.start = target.region.start;
                edit.end = target.region.end;
                if (target.detectedBpm)
                    edit.sourceBpm = *target.detectedBpm;
            }
            bank.sampleUndo = std::move(target.undo);
            bank.edit = state.edits[pad] = player.edit = edit;
            state.names[pad] = std::move(primaryName);
            state.paths[pad] = std::move(primaryPath);
            state.waveforms[pad] = std::move(primaryWaveform);
            state.durations[pad] = duration;
        }
        if (replacementEffects) {
            player.effects.swap(replacementEffects);
            for (auto& slot : appliedEffectAutomation[pad])
                slot.fill(-2);
            clearPadMeters(pad);
        }
        state.active[pad] = false;
        state.progress[pad] = 0;
    }
    return true;
}
#include "sample_edit.inc"
struct Engine::PreviewSample {
    std::shared_ptr<const AudioFile<float>> file;
};
std::shared_ptr<const Engine::PreviewSample> Engine::readPreview(const std::string& path,
                                                                 std::string& error) {
    try {
        return std::make_shared<const PreviewSample>(PreviewSample{decode(path)});
    } catch (const std::exception& e) {
        error = e.what();
        return {};
    }
}
void Engine::playPreview(const PreviewSample& sample) {
    std::shared_ptr<const AudioFile<float>> retired;
    {
        std::lock_guard<std::mutex> lock(impl->audioMutex);
        auto& player = *impl->previewPlayer;
        player.stop();
        retired = player.replaceFile(sample.file);
        player.edit = {};
        player.resetMix();
        player.trigger();
    }
}
bool Engine::preview(const std::string& path, std::string& error) {
    const auto sample = readPreview(path, error);
    if (!sample)
        return false;
    playPreview(*sample);
    return true;
}
void Engine::stopPreview() {
    std::lock_guard<std::mutex> lock(impl->audioMutex);
    impl->previewPlayer->stop();
}
void Engine::trigger(int pad) {
    triggerPitch(pad, 0);
}
void Engine::triggerPitch(int pad, int semitones) {
    triggerVelocity(pad, semitones, 127);
}
void Engine::triggerVelocity(int pad, int semitones, int velocity) {
    if (pad < 0 || pad >= Pads)
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    if (impl->midiProgram()) {
        impl->heldPitch[pad].store(std::clamp(semitones, -48, 48));
        impl->startMidiNote(impl->midiPadNote(pad, impl->heldPitch[pad].load()),
                            std::clamp(velocity, 1, 127));
        return;
    }
    impl->queuePadPress(pad, std::clamp(semitones, -48, 48), std::clamp(velocity, 1, 127));
}
void Engine::release(int pad) {
    if (pad < 0 || pad >= Pads)
        return;
    std::scoped_lock lock(impl->mutex, impl->audioMutex);
    impl->releasePad(pad);
}
void Engine::releasePerformancePad(int) {
    int source = 0;
    {
        std::lock_guard<std::mutex> lock(impl->mutex);
        source = impl->state.sequences[impl->state.sequence].sourcePad;
    }
    release(source);
}
void Engine::setEdit(int pad, const PadEdit& requested, int program) {
    if (pad < 0 || pad >= Pads || !validVoiceEnvelopeSettings(requested))
        return;
    const double values[] = {requested.start,     requested.end,       requested.gain,      requested.pan,
                             requested.semitones, requested.fadeMs,    requested.attack,    requested.decay,
                             requested.sustain,   requested.release,   requested.sourceBpm, requested.lfoRate,
                             requested.lfoPitch,  requested.lfoFilter, requested.lfoLevel,  requested.lfoPan};
    for (double v : values)
        if (!std::isfinite(v))
            return;
    PadEdit edit = requested;
    edit.start = std::clamp(edit.start, 0., .999);
    edit.end = std::clamp(edit.end, edit.start + .001, 1.);
    edit.gain = std::clamp(edit.gain, 0., 2.);
    edit.pan = std::clamp(edit.pan, -1., 1.);
    edit.semitones = std::clamp(edit.semitones, -24., 24.);
    edit.fadeMs = std::clamp(edit.fadeMs, 0., 20.);
    edit.attack = std::clamp(edit.attack, 0., 1.);
    edit.decay = std::clamp(edit.decay, 0., 1.);
    edit.sustain = std::clamp(edit.sustain, 0., 1.);
    edit.release = std::clamp(edit.release, 0., 1.);
    edit.sourceBpm = std::clamp(edit.sourceBpm, 40., 240.);
    edit.lfoShape = std::clamp(edit.lfoShape, 0, 4);
    edit.lfoRate = std::clamp(edit.lfoRate, .1, 20.);
    edit.lfoPitch = std::clamp(edit.lfoPitch, 0., 12.);
    edit.lfoFilter = std::clamp(edit.lfoFilter, 0., 1.);
    edit.lfoLevel = std::clamp(edit.lfoLevel, 0., 1.);
    edit.lfoPan = std::clamp(edit.lfoPan, 0., 1.);
    edit.samplePlay = SamplePlayType(
        std::clamp(int(edit.samplePlay), int(SamplePlayType::OneShot), int(SamplePlayType::NoteOn)));
    edit.layerPlay =
        LayerPlayType(std::clamp(int(edit.layerPlay), int(LayerPlayType::Cycle), int(LayerPlayType::Random)));
    edit.chokeGroup = std::clamp(edit.chokeGroup, -1, 15);
    edit.color = std::clamp(edit.color, 0, PadColors - 1);
    for (auto& insert : edit.inserts) {
        int type = int(insert.effect);
        if (type < int(InsertEffect::None) || type >= int(InsertEffect::Count))
            return;
        for (double& value : insert.parameters) {
            if (!std::isfinite(value))
                return;
            value = std::clamp(value, 0., 1.);
        }
    }
    bool rebuild = false;
    {
        std::lock_guard<std::mutex> lock(impl->mutex);
        if (program < 0)
            program = impl->state.program;
        if (program >= Programs || !impl->state.programs[program].used)
            return;
        for (int slot = 0; slot < InsertSlots; ++slot)
            rebuild |= impl->banks[program][pad].edit.inserts[slot].effect != edit.inserts[slot].effect;
    }
    std::unique_ptr<PadEffects> replacement;
    if (rebuild)
        replacement = std::make_unique<PadEffects>(edit);
    std::scoped_lock lock(impl->mutex, impl->audioMutex);
    auto& bank = impl->banks[program][pad];
    bank.edit = edit;
    if (program != impl->state.program) {
        auto& effects = program == impl->preparedProgram ? impl->preparedEffects[pad] : bank.effects;
        if (replacement)
            effects.swap(replacement);
        else if (effects)
            effects->sync(edit);
        return;
    }
    if (edit.samplePlay != SamplePlayType::NoteOn)
        impl->players[pad]->setLooping(false);
    impl->state.edits[pad] = edit;
    impl->banks[impl->state.program][pad].edit = edit;
    impl->players[pad]->edit = edit;
    if (edit.mute)
        impl->players[pad]->stop();
    if (replacement)
        impl->players[pad]->effects.swap(replacement);
    else
        impl->players[pad]->effects->sync(edit);
    for (auto& slot : impl->appliedEffectAutomation[pad])
        slot.fill(-2);
    // A held peak from the previous gain/FX setting is no longer meaningful.
    // Clear it immediately so lowering a pad does not keep showing a red value
    // for seconds and falsely suggest that the new setting still clips.
    impl->clearPadMeters(pad);
}
void Engine::setLayerVelocityRange(int pad, int layer, int start, int end) {
    if (pad < 0 || pad >= Pads || layer < 0 || layer >= PadLayers)
        return;
    start = std::clamp(start, 1, 127);
    end = std::clamp(end, start, 127);
    std::scoped_lock lock(impl->mutex, impl->metadataMutex);
    auto& item = impl->banks[impl->state.program][pad].layers[layer];
    item.velocityStart = start;
    item.velocityEnd = end;
}
void Engine::setLayerReverse(int pad, int layer, bool reverse) {
    if (pad < 0 || pad >= Pads || layer < 0 || layer >= PadLayers)
        return;
    std::scoped_lock lock(impl->mutex, impl->metadataMutex);
    impl->banks[impl->state.program][pad].layers[layer].reverse = reverse;
}
PadEdit Engine::padEdit(int pad, int program) {
    std::lock_guard<std::mutex> lock(impl->mutex);
    if (program < 0 || program >= Programs)
        program = impl->state.program;
    return impl->banks[program][std::clamp(pad, 0, Pads - 1)].edit;
}
void Engine::setPadLevel(int pad, double level) {
    if (pad < 0 || pad >= Pads || !std::isfinite(level))
        return;
    auto edit = padEdit(pad);
    edit.gain = std::clamp(level, 0., 2.);
    setEdit(pad, edit);
}
void Engine::setPadPan(int pad, double pan) {
    if (pad < 0 || pad >= Pads || !std::isfinite(pan))
        return;
    auto edit = padEdit(pad);
    edit.pan = std::clamp(pan, -1., 1.);
    setEdit(pad, edit);
}
void Engine::setPadMute(int pad, bool mute) {
    if (pad < 0 || pad >= Pads)
        return;
    std::array<int, Pads> targets{};
    int count = 0;
    {
        std::lock_guard<std::mutex> lock(impl->mutex);
        const auto& edits = impl->state.edits;
        const int group = edits[pad].chokeGroup;
        if (group < 0)
            targets[count++] = pad;
        else
            for (int candidate = 0; candidate < Pads; ++candidate)
                if (edits[candidate].chokeGroup == group)
                    targets[count++] = candidate;
    }
    const auto current = snapshot();
    for (int index = 0; index < count; ++index) {
        const int target = targets[index];
        auto edit = current.edits[target];
        edit.mute = mute;
        setEdit(target, edit);
    }
}
void Engine::togglePadMute(int pad) {
    if (pad < 0 || pad >= Pads)
        return;
    const auto current = snapshot();
    setPadMute(pad, !current.edits[pad].mute);
}
void Engine::setInsertEffect(int pad, int slot, InsertEffect effect) {
    if (pad < 0 || pad >= Pads || slot < 0 || slot >= InsertSlots)
        return;
    PadEdit edit;
    {
        std::lock_guard<std::mutex> lock(impl->mutex);
        edit = impl->state.edits[pad];
    }
    edit.inserts[slot] = defaultInsertState(effect);
    setEdit(pad, edit);
}
void Engine::setInsertBypass(int pad, int slot, bool bypass) {
    if (pad < 0 || pad >= Pads || slot < 0 || slot >= InsertSlots)
        return;
    PadEdit edit;
    {
        std::lock_guard<std::mutex> lock(impl->mutex);
        edit = impl->state.edits[pad];
    }
    edit.inserts[slot].bypass = bypass;
    setEdit(pad, edit);
}
void Engine::setInsertsBypass(int pad, bool bypass) {
    if (pad < 0 || pad >= Pads)
        return;
    PadEdit edit;
    {
        std::lock_guard<std::mutex> lock(impl->mutex);
        edit = impl->state.edits[pad];
    }
    edit.insertsBypass = bypass;
    setEdit(pad, edit);
}
void Engine::setInsertParameter(int pad, int slot, int parameter, double value) {
    if (pad < 0 || pad >= Pads || slot < 0 || slot >= InsertSlots || !std::isfinite(value))
        return;
    std::scoped_lock lock(impl->mutex, impl->audioMutex);
    auto& edit = impl->state.edits[pad];
    auto& insert = edit.inserts[slot];
    if (parameter < 0 || parameter >= insertParameterCount(insert.effect))
        return;
    value = std::clamp(value, 0., 1.);
    if (insert.parameters[parameter] == value)
        return;
    insert.parameters[parameter] = value;
    impl->banks[impl->state.program][pad].edit.inserts[slot].parameters[parameter] = value;
    auto& player = *impl->players[pad];
    player.edit.inserts[slot].parameters[parameter] = value;
    player.effects->setEffectParameter(slot, parameter, float(value));
    impl->appliedEffectAutomation[pad][slot][parameter] = -2;
    impl->clearPadMeters(pad);
}
namespace {
constexpr std::array<int, 7> MajorScale = {0, 2, 4, 5, 7, 9, 11};
constexpr std::array<int, 7> MinorScale = {0, 2, 3, 5, 7, 8, 10};
constexpr std::array<int, Pads> ProgressionDegrees = {
    0, 4, 5, 3, // I–V–VI–IV
    5, 3, 0, 4, // VI–IV–I–V
    1, 4, 0, 5, // II–V–I–VI
    0, 5, 1, 4  // I–VI–II–V
};
int scaleOffset(bool minor, int degree) {
    return (minor ? MinorScale : MajorScale)[degree % 7] + 12 * (degree / 7);
}
int mappedPerformanceNote(PerformanceMode mode, int root, int pad) {
    const bool tonal = mode == PerformanceMode::Major || mode == PerformanceMode::Minor;
    const int offset = tonal ? scaleOffset(mode == PerformanceMode::Minor, pad) : pad;
    return std::clamp(root + offset, 0, 127);
}
} // namespace
MelodyNotes chordForPad(const SequenceData& sequence, int pad, int playedNote) {
    MelodyNotes notes = NoMelodyNotes;
    const auto& settings = sequence.chords;
    if (settings.bank == ChordBank::Free) {
        if (playedNote < 0 && (pad < 0 || pad >= Pads))
            return notes;
        const int root =
            playedNote >= 0 ? playedNote : mappedPerformanceNote(sequence.mode, sequence.rootNote, pad);
        const int third = sequence.mode == PerformanceMode::Minor ? 3 : 4;
        notes = {root, root + third, root + 7, -1};
    } else {
        if (pad < 0 || pad >= Pads)
            return notes;
        const int degree = settings.bank == ChordBank::Progressions ? ProgressionDegrees[pad] : pad;
        const int count = settings.sevenths ? PadChordVoices : 3;
        for (int voice = 0; voice < count; ++voice)
            notes[voice] = settings.tonic + scaleOffset(settings.minor, degree + 2 * voice);
    }
    for (int& note : notes)
        if (note > 127)
            note = -1;
    return notes;
}
int sequencerNote(const SequenceData& sequence, int pad) {
    if (pad < 0 || pad >= Pads)
        return 0;
    const auto& chords = sequence.chords;
    if (chords.bank == ChordBank::Free)
        return mappedPerformanceNote(sequence.mode, sequence.rootNote, pad);
    return std::clamp(chords.tonic + scaleOffset(chords.minor, pad), 0, 127);
}
void Engine::toggle(int p, int step, int sequenceIndex, int bar) {
    if (p < 0 || p >= Pads || step < 0 || step >= Steps || sequenceIndex >= Sequences)
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    const auto& state = impl->state;
    if (sequenceIndex < 0)
        sequenceIndex = state.sequence;
    auto& sequence = impl->state.sequences[sequenceIndex];
    const int absolute = (bar < 0 ? state.viewBar : bar) * Steps + step;
    if (!sequence.activeStep(absolute))
        return;
    if (sequence.mode == PerformanceMode::Drum) {
        sequence.drum[p].set(absolute, !sequence.drum[p][absolute]);
        if (!sequence.drum[p][absolute])
            sequence.drumEvents[p].set(absolute, {});
    } else {
        const int note = sequencerNote(sequence, p);
        impl->cancelMelodyNote(sequenceIndex, absolute, sequence.editMelodyTrack, note);
        if (!sequence.editMelody().removeMelodyNote(absolute, note)) {
            const auto event = sequence.editMelody().melody[absolute] < 0
                                   ? sequence.editMelody().melodyEvents[absolute]
                                   : StepEvent{};
            sequence.editMelody().putMelodyNote(absolute, note, event);
        }
    }
}
void Engine::setStepEvent(int track, int absoluteStep, const StepEvent& requested, bool melodic, int note,
                          int index) {
    if (index >= Sequences)
        return;
    if (track < 0 || track >= Pads || absoluteStep < 0 || absoluteStep >= MaxSequenceSteps)
        return;
    StepEvent event = requested;
    event.velocity = std::clamp(event.velocity, 1, 127);
    event.probability = std::clamp(event.probability, 0, 100);
    event.ratchet = std::clamp(event.ratchet, 1, 8);
    event.length = std::clamp(event.length, 1, 16);
    event.timingOffset = std::clamp(event.timingOffset, -TimingOffsetLimit, TimingOffsetLimit);
    std::lock_guard<std::mutex> lock(impl->mutex);
    if (index < 0)
        index = impl->state.sequence;
    auto& sequence = impl->state.sequences[index];
    if (!melodic) {
        sequence.drumEvents[track].set(absoluteStep, event);
        return;
    }
    const int pitch = note < 0 ? sequence.editMelody().melody[absoluteStep] : note;
    if (auto* existing = sequence.editMelody().melodyEvent(absoluteStep, pitch)) {
        impl->cancelMelodyNote(index, absoluteStep, sequence.editMelodyTrack, pitch);
        *existing = event;
    } else if (pitch < 0)
        sequence.editMelody().melodyEvents.set(absoluteStep, event);
}
bool Engine::insertStepEvent(int trackOrNote, int absoluteStep, bool melodic) {
    if (absoluteStep < 0 || absoluteStep >= MaxSequenceSteps || trackOrNote < 0 ||
        trackOrNote > (melodic ? 127 : Pads - 1))
        return false;
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& sequence = impl->state.sequences[impl->state.sequence];
    if (!sequence.activeStep(absoluteStep))
        return false;
    if (melodic)
        return !sequence.editMelody().melodyEvent(absoluteStep, trackOrNote) &&
               sequence.editMelody().putMelodyNote(absoluteStep, trackOrNote, {});
    if (sequence.drum[trackOrNote][absoluteStep])
        return false;
    sequence.drum[trackOrNote].set(absoluteStep, true);
    sequence.drumEvents[trackOrNote].set(absoluteStep, {});
    return true;
}
bool Engine::moveStepEvent(int sourceTrack, int sourceStep, int destinationTrackOrNote, int destinationStep,
                           bool melodic, int sourceNote) {
    if (sourceStep < 0 || sourceStep >= MaxSequenceSteps || destinationStep < 0 ||
        destinationStep >= MaxSequenceSteps || sourceTrack < 0 || sourceTrack >= Pads ||
        destinationTrackOrNote < 0 || destinationTrackOrNote > (melodic ? 127 : Pads - 1))
        return false;
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& sequence = impl->state.sequences[impl->state.sequence];
    if (!sequence.activeStep(sourceStep) || !sequence.activeStep(destinationStep))
        return false;
    if (melodic) {
        if (sourceNote < 0)
            sourceNote = sequence.editMelody().melody[sourceStep];
        const auto* existing = sequence.editMelody().melodyEvent(sourceStep, sourceNote);
        if (!existing)
            return false;
        if (sourceStep == destinationStep && sourceNote == destinationTrackOrNote)
            return true;
        if (sequence.editMelody().melodyEvent(destinationStep, destinationTrackOrNote))
            return false;
        const auto event = *existing;
        if (sourceStep == destinationStep) {
            if (sequence.editMelody().melody[sourceStep] == sourceNote)
                sequence.editMelody().melody.set(sourceStep, destinationTrackOrNote);
            else
                for (auto it = sequence.editMelody().harmonyAt(sourceStep);
                     it != sequence.editMelody().harmony.end() && it->step == sourceStep; ++it) {
                    if (it->note == sourceNote) {
                        it->note = destinationTrackOrNote;
                        break;
                    }
                }
        } else {
            if (!sequence.editMelody().putMelodyNote(destinationStep, destinationTrackOrNote, event))
                return false;
            sequence.editMelody().removeMelodyNote(sourceStep, sourceNote);
        }
        impl->cancelMelodyNote(impl->state.sequence, sourceStep, sequence.editMelodyTrack, sourceNote);
        return true;
    } else {
        if (!sequence.drum[sourceTrack][sourceStep])
            return false;
        if ((destinationTrackOrNote != sourceTrack || destinationStep != sourceStep) &&
            sequence.drum[destinationTrackOrNote][destinationStep])
            return false;
        const auto event = sequence.drumEvents[sourceTrack][sourceStep];
        sequence.drum[sourceTrack].set(sourceStep, false);
        sequence.drumEvents[sourceTrack].set(sourceStep, {});
        sequence.drum[destinationTrackOrNote].set(destinationStep, true);
        sequence.drumEvents[destinationTrackOrNote].set(destinationStep, event);
    }
    return true;
}
bool Engine::deleteStepEvent(int track, int absoluteStep, bool melodic, int note) {
    if (track < 0 || track >= Pads || absoluteStep < 0 || absoluteStep >= MaxSequenceSteps)
        return false;
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& sequence = impl->state.sequences[impl->state.sequence];
    if (melodic) {
        if (note < 0)
            note = sequence.editMelody().melody[absoluteStep];
        if (!sequence.editMelody().removeMelodyNote(absoluteStep, note))
            return false;
        impl->cancelMelodyNote(impl->state.sequence, absoluteStep, sequence.editMelodyTrack, note);
    } else {
        if (!sequence.drum[track][absoluteStep])
            return false;
        sequence.drum[track].set(absoluteStep, false);
        sequence.drumEvents[track].set(absoluteStep, {});
    }
    return true;
}
void Engine::clearPattern() {
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->cancelMelodyEdits(impl->state.sequence);
    auto& sequence = impl->state.sequences[impl->state.sequence];
    sequence.drum = {};
    sequence.clear(0, MaxSequenceSteps);
    for (auto& lane : sequence.trackMelodies)
        lane.notes.clear(0, MaxSequenceSteps);
    sequence.audioRegions.clear();
    sequence.drumEvents = {};
    sequence.trackAutomation = {};
    sequence.effectAutomation = {};
}
void Engine::demoPattern() {
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->cancelMelodyEdits(impl->state.sequence);
    auto& sequence = impl->state.sequences[impl->state.sequence];
    sequence.drum = {};
    sequence.clear(0, MaxSequenceSteps);
    for (auto& lane : sequence.trackMelodies)
        lane.notes.clear(0, MaxSequenceSteps);
    sequence.audioRegions.clear();
    sequence.drumEvents = {};
    sequence.trackAutomation = {};
    sequence.effectAutomation = {};
    sequence.bars = 1;
    sequence.loopFirst = sequence.loopEnd = 0;
    impl->state.viewBar = 0;
    for (int s : {0, 4, 8, 12})
        sequence.drum[0].set(s, true);
    for (int s : {4, 12})
        sequence.drum[1].set(s, true);
    for (int s = 0; s < 16; s += 2)
        sequence.drum[2].set(s, true);
    sequence.drum[3].set(14, true);
    sequence.sourcePad = 12;
    sequence.rootNote = 48;
    const int notes[8] = {48, 48, 50, 55, 53, 50, 48, 55};
    for (int i = 0; i < 8; ++i)
        sequence.melody.set(i * 2, notes[i]);
}
void Engine::selectSequence(int requested) {
    requested = std::clamp(requested, 0, Sequences - 1);
    std::scoped_lock lock(impl->mutex, impl->audioMutex);
    auto& s = impl->state;
    impl->finishMelodyRecording(true);
    impl->stopMidiVoices();
    impl->discardOutgoingAudio();
    impl->recordingSequence = -1;
    impl->metronome.reset();
    impl->prepareProgram(s.sequences[requested].program);
    impl->activatePreparedProgram();
    s.sequence = requested;
    s.queuedSequence = -1;
    s.queuedProgram = -1;
    s.queuedGroup = -1;
    s.viewBar = 0;
    s.playBar = 0;
    s.step = -1;
    s.songPlaying = false;
    s.songPosition = -1;
    impl->nextStep = s.sequences[requested].firstPlaybackBar() * Steps;
    impl->timedCount = 0;
    impl->earlyStep = -1;
    impl->untilStep = 0;
    impl->ratchetRemaining.fill(0);
    impl->gateRemaining.fill(0);
}
void Engine::queueSequence(int requested) {
    requested = std::clamp(requested, 0, Sequences - 1);
    bool playing = false;
    {
        std::scoped_lock lock(impl->mutex, impl->audioMutex);
        auto& s = impl->state;
        playing = s.playing;
        if (playing) {
            impl->prepareProgram(s.sequences[requested].program);
            s.queuedProgram = s.sequences[requested].program;
            s.queuedSequence = requested;
            s.queuedGroup = -1;
            s.songPlaying = false;
        }
    }
    if (!playing)
        selectSequence(requested);
}
void Engine::copySequence(int source, int destination) {
    if (source < 0 || source >= Sequences || destination < 0 || destination >= Sequences ||
        source == destination)
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    const auto name = impl->state.sequences[destination].name;
    const int program = impl->state.sequences[destination].program;
    impl->cancelMelodyEdits(destination);
    impl->state.sequences[destination] = impl->state.sequences[source];
    impl->state.sequences[destination].name = name;
    impl->state.sequences[destination].program = program;
}
bool Engine::createDrumVariation(int source, int destination, int track, int fillsPerBar, unsigned seed) {
    if (source < 0 || source >= Sequences || destination < 0 || destination >= Sequences ||
        source == destination || track < 0 || track >= Pads)
        return false;
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& state = impl->state;
    if (state.playing && destination == state.sequence)
        return false;
    auto variation = state.sequences[source];
    if (variation.mode != PerformanceMode::Drum)
        return false;
    auto& output = state.sequences[destination];
    variation.name = output.name;
    std::mt19937 random(seed);
    bool changed = false;
    for (int bar = 0; bar < variation.bars; ++bar) {
        const int first = bar * Steps;
        std::array<int, Steps / 2> available{};
        int count = 0;
        for (int step = 1; step < variation.meter().stepsPerBar(); step += 2)
            if (!variation.drum[track][first + step])
                available[count++] = first + step;
        std::shuffle(available.begin(), available.begin() + count, random);
        const int fills = std::min(count, std::clamp(fillsPerBar, 1, 4));
        for (int i = 0; i < fills; ++i) {
            const int step = available[i];
            variation.drum[track].set(step, true);
            auto& event = variation.drumEvents[track].entry(step);
            event = StepEvent{};
            event.velocity = std::uniform_int_distribution<int>(45, 85)(random);
            changed = true;
        }
    }
    if (!changed)
        return false;
    impl->cancelMelodyEdits(destination);
    output = std::move(variation);
    return true;
}
void Engine::setSequenceSwing(int swing) {
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& state = impl->state;
    state.sequences[state.sequence].swing = std::clamp(swing, 50, 75);
}
void Engine::setTimeSignature(int index) {
    if (index < 0 || index >= int(TimeSignatures.size()))
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& state = impl->state;
    auto& sequence = state.sequences[state.sequence];
    sequence.signature = index;
    if (!sequence.activeStep(impl->nextStep))
        impl->nextStep = sequence.firstPlaybackBar(impl->state.songPlaying) * Steps;
}
void Engine::setBarTempo(int bar, double tempo) {
    if (bar < 0 || bar >= MaxBars || !std::isfinite(tempo) || (tempo != 0 && (tempo < 40 || tempo > 240)))
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& state = impl->state;
    state.sequences[state.sequence].barTempos[bar] = tempo;
}
void Engine::setLocalTempoEnabled(bool enabled) {
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& state = impl->state;
    state.sequences[state.sequence].localTempo = enabled ? state.playbackTempo() : 0.;
}
void Engine::setPlaybackTempo(double tempo) {
    if (!std::isfinite(tempo))
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& state = impl->state;
    auto& localTempo = state.sequences[state.sequence].localTempo;
    (localTempo > 0 ? localTempo : state.tempo) = std::clamp(tempo, 40., 240.);
}
static double sequenceStepSamples(double tempo, const SequenceData& sequence, int step) {
    const auto meter = sequence.meter();
    const int count = meter.stepsPerBar();
    const int local = step % Steps;
    // Swing changes the distribution of each pair. The unpaired last step
    // of an odd meter keeps its nominal length.
    const double offset = local == count - 1 && count % 2 ? 0. : (sequence.swing - 50) / 50.;
    return Rate * 60. / tempo * meter.quarterNotes() / count * (1. + ((local % 2 == 0) ? offset : -offset));
}
static int recordingQuantum(const TimeSignature& meter, int division) {
    const int grid = meter.denominator * meter.stepsPerBeat();
    return std::max(1, grid / std::max(4, division));
}
static int nextGridStep(int bar, int step, const SequenceData& sequence, bool song) {
    if (step < sequence.meter().stepsPerBar())
        return bar * Steps + step;
    const int next = bar + 1;
    const int first = sequence.firstPlaybackBar(song);
    return (next >= first && next < sequence.endPlaybackBar(song) ? next : first) * Steps;
}
bool Engine::copyBar(int sourceSequence, int sourceBar, int destinationSequence, int destinationBar) {
    if (sourceSequence < 0 || sourceSequence >= Sequences || destinationSequence < 0 ||
        destinationSequence >= Sequences || sourceBar < 0 || sourceBar >= MaxBars || destinationBar < 0 ||
        destinationBar >= MaxBars)
        return false;
    std::lock_guard<std::mutex> lock(impl->mutex);
    const auto& source = impl->state.sequences[sourceSequence];
    auto& destination = impl->state.sequences[destinationSequence];
    if (sourceBar >= source.bars)
        return false;
    if (sourceSequence == destinationSequence && sourceBar == destinationBar)
        return true;
    const int sourceFirst = sourceBar * Steps, destinationFirst = destinationBar * Steps;
    auto effects = destination.effectAutomation;
    for (auto& lane : effects)
        for (int step = 0; step < Steps; ++step)
            lane.values.set(destinationFirst + step, AutomationUnset);
    for (const auto& sourceLane : source.effectAutomation) {
        if (sourceLane.pad < 0)
            continue;
        std::array<int, Steps> points{};
        for (int step = 0; step < Steps; ++step)
            points[step] = sourceLane.values[sourceFirst + step];
        if (std::none_of(points.begin(), points.end(), [](int value) { return value != AutomationUnset; }))
            continue;
        auto& lanes = effects;
        auto target = std::find_if(lanes.begin(), lanes.end(), [&](const auto& lane) {
            return lane.pad == sourceLane.pad && lane.slot == sourceLane.slot &&
                   lane.parameter == sourceLane.parameter;
        });
        if (target == lanes.end()) {
            target = std::find_if(lanes.begin(), lanes.end(),
                                  [](const auto& lane) { return lane.pad < 0 || !lane.values.count(); });
            if (target == lanes.end())
                return false;
            *target = {sourceLane.pad, sourceLane.slot, sourceLane.parameter, {}};
        }
        for (int step = 0; step < Steps; ++step)
            target->values.set(destinationFirst + step, points[step]);
    }
    std::vector<AudioRegion> sourceRegions;
    for (auto region : source.audioRegions) {
        if (region.step / Steps != sourceBar)
            continue;
        region.step += (destinationBar - sourceBar) * Steps;
        sourceRegions.push_back(region);
    }
    auto& regions = destination.audioRegions;
    const auto onDestinationBar = [&](const auto& region) {
        return region.step / Steps == destinationBar;
    };
    if (regions.size() - std::count_if(regions.begin(), regions.end(), onDestinationBar) +
            sourceRegions.size() >
        MaxAudioRegions)
        return false;
    regions.erase(std::remove_if(regions.begin(), regions.end(), onDestinationBar), regions.end());
    regions.insert(regions.end(), sourceRegions.begin(), sourceRegions.end());
    if (destinationBar >= destination.bars)
        destination.bars = destinationBar + 1;
    destination.barTempos[destinationBar] = source.barTempos[sourceBar];
    destination.copyBarFrom(source, sourceFirst, destinationFirst);
    // Copy lanes by track number. Clear the destination bar of lanes absent
    // from the source, without deleting notes in any other measures.
    for (int track = 0; track < Pads; ++track) {
        if (const auto* lane = source.melodyLane(track))
            destination.ensureMelodyLane(track).copyBarFrom(*lane, sourceFirst, destinationFirst);
        else if (auto* lane = destination.melodyLane(track))
            lane->clear(destinationFirst, destinationFirst + Steps);
    }
    impl->cancelMelodyEdits(destinationSequence, destinationFirst, destinationFirst + Steps);
    for (int step = 0; step < Steps; ++step) {
        const int from = sourceFirst + step, to = destinationFirst + step;
        for (int track = 0; track < Pads; ++track) {
            destination.drum[track].set(to, source.drum[track][from]);
            destination.drumEvents[track].set(to, source.drumEvents[track][from]);
            destination.trackAutomation[track].level.set(to, source.trackAutomation[track].level[from]);
            destination.trackAutomation[track].pan.set(to, source.trackAutomation[track].pan[from]);
        }
    }
    destination.effectAutomation = std::move(effects);
    return true;
}
bool Engine::clearBar(int sequenceIndex, int bar) {
    if (sequenceIndex < 0 || sequenceIndex >= Sequences || bar < 0 || bar >= MaxBars)
        return false;
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& sequence = impl->state.sequences[sequenceIndex];
    if (bar >= sequence.bars)
        return false;
    const int first = bar * Steps;
    sequence.clear(first, first + Steps);
    for (auto& lane : sequence.trackMelodies)
        lane.notes.clear(first, first + Steps);
    auto& regions = sequence.audioRegions;
    regions.erase(std::remove_if(regions.begin(), regions.end(),
                                 [bar](const auto& region) { return region.step / Steps == bar; }),
                  regions.end());
    impl->cancelMelodyEdits(sequenceIndex, first, first + Steps);
    for (int step = 0; step < Steps; ++step) {
        const int absolute = first + step;
        for (int track = 0; track < Pads; ++track) {
            sequence.drum[track].set(absolute, false);
            sequence.drumEvents[track].set(absolute, {});
            sequence.trackAutomation[track].level.set(absolute, AutomationUnset);
            sequence.trackAutomation[track].pan.set(absolute, AutomationUnset);
        }
        for (auto& lane : sequence.effectAutomation)
            lane.values.set(absolute, AutomationUnset);
    }
    return true;
}
int Engine::createProgram(const std::string& requestedName, ProgramType type) {
    if (int(type) < 0 || int(type) > int(ProgramType::Audio))
        return -1;
    std::scoped_lock lock(impl->mutex, impl->metadataMutex, impl->audioMutex);
    int slot = -1;
    for (int i = 0; i < Programs; ++i)
        if (!impl->state.programs[i].used) {
            slot = i;
            break;
        }
    if (slot < 0)
        return -1;
    impl->banks[slot] = {};
    for (int pad = 0; pad < Pads; ++pad) {
        impl->implColor(slot, pad);
        if (type == ProgramType::Keygroup) {
            auto& bank = impl->banks[slot][pad];
            bank.zone.root = 60 + pad;
            bank.edit.samplePlay = SamplePlayType::NoteOn;
            bank.edit.release = .12;
        }
    }
    const std::array<const char*, 5> names{"Program ", "Keygroup ", "Clip ", "MIDI ", "Audio "};
    auto name = requestedName.empty() ? names[int(type)] + std::to_string(slot + 1) : requestedName;
    if (name.size() > 64)
        name.resize(64);
    impl->state.programs[slot] = {name, type, true};
    impl->state.programs[slot].keyZones = type == ProgramType::Keygroup;
    return slot;
}
void Engine::setClipLaunchDivision(int division) {
    if (!validClipDivision(division))
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& program = impl->state.programs[impl->state.program];
    if (program.type == ProgramType::Clip)
        program.clipLaunchDivision = division;
}
void Engine::setMidiProgram(int channel, int firstNote) {
    if (channel < 1 || channel > 16 || firstNote < 0 || firstNote > 128 - Pads)
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& program = impl->state.programs[impl->state.program];
    if (program.type != ProgramType::Midi)
        return;
    if (channel != program.midiChannel || firstNote != program.midiFirstNote)
        impl->stopMidiVoices();
    program.midiChannel = channel;
    program.midiFirstNote = firstNote;
}
int Engine::readMidiOutput(uint32_t* messages, int capacity) {
    if (!messages || capacity <= 0)
        return 0;
    std::lock_guard<std::mutex> lock(impl->mutex);
    const int count = std::min(capacity, impl->midiMessageCount);
    std::copy_n(impl->midiMessages.begin(), count, messages);
    std::move(impl->midiMessages.begin() + count, impl->midiMessages.begin() + impl->midiMessageCount,
              impl->midiMessages.begin());
    impl->midiMessageCount -= count;
    return count;
}
int Engine::addAudioRegion(int pad, int absoluteStep) {
    if (pad < 0 || pad >= Pads)
        return -1;
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& state = impl->state;
    auto& sequence = state.sequences[state.sequence];
    auto& regions = sequence.audioRegions;
    const auto& route = sequence.tracks[pad];
    const int program = route.programOverride < 0 ? state.program : route.programOverride;
    const int source = route.programOverride < 0 ? pad : route.sourcePad;
    if (state.programs[program].type != ProgramType::Audio || !sequence.activeStep(absoluteStep) ||
        !impl->banks[program][source].layers[0].loaded || regions.size() >= MaxAudioRegions)
        return -1;
    const int length = sequence.meter().stepsPerBar() - absoluteStep % Steps;
    regions.push_back({pad, absoluteStep, length});
    return int(regions.size()) - 1;
}
bool Engine::setAudioRegion(int index, const AudioRegion& region) {
    if (region.pad < 0 || region.pad >= Pads || region.length < 1 || region.length > MaxSequenceSteps ||
        !std::isfinite(region.offset) || region.offset < 0 || region.offset > .99 ||
        !std::isfinite(region.level) || region.level < 0 || region.level > 1)
        return false;
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& state = impl->state;
    auto& sequence = state.sequences[state.sequence];
    if (index < 0 || index >= int(sequence.audioRegions.size()) || !sequence.activeStep(region.step))
        return false;
    sequence.audioRegions[index] = region;
    return true;
}
bool Engine::deleteAudioRegion(int index) {
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& state = impl->state;
    auto& regions = state.sequences[state.sequence].audioRegions;
    if (index < 0 || index >= int(regions.size()))
        return false;
    regions.erase(regions.begin() + index);
    return true;
}
int Engine::duplicateProgram(int source, const std::string& requestedName) {
    if (source < 0 || source >= Programs)
        return -1;
    std::array<std::array<PadLayerInfo, PadLayers>, Pads> layers;
    std::array<PadEdit, Pads> edits;
    std::array<KeyZone, Pads> zones{};
    ProgramInfo info;
    {
        std::scoped_lock lock(impl->mutex, impl->metadataMutex);
        info = impl->state.programs[source];
        if (!info.used)
            return -1;
        for (int p = 0; p < Pads; ++p) {
            const auto& bank = impl->banks[source][p];
            edits[p] = bank.edit;
            zones[p] = bank.zone;
            for (int l = 0; l < PadLayers; ++l) {
                const auto& from = impl->banks[source][p].layers[l];
                layers[p][l] = {from.name,        from.path,    from.duration, from.velocityStart,
                                from.velocityEnd, from.reverse, from.loaded};
            }
        }
    }
    int destination = createProgram(requestedName.empty() ? info.name + " Copy" : requestedName, info.type);
    if (destination < 0)
        return -1;
    std::array<Impl::BankPad, Pads> parsed;
    try {
        for (int p = 0; p < Pads; ++p) {
            auto& pad = parsed[p];
            pad.edit = edits[p];
            pad.zone = zones[p];
            pad.effects = std::make_unique<PadEffects>(pad.edit);
            for (int l = 0; l < PadLayers; ++l) {
                auto& to = pad.layers[l];
                const auto& from = layers[p][l];
                to.name = from.name;
                to.path = from.path;
                to.duration = from.duration;
                to.velocityStart = from.velocityStart;
                to.velocityEnd = from.velocityEnd;
                to.reverse = from.reverse;
                to.loaded = from.loaded;
                if (from.path.empty())
                    continue;
                to.file = decode(from.path);
                to.loaded = true;
                to.waveform.assign(320, 0.f);
                const auto& audio = to.file->samples[0];
                for (size_t n = 0; n < audio.size(); ++n) {
                    const size_t j = std::min<size_t>(319, n * 320 / audio.size());
                    to.waveform[j] = std::max(to.waveform[j], std::abs(audio[n]));
                }
            }
        }
    } catch (...) {
        std::scoped_lock lock(impl->mutex, impl->metadataMutex);
        impl->banks[destination] = {};
        impl->state.programs[destination] = {};
        return -1;
    }
    {
        std::scoped_lock lock(impl->mutex, impl->metadataMutex);
        impl->banks[destination] = std::move(parsed);
        info.name = impl->state.programs[destination].name;
        impl->state.programs[destination] = std::move(info);
    }
    return destination;
}
bool Engine::renameProgram(int program, const std::string& requestedName) {
    if (program < 0 || program >= Programs || requestedName.empty() || requestedName.size() > 64)
        return false;
    std::lock_guard<std::mutex> lock(impl->mutex);
    if (!impl->state.programs[program].used)
        return false;
    impl->state.programs[program].name = requestedName;
    return true;
}
bool Engine::deleteProgram(int program) {
    if (program < 0 || program >= Programs)
        return false;
    std::scoped_lock lock(impl->mutex, impl->metadataMutex, impl->audioMutex);
    auto& s = impl->state;
    if (program == s.program || !s.programs[program].used)
        return false;
    for (const auto& sequence : s.sequences)
        if (sequence.program == program ||
            std::any_of(sequence.tracks.begin(), sequence.tracks.end(),
                        [&](const auto& track) { return track.programOverride == program; }))
            return false;
    impl->banks[program] = {};
    s.programs[program] = {};
    return true;
}
bool Engine::assignProgramToSequence(int sequence, int program) {
    if (sequence < 0 || sequence >= Sequences || program < 0 || program >= Programs)
        return false;
    bool active = false;
    {
        std::lock_guard<std::mutex> lock(impl->mutex);
        if (!impl->state.programs[program].used)
            return false;
        impl->state.sequences[sequence].program = program;
        active = sequence == impl->state.sequence;
    }
    if (active)
        queueSequence(sequence);
    return true;
}
bool Engine::setKeyZone(int pad, KeyZone zone) {
    if (pad < 0 || pad >= Pads || zone.root < 0 || zone.root > 127 || zone.low < 0 || zone.high > 127 ||
        zone.low > zone.high)
        return false;
    std::lock_guard<std::mutex> lock(impl->mutex);
    const int program = impl->state.program;
    if (!impl->state.programs[program].keyZones)
        return false;
    impl->banks[program][pad].zone = zone;
    return true;
}
bool Engine::copyProgramPad(int sourcePad, int destinationPad, std::string& error) {
    if (sourcePad < 0 || sourcePad >= Pads || destinationPad < 0 || destinationPad >= Pads) {
        error = "Pad source ou destination invalide.";
        return false;
    }
    if (sourcePad == destinationPad)
        return true;
    int program;
    Impl::BankPad incoming;
    {
        std::scoped_lock lock(impl->mutex, impl->metadataMutex, impl->audioMutex);
        program = impl->state.program;
        incoming = impl->capturePad(sourcePad);
    }
    return impl->replacePad(program, destinationPad, std::move(incoming), error);
}
bool Engine::copyPadToClipboard(int sourcePad) {
    if (sourcePad < 0 || sourcePad >= Pads)
        return false;
    std::unique_ptr<Impl::BankPad> retired;
    {
        std::scoped_lock lock(impl->mutex, impl->metadataMutex, impl->audioMutex);
        auto copy = std::make_unique<Impl::BankPad>(impl->capturePad(sourcePad));
        retired = std::exchange(impl->padClipboard, std::move(copy));
    }
    return true;
}
bool Engine::pastePadFromClipboard(int destinationPad, std::string& error) {
    if (destinationPad < 0 || destinationPad >= Pads) {
        error = "Pad de destination invalide.";
        return false;
    }
    int program;
    Impl::BankPad incoming;
    {
        std::scoped_lock lock(impl->mutex, impl->metadataMutex);
        if (!impl->padClipboard) {
            error = "Aucun pad copié.";
            return false;
        }
        const auto& state = impl->state;
        program = state.program;
        if (state.queuedProgram >= 0 && state.queuedProgram != program) {
            error = "Attends que le bloc de destination soit actif avant de coller.";
            return false;
        }
        const auto& copy = *impl->padClipboard;
        incoming.layers = copy.layers;
        incoming.edit = copy.edit;
        incoming.zone = copy.zone;
    }
    return impl->replacePad(program, destinationPad, std::move(incoming), error);
}
bool Engine::deleteProgramPad(int pad) {
    if (pad < 0 || pad >= Pads)
        return false;
    Impl::BankPad empty, retiredBank;
    std::shared_ptr<const AudioFile<float>> retiredFile;
    std::unique_ptr<PadEffects> retiredEffects;
    bool contained = false;
    empty.edit.color = 3;
    {
        std::lock_guard<std::mutex> lock(impl->mutex);
        for (const auto& layer : impl->state.layers[pad])
            contained = contained || layer.loaded;
    }
    empty.effects = std::make_unique<PadEffects>(empty.edit);
    retiredEffects = std::move(empty.effects);
    {
        std::scoped_lock lock(impl->mutex, impl->metadataMutex, impl->audioMutex);
        const int program = impl->state.program;
        impl->players[pad]->stop();
        impl->pendingPitch[pad].store(1000);
        retiredBank = std::move(impl->banks[program][pad]);
        retiredFile = impl->players[pad]->replaceFile({});
        impl->loaded[pad] = false;
        impl->banks[program][pad] = std::move(empty);
        impl->players[pad]->edit = impl->banks[program][pad].edit;
        impl->players[pad]->effects.swap(retiredEffects);
        impl->players[pad]->resetMix();
        impl->state.names[pad] = "Vide";
        impl->state.paths[pad].clear();
        impl->state.waveforms[pad].clear();
        impl->state.durations[pad] = 0;
        impl->state.layers[pad] = {};
        impl->state.edits[pad] = impl->banks[program][pad].edit;
        impl->state.active[pad] = false;
        impl->state.progress[pad] = 0;
    }
    return contained;
}
#include "context_edit.inc"
#include "block_slide.inc"
int Engine::eraseNotes(int sequenceIndex, int track, int firstStep, int lastStep) {
    if (sequenceIndex < 0 || sequenceIndex >= Sequences || track < 0 || track >= Pads)
        return 0;
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& sequence = impl->state.sequences[sequenceIndex];
    const int total = sequence.bars * Steps;
    if (total <= 0)
        return 0;
    firstStep = std::clamp(firstStep, 0, total - 1);
    lastStep = std::clamp(lastStep, 0, total - 1);
    if (firstStep > lastStep)
        std::swap(firstStep, lastStep);
    int erased = 0;
    if (sequence.mode == PerformanceMode::Drum) {
        for (int step = firstStep; step <= lastStep; ++step)
            if (sequence.drum[track][step]) {
                sequence.drum[track].set(step, false);
                sequence.drumEvents[track].set(step, {});
                ++erased;
            }
    } else {
        const int laneTrack = sequence.editMelodyTrack < 0 ? -1 : track;
        if (auto* lane = sequence.melodyLane(laneTrack))
            erased = lane->clear(firstStep, lastStep + 1);
        impl->heldMelody.erase(std::remove_if(impl->heldMelody.begin(), impl->heldMelody.end(),
                                              [&](const auto& note) {
                                                  return note.sequence == sequenceIndex &&
                                                         note.track == laneTrack && note.step >= firstStep &&
                                                         note.step <= lastStep;
                                              }),
                               impl->heldMelody.end());
    }
    return erased;
}
void Engine::setProgramPadColor(int pad, int color, bool allPads) {
    if (pad < 0 || pad >= Pads || color < 0 || color >= PadColors)
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    const int program = impl->state.program;
    for (int candidate = 0; candidate < Pads; ++candidate) {
        if (!allPads && candidate != pad)
            continue;
        impl->banks[program][candidate].edit.color = color;
        impl->state.edits[candidate].color = color;
    }
}
void Engine::resetProgramPadColors() {
    setProgramPadColor(0, 3, true);
}
void Engine::setProgramColorModes(EmptyPadColorMode emptyMode, PadOffColorMode offMode,
                                  PadOnColorMode onMode) {
    if (int(emptyMode) < 0 || int(emptyMode) > int(EmptyPadColorMode::Dim) || int(offMode) < 0 ||
        int(offMode) > int(PadOffColorMode::Dim) || int(onMode) < 0 ||
        int(onMode) > int(PadOnColorMode::Full))
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& program = impl->state.programs[impl->state.program];
    program.emptyPadColor = emptyMode;
    program.padOffColor = offMode;
    program.padOnColor = onMode;
}
void Engine::setSequenceBars(int bars, int index) {
    if (index >= Sequences)
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    if (index < 0)
        index = impl->state.sequence;
    auto& s = impl->state;
    auto& sequence = s.sequences[index];
    sequence.bars = std::clamp(bars, 1, MaxBars);
    if (sequence.loopEnd) {
        sequence.loopEnd = std::min(sequence.loopEnd, sequence.bars);
        sequence.loopFirst = std::min(sequence.loopFirst, sequence.loopEnd - 1);
    }
    impl->cancelMelodyEdits(index, sequence.bars * Steps);
    if (index != s.sequence)
        return;
    s.viewBar = std::min(s.viewBar, sequence.bars - 1);
    if (impl->nextStep >= sequence.bars * Steps)
        impl->nextStep = sequence.firstPlaybackBar(s.songPlaying) * Steps;
    impl->timedCount = 0;
    impl->earlyStep = -1;
}
void Engine::setSequenceLoop(int firstBar, int endBar) {
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& state = impl->state;
    auto& sequence = state.sequences[state.sequence];
    if (endBar != 0 && (firstBar < 0 || firstBar >= endBar || endBar > sequence.bars))
        return;
    sequence.loopFirst = endBar ? firstBar : 0;
    sequence.loopEnd = endBar;
    if (state.step < 0 && !state.songPlaying)
        impl->nextStep = sequence.firstPlaybackBar() * Steps;
    else if (!state.songPlaying) {
        // Re-evaluate the pending bar boundary without interrupting the
        // current step or the notes that already started.
        const int boundary = sequence.firstPlaybackBar() * Steps;
        const int nextBar = impl->nextStep / Steps;
        if (impl->nextStep % Steps == 0 && nextBar != state.playBar &&
            (nextBar < sequence.firstPlaybackBar() || nextBar >= sequence.endPlaybackBar())) {
            impl->nextStep = boundary;
            auto& events = impl->timedEvents;
            const auto end = events.begin() + impl->timedCount;
            impl->timedCount =
                int(std::remove_if(events.begin(), end,
                                   [](const auto& event) { return event.event.timingOffset < 0; }) -
                    events.begin());
            impl->earlyStep = -1;
        }
    }
}
void Engine::setViewBar(int bar) {
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& s = impl->state;
    s.viewBar = std::clamp(bar, 0, s.sequences[s.sequence].bars - 1);
}
void Engine::setGroup(int requested) {
    requested = std::clamp(requested, 0, Groups - 1);
    std::scoped_lock lock(impl->mutex, impl->audioMutex);
    auto& state = impl->state;
    const int targetProgram = state.sequences[requested].program;
    if (state.playing) {
        if (!state.songPlaying && state.sequence == requested && state.group == requested) {
            impl->cancelPreparedProgram();
            state.queuedProgram = state.queuedGroup = state.queuedSequence = -1;
            return;
        }
        impl->prepareProgram(targetProgram);
        state.queuedProgram = targetProgram;
        state.queuedGroup = requested;
        state.queuedSequence = requested;
        state.songPlaying = false;
        return;
    }
    impl->recordingSequence = -1;
    impl->discardOutgoingAudio();
    impl->prepareProgram(targetProgram);
    impl->activatePreparedProgram();
    state.group = requested;
    state.queuedGroup = -1;
    state.sequence = requested;
    state.queuedSequence = -1;
    state.viewBar = state.playBar = 0;
    state.step = -1;
    impl->nextStep = 0;
    impl->timedCount = 0;
    impl->earlyStep = -1;
    impl->untilStep = 0;
}
void Engine::setPerformanceMode(PerformanceMode mode) {
    if (int(mode) < 0 || int(mode) > int(PerformanceMode::Minor))
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->state.sequences[impl->state.sequence].mode = mode;
}
void Engine::setMelodicSourcePad(int pad) {
    if (pad < 0 || pad >= Pads)
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& sequence = impl->state.sequences[impl->state.sequence];
    if (sequence.editMelodyTrack < 0)
        sequence.sourcePad = pad;
}
bool Engine::selectMelodyTrack(int track) {
    if (track < -1 || track >= Pads)
        return false;
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& state = impl->state;
    auto& sequence = state.sequences[state.sequence];
    if (track >= 0) {
        sequence.ensureMelodyLane(track);
        state.selectedTrack = track;
    }
    sequence.editMelodyTrack = track;
    return true;
}
void Engine::setRootNote(int note) {
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->state.sequences[impl->state.sequence].rootNote = std::clamp(note, 0, 101);
}
void Engine::setChordSettings(ChordSettings settings) {
    if (int(settings.bank) < int(ChordBank::Free) || int(settings.bank) > int(ChordBank::Progressions))
        return;
    settings.tonic = std::clamp(settings.tonic, 0, 127);
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->state.sequences[impl->state.sequence].chords = settings;
}
void Engine::selectTrack(int track) {
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->state.selectedTrack = std::clamp(track, 0, Pads - 1);
}
bool Engine::assignTrackProgram(int track, int program, int sourcePad) {
    if (track < 0 || track >= Pads || program < -1 || program >= Programs || sourcePad < 0 ||
        sourcePad >= Pads)
        return false;
    std::scoped_lock lock(impl->mutex, impl->audioMutex);
    auto& state = impl->state;
    if (program >= 0 && !state.programs[program].used)
        return false;
    auto& destination = state.sequences[state.sequence].tracks[track];
    if (impl->routedPrograms[track] >= 0)
        impl->resetRoutedVoice(track);
    if (destination.programOverride >= 0 &&
        state.programs[destination.programOverride].type == ProgramType::Midi) {
        const int channel = state.programs[destination.programOverride].midiChannel - 1;
        for (int note = 0; note < 128; ++note)
            impl->stopMidiNote(note, channel);
    }
    impl->gateRemaining[track] = impl->ratchetRemaining[track] = 0;
    destination.programOverride = program;
    destination.sourcePad = program < 0 ? track : sourcePad;
    return true;
}
void Engine::setTrackSend(int track, int bus, double level) {
    if (track < 0 || track >= Pads || bus < 0 || bus >= SendBuses || !std::isfinite(level))
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& state = impl->state;
    state.sequences[state.sequence].tracks[track].sends[bus] = std::clamp(level, 0., 1.);
}
void Engine::setReturnLevel(int bus, double level) {
    if (bus < 0 || bus >= SendBuses || !std::isfinite(level))
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->state.returns[bus].level = std::clamp(level, 0., 1.);
}
void Engine::setReturnEffect(int bus, InsertEffect effect, int slot) {
    if (bus < 0 || bus >= SendBuses || slot < 0 || slot >= InsertSlots || effect < InsertEffect::None ||
        effect >= InsertEffect::Count)
        return;
    // Effects can allocate substantial delay lines. Build outside the render
    // locks and check for a concurrent command before publishing the chain.
    std::unique_lock<std::mutex> settings(impl->returnSettingsMutex);
    SendReturn send;
    {
        std::lock_guard<std::mutex> lock(impl->mutex);
        send = impl->state.returns[bus];
    }
    send.inserts[slot] = defaultInsertState(effect);
    auto replacement = Impl::buildReturn(send);
    std::scoped_lock lock(impl->mutex, impl->audioMutex);
    impl->state.returns[bus].inserts = send.inserts;
    impl->returns[bus].effects.swap(replacement);
    impl->returns[bus].tail = 0;
}
void Engine::setReturnParameter(int bus, int parameter, double value, int slot) {
    if (bus < 0 || bus >= SendBuses || slot < 0 || slot >= InsertSlots || parameter < 0 ||
        !std::isfinite(value))
        return;
    std::lock_guard<std::mutex> settings(impl->returnSettingsMutex);
    std::scoped_lock lock(impl->mutex, impl->audioMutex);
    auto& insert = impl->state.returns[bus].inserts[slot];
    if (parameter >= insertParameterCount(insert.effect))
        return;
    insert.parameters[parameter] = std::clamp(value, 0., 1.);
    impl->returns[bus].effects->setEffectParameter(slot, parameter, float(insert.parameters[parameter]));
}
void Engine::setReturnBypass(int bus, int slot, bool bypass) {
    if (bus < 0 || bus >= SendBuses || slot < 0 || slot >= InsertSlots)
        return;
    std::lock_guard<std::mutex> settings(impl->returnSettingsMutex);
    std::scoped_lock lock(impl->mutex, impl->audioMutex);
    auto& send = impl->state.returns[bus];
    auto& insert = send.inserts[slot];
    if (insert.effect == InsertEffect::None)
        return;
    insert.bypass = bypass;
    impl->returns[bus].effects->setEffectBypass(slot, bypass);
    if (!send.active())
        impl->returns[bus].tail = 0;
}
void Engine::setTrackLevel(int track, double level, int index) {
    if (index >= Sequences)
        return;
    if (track < 0 || track >= Pads || !std::isfinite(level))
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    if (index < 0)
        index = impl->state.sequence;
    impl->state.sequences[index].tracks[track].level = std::clamp(level, 0., 1.);
    if (index != impl->state.sequence)
        return;
    impl->state.trackPeaks[track] = impl->state.trackMeters[track] = 0;
    impl->trackMeterHold[track] = 0;
    impl->state.mixPeak = impl->state.preLimiterPeak = impl->state.peak = impl->state.limiterReductionDb = 0;
    impl->mixMeterHold = impl->preMeterHold = impl->outMeterHold = 0;
}
void Engine::setTrackPan(int track, double pan, int index) {
    if (index >= Sequences)
        return;
    if (track < 0 || track >= Pads || !std::isfinite(pan))
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    if (index < 0)
        index = impl->state.sequence;
    impl->state.sequences[index].tracks[track].pan = std::clamp(pan, -1., 1.);
}
TrackData Engine::trackData(int track) {
    std::lock_guard<std::mutex> lock(impl->mutex);
    const auto& state = impl->state;
    return state.sequences[state.sequence].tracks[std::clamp(track, 0, Pads - 1)];
}
void Engine::setTrackMute(int track, bool mute) {
    if (track < 0 || track >= Pads)
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->state.sequences[impl->state.sequence].tracks[track].mute = mute;
}
void Engine::setTrackSolo(int track, bool solo) {
    if (track < 0 || track >= Pads)
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->state.sequences[impl->state.sequence].tracks[track].solo = solo;
}
void Engine::setTrackArmed(int track, bool armed) {
    if (track < 0 || track >= Pads)
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->state.sequences[impl->state.sequence].tracks[track].armed = armed;
}
void Engine::setTrackProgram(int track, ProgramType program) {
    if (track < 0 || track >= Pads || int(program) < 0 || int(program) > int(ProgramType::Keygroup))
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->state.sequences[impl->state.sequence].tracks[track].program = program;
}
void Engine::setTrackAutomationPoint(int track, int absoluteStep, TrackAutomationParameter parameter,
                                     double value, int index) {
    if (index >= Sequences)
        return;
    if (track < 0 || track >= Pads || absoluteStep < 0 || absoluteStep >= MaxSequenceSteps ||
        !std::isfinite(value))
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    if (index < 0)
        index = impl->state.sequence;
    auto& sequence = impl->state.sequences[index];
    if (absoluteStep >= sequence.bars * Steps)
        return;
    auto& lane = parameter == TrackAutomationParameter::Level ? sequence.trackAutomation[track].level
                                                              : sequence.trackAutomation[track].pan;
    lane.set(absoluteStep, std::clamp(int(std::lround(std::clamp(value, 0., 1.) * AutomationResolution)), 0,
                                      AutomationResolution));
}
void Engine::clearTrackAutomationPoint(int track, int absoluteStep, TrackAutomationParameter parameter) {
    if (track < 0 || track >= Pads || absoluteStep < 0 || absoluteStep >= MaxSequenceSteps)
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& automation = impl->state.sequences[impl->state.sequence].trackAutomation[track];
    (parameter == TrackAutomationParameter::Level ? automation.level : automation.pan)
        .set(absoluteStep, AutomationUnset);
}
void Engine::clearTrackAutomation(int track, TrackAutomationParameter parameter) {
    if (track < 0 || track >= Pads)
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& automation = impl->state.sequences[impl->state.sequence].trackAutomation[track];
    (parameter == TrackAutomationParameter::Level ? automation.level : automation.pan).clear();
}
static void writeEffectPoint(SequenceData& sequence, int pad, int slot, int parameter, int absoluteStep,
                             double value) {
    if (!sequence.activeStep(absoluteStep))
        return;
    EffectAutomationLane* target = nullptr;
    for (auto& lane : sequence.effectAutomation)
        if (lane.pad == pad && lane.slot == slot && lane.parameter == parameter) {
            target = &lane;
            break;
        }
    if (!target)
        for (auto& lane : sequence.effectAutomation)
            if (lane.pad < 0 || !lane.values.count()) {
                lane = EffectAutomationLane{};
                lane.pad = pad;
                lane.slot = slot;
                lane.parameter = parameter;
                target = &lane;
                break;
            }
    if (target)
        target->values.set(absoluteStep,
                           std::clamp(int(std::lround(std::clamp(value, 0., 1.) * AutomationResolution)), 0,
                                      AutomationResolution));
}
void Engine::setEffectAutomationPoint(int pad, int slot, int parameter, int absoluteStep, double value,
                                      int index) {
    if (index >= Sequences)
        return;
    if (pad < 0 || pad >= Pads || slot < 0 || slot >= InsertSlots || parameter < 0 ||
        parameter >= InsertParameters || !std::isfinite(value))
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    if (index < 0)
        index = impl->state.sequence;
    auto& state = impl->state;
    writeEffectPoint(state.sequences[index], pad, slot, parameter, absoluteStep, value);
}
#include "qlink.inc"
void Engine::clearEffectAutomationPoint(int pad, int slot, int parameter, int absoluteStep) {
    if (absoluteStep < 0 || absoluteStep >= MaxSequenceSteps)
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& sequence = impl->state.sequences[impl->state.sequence];
    for (auto& lane : sequence.effectAutomation)
        if (lane.pad == pad && lane.slot == slot && lane.parameter == parameter) {
            lane.values.set(absoluteStep, AutomationUnset);
            return;
        }
}
void Engine::clearEffectAutomation(int pad, int slot, int parameter) {
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& sequence = impl->state.sequences[impl->state.sequence];
    for (auto& lane : sequence.effectAutomation)
        if (lane.pad == pad && lane.slot == slot && lane.parameter == parameter) {
            lane = EffectAutomationLane{};
            return;
        }
}
int Engine::performanceNote(int pad) const {
    if (pad < 0 || pad >= Pads)
        return 0;
    std::lock_guard<std::mutex> lock(impl->mutex);
    const auto& sequence = impl->state.sequences[impl->state.sequence];
    return mappedPerformanceNote(sequence.mode, sequence.rootNote, pad);
}
bool Engine::recordHit(int pad, int note, int quantizeDivision, int velocity) {
    if (pad < 0 || pad >= Pads || (note >= 0 && (note > 127)))
        return false;
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& state = impl->state;
    if (!state.playing || state.step < 0)
        return false;
    auto& sequence = state.sequences[state.sequence];
    if (!sequence.activeStep(state.playBar * Steps + state.step))
        return false;
    const auto meter = sequence.meter();
    const int quantum = recordingQuantum(meter, quantizeDivision);
    const double elapsed = std::clamp(1. - impl->untilStep / impl->stepDuration, 0., 1.);
    const double position = state.step + elapsed;
    const auto& program = state.programs[state.program];
    int target = 0;
    if (note < 0 && program.type == ProgramType::Clip && program.clipLaunchDivision) {
        const int interval = program.clipLaunchDivision == 1
                                 ? meter.stepsPerBar()
                                 : recordingQuantum(meter, program.clipLaunchDivision);
        target = (int(position) / interval + 1) * interval;
    } else
        target = int(std::floor((position + quantum * .5) / quantum)) * quantum;
    target = nextGridStep(state.playBar, target, sequence, state.songPlaying);
    StepEvent event;
    event.velocity = std::clamp(velocity, 1, 127);
    if (note < 0) {
        sequence.drum[pad].set(target, true);
        sequence.drumEvents[pad].set(target, event);
    } else {
        if (!sequence.editMelody().putMelodyNote(target, note, event))
            return false;
        impl->cancelMelodyNote(state.sequence, target, sequence.editMelodyTrack, note);
    }
    return true;
}
LiveMelodyNote Engine::pressMelody(int pad, int note, int rootNote, int velocity, int quantizeDivision,
                                   bool record) {
    return pressMelodyNotes(pad, {note, -1, -1, -1}, rootNote, velocity, quantizeDivision, record)[0];
}

std::array<LiveMelodyNote, PadChordVoices> Engine::pressMelodyNotes(int pad, const MelodyNotes& notes,
                                                                    int rootNote, int velocity,
                                                                    int quantizeDivision, bool record) {
    std::array<LiveMelodyNote, PadChordVoices> pressed{};
    if (pad < 0 || pad >= Pads)
        return pressed;
    std::scoped_lock lock(impl->mutex, impl->audioMutex);
    const auto& state = impl->state;
    auto& sequence = impl->state.sequences[state.sequence];
    velocity = std::clamp(velocity, 1, 127);
    rootNote = std::clamp(rootNote, 0, 127);
    const bool recording = record && state.playing && impl->recordingSequence == state.sequence &&
                           sequence.activeStep(impl->recordingStep);
    int target = -1;
    double suppressThrough = -1.;
    if (recording) {
        const auto meter = sequence.meter();
        const int quantum = recordingQuantum(meter, quantizeDivision);
        const double stepSamples = impl->stepDuration;
        const double withinStep = std::clamp(1. - impl->untilStep / stepSamples, 0., 1.);
        const double position = impl->recordingStep % Steps + withinStep;
        const int quantized =
            std::min(meter.stepsPerBar(), int(std::floor((position + quantum * .5) / quantum)) * quantum);
        target = nextGridStep(impl->recordingStep / Steps, quantized, sequence, state.songPlaying);
        // A quantized hit ahead of the clock has already sounded live.
        // Suppress that first playback occurrence while keeping future loops.
        if (quantized > position)
            suppressThrough = impl->recordingClock + quantized - position + Block / stepSamples;
    }
    StepEvent event;
    event.velocity = velocity;
    for (size_t index = 0; index < notes.size(); ++index) {
        const int note = notes[index];
        if (note < 0 || note > 127)
            continue;
        auto& press = pressed[index];
        press = {++impl->nextMelodyId, pad};
        const int track = sequence.editMelodyTrack < 0 ? pad : sequence.editMelodyTrack;
        press.pad = impl->triggerTrack(track, note, event, 0., 0, press.id, rootNote);
        if (recording && sequence.editMelody().putMelodyNote(target, note, event)) {
            press.sequence = state.sequence;
            press.step = target;
            impl->reserveMelodyNote({press.id, state.sequence, target, sequence.editMelodyTrack, note,
                                     impl->recordingClock, suppressThrough});
        }
    }
    return pressed;
}

bool Engine::releaseMelody(LiveMelodyNote note) {
    if (!note || note.pad < 0 || note.pad >= Pads)
        return false;
    std::scoped_lock lock(impl->mutex, impl->audioMutex);
    for (int channel = 0; channel < 16; ++channel)
        for (int midiNote = 0; midiNote < 128; ++midiNote)
            if (impl->midiVoices[channel][midiNote].token == note.id)
                impl->stopMidiNote(midiNote, channel);
    impl->players[note.pad]->releaseMelody(note.id);
    impl->routedPlayers[note.pad]->releaseMelody(note.id);
    return note.sequence >= 0 && note.sequence < Sequences && note.step >= 0 &&
           note.step < MaxSequenceSteps && impl->finishMelodyStep(note.sequence, note.step, note.id);
}

void Engine::finishMelodyRecording() {
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->finishMelodyRecording(false);
}
void Engine::addSongStep(int sequence, int repeats) {
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& s = impl->state;
    if (s.songLength >= MaxSongSteps)
        return;
    s.song[s.songLength++] = {std::clamp(sequence, 0, Sequences - 1), std::clamp(repeats, 1, 128)};
}
void Engine::editSongStep(int position, int sequence, int repeats) {
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& s = impl->state;
    if (position < 0 || position >= s.songLength)
        return;
    s.song[position] = {std::clamp(sequence, 0, Sequences - 1), std::clamp(repeats, 1, 128)};
}
void Engine::deleteSongStep(int position) {
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& s = impl->state;
    if (position < 0 || position >= s.songLength)
        return;
    for (int i = position; i + 1 < s.songLength; ++i)
        s.song[i] = s.song[i + 1];
    s.song[--s.songLength] = {};
    if (s.songPosition >= s.songLength)
        s.songPosition = s.songLength - 1;
    if (!s.songLength)
        s.songPlaying = false;
}
void Engine::clearSong() {
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& s = impl->state;
    s.song = {};
    s.songLength = 0;
    s.songPlaying = false;
    s.songPosition = -1;
    s.songRepeat = 0;
}
void Engine::playSong() {
    int first = -1;
    {
        std::lock_guard<std::mutex> lock(impl->mutex);
        if (impl->state.songLength)
            first = impl->state.song[0].sequence;
    }
    if (first < 0)
        return;
    selectSequence(first);
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& s = impl->state;
    s.songPlaying = true;
    s.songPosition = 0;
    s.songRepeat = 0;
    s.playing = true;
    impl->nextStep = 0;
    if (!impl->offlineRender)
        impl->metronome.startCount(s);
}
void Engine::setPlaying(bool playing) {
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& state = impl->state;
    if (!playing) {
        impl->finishMelodyRecording(true);
        impl->stopMidiVoices();
        impl->metronome.reset();
    } else if (!state.playing && state.step < 0) {
        impl->transportQuarters = 0.;
        impl->slideResync = true;
        impl->nextStep = state.sequences[state.sequence].firstPlaybackBar(state.songPlaying) * Steps;
        if (!impl->offlineRender)
            impl->metronome.startCount(state);
    }
    state.playing = playing;
}
void Engine::followHost(double bpm, bool playing, double quarterNotes, bool discontinuity) {
    if (!std::isfinite(bpm) || !std::isfinite(quarterNotes))
        return;
    std::scoped_lock lock(impl->mutex, impl->audioMutex);
    auto& state = impl->state;
    if (bpm <= 0) {
        state.hostTempo = 0;
        return;
    }
    const double previousTempo = state.hostTempo;
    state.hostTempo = std::clamp(bpm, 1., 999.);
    if (!playing) {
        if (state.playing) {
            impl->finishMelodyRecording(true);
            impl->stopMidiVoices();
            for (auto* player : impl->players) {
                if (player->isLoopPlaying())
                    player->release();
                player->stopRegions();
            }
            for (auto* player : impl->routedPlayers) {
                if (player->isLoopPlaying())
                    player->release();
                player->stopRegions();
            }
            impl->ratchetRemaining.fill(0);
            impl->gateRemaining.fill(0);
        }
        state.playing = false;
        state.songPlaying = false;
        impl->recordingSequence = -1;
        impl->metronome.reset();
        return;
    }
    if (!state.playing || discontinuity || state.songPlaying) {
        impl->transportQuarters = quarterNotes;
        impl->slideResync = true;
        impl->finishMelodyRecording(true);
        impl->stopMidiVoices();
        if (discontinuity) {
            impl->discardOutgoingAudio();
            for (auto* player : impl->players) {
                player->stop();
                player->stopMelody();
                player->stopRegions();
            }
            for (int track = 0; track < Pads; ++track)
                impl->resetRoutedVoice(track);
        }
        impl->metronome.reset();
        const auto& sequence = state.sequences[state.sequence];
        const auto meter = sequence.meter();
        const int steps = meter.stepsPerBar();
        const double quarters = meter.quarterNotes();
        const int first = sequence.firstPlaybackBar();
        const int bars = sequence.endPlaybackBar() - first;
        const double cycle = bars * quarters;
        const double phase = std::fmod(std::fmod(quarterNotes, cycle) + cycle, cycle);
        const int bar = std::min(bars - 1, int(phase / quarters)) + first;
        const double framesPerQuarter = Rate * 60. / state.hostTempo;
        double remaining = (phase - (bar - first) * quarters) * framesPerQuarter;
        int step = 0;
        for (; step < steps - 1; ++step) {
            const double duration = sequenceStepSamples(state.hostTempo, sequence, bar * Steps + step);
            if (remaining < duration - .5)
                break;
            remaining -= duration;
        }
        state.playBar = bar;
        state.step = step;
        if (remaining <= .5) {
            state.step = -1;
            impl->nextStep = bar * Steps + step;
            impl->untilStep = 0;
        } else {
            impl->nextStep = nextGridStep(bar, step + 1, sequence, false);
            impl->untilStep =
                std::max(0., sequenceStepSamples(state.hostTempo, sequence, bar * Steps + step) - remaining);
        }
        impl->stepDuration = sequenceStepSamples(state.hostTempo, sequence, bar * Steps + step);
        state.songPlaying = false;
        state.songPosition = -1;
        state.playing = true;
        impl->recordingSequence = -1;
        impl->timedCount = 0;
        impl->earlyStep = -1;
        impl->ratchetRemaining.fill(0);
        impl->gateRemaining.fill(0);
    } else if (previousTempo > 0 && previousTempo != state.hostTempo) {
        const double scale = previousTempo / state.hostTempo;
        impl->untilStep *= scale;
        impl->stepDuration *= scale;
        for (int i = 0; i < impl->timedCount; ++i) {
            impl->timedEvents[i].remaining *= scale;
            impl->timedEvents[i].interval *= scale;
        }
    }
}

HostedNote Engine::pressHostedNote(int pitch, int velocity) {
    if (pitch < 0 || pitch > 127 || velocity <= 0)
        return {};
    velocity = std::clamp(velocity, 1, 127);
    std::scoped_lock lock(impl->mutex, impl->audioMutex);
    const auto& state = impl->state;
    const auto& sequence = state.sequences[state.sequence];
    const auto& program = state.programs[state.program];
    if (program.type != ProgramType::Midi && !program.keyZones && sequence.mode == PerformanceMode::Drum) {
        const int pad = pitch - 36;
        if (pad < 0 || pad >= Pads)
            return {};
        impl->queuePadPress(pad, 0, velocity);
        return {pad, {}};
    }
    const auto token = ++impl->nextMelodyId;
    StepEvent event;
    event.velocity = velocity;
    const int track = sequence.melodySourceTrack();
    const int pad = impl->triggerTrack(track, pitch, event, 0., 0, token, sequence.rootNote);
    return {-1, {token, pad}};
}
void Engine::releaseHostedNote(HostedNote note) {
    if (note.melody)
        releaseMelody(note.melody);
    else if (note.pad >= 0)
        release(note.pad);
}
void Engine::setMetronome(MetronomeSettings settings) {
    if (settings.mode < MetronomeMode::Off || settings.mode > MetronomeMode::Both ||
        (settings.division != 0 && settings.division != 2 && settings.division != 4 &&
         settings.division != 8 && settings.division != 16) ||
        settings.countInBars < 0 || settings.countInBars > 2 || !std::isfinite(settings.level) ||
        settings.level < 0. || settings.level > 1.)
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->state.metronome = settings;
}
void Engine::setRecordArmed(bool armed) {
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->metronome.recordArmed = armed;
    if (!armed && impl->metronome.countFrames > 0)
        impl->metronome.reset();
}
void Engine::stop() {
    std::scoped_lock lock(impl->mutex, impl->audioMutex);
    auto& s = impl->state;
    impl->transportQuarters = 0.;
    impl->slideResync = true;
    impl->metronome.reset();
    impl->finishMelodyRecording(true);
    impl->stopMidiVoices();
    impl->discardOutgoingAudio();
    impl->recordingSequence = -1;
    impl->cancelPreparedProgram();
    s.playing = false;
    s.songPlaying = false;
    s.noteRepeat = false;
    s.arpeggiator = false;
    s.songPosition = -1;
    s.songRepeat = 0;
    s.queuedSequence = -1;
    s.queuedGroup = -1;
    s.step = -1;
    s.playBar = 0;
    s.mixPeak = s.peak = s.preLimiterPeak = s.limiterReductionDb = 0;
    s.trackPeaks = {};
    s.trackMeters = {};
    impl->trackMeterHold = {};
    impl->mixMeterHold = impl->preMeterHold = impl->outMeterHold = 0;
    impl->limiterGain = 1;
    impl->untilStep = impl->untilRepeat = 0;
    impl->nextStep = s.sequences[s.sequence].firstPlaybackBar() * Steps;
    impl->timedCount = 0;
    impl->earlyStep = -1;
    impl->repeatPad = -1;
    impl->resetArpeggio();
    impl->ratchetRemaining.fill(0);
    impl->gateRemaining.fill(0);
    for (int p = 0; p < Pads; ++p) {
        impl->players[p]->stop();
        impl->resetRoutedVoice(p);
        impl->pendingPitch[p].store(1000);
    }
    impl->previewPlayer->stop();
}
void Engine::setTempo(double t) {
    if (!std::isfinite(t))
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->state.tempo = std::clamp(t, 40., 240.);
}
void Engine::setVolume(double v) {
    if (!std::isfinite(v))
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->state.volume = std::clamp(v, 0., 1.);
    impl->state.preLimiterPeak = impl->state.peak = impl->state.limiterReductionDb = 0;
    impl->preMeterHold = impl->outMeterHold = 0;
}
void Engine::setMasterControl(MasterControl control, double normalized) {
    const int index = int(control);
    if (index < 0 || index >= int(MasterControl::Count) || !std::isfinite(normalized))
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->state.masterFx.values[index] = std::clamp(normalized, 0., 1.);
}
void Engine::setMasterStage(MasterStage stage, bool enabled) {
    const int index = int(stage);
    if (index < 0 || index >= int(MasterStage::Count))
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->state.masterFx.enabled[index] = enabled;
}
void Engine::resetMeters() {
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->state.trackPeaks = {};
    impl->state.trackMeters = {};
    impl->state.mixPeak = impl->state.preLimiterPeak = impl->state.peak = impl->state.limiterReductionDb = 0;
    impl->trackMeterHold = {};
    impl->mixMeterHold = impl->preMeterHold = impl->outMeterHold = 0;
}
void Engine::setNoteRepeat(bool enabled, bool arpeggiator) {
    std::scoped_lock lock(impl->mutex, impl->audioMutex);
    const bool nextArp = enabled && arpeggiator;
    if (!enabled || impl->state.arpeggiator != nextArp) {
        impl->resetArpeggio();
        impl->repeatPad = -1;
    }
    impl->state.noteRepeat = enabled;
    impl->state.arpeggiator = nextArp;
    impl->untilRepeat = 0;
    if (!enabled)
        impl->repeatPad = -1;
}
void Engine::setRepeatDivision(int division) {
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->state.repeatDivision = division <= 4 ? 4 : division <= 8 ? 8 : division <= 16 ? 16 : 32;
    impl->untilRepeat = 0;
}
void Engine::setRepeatVoice(int pad, int semitones, bool held, int velocity) {
    if (pad < 0 || pad >= Pads)
        return;
    std::scoped_lock lock(impl->mutex, impl->audioMutex);
    if (held) {
        impl->repeatPad = pad;
        impl->repeatPitch = std::clamp(semitones, -48, 48);
        impl->repeatVelocity = std::clamp(velocity, 1, 127);
        impl->untilRepeat = 0;
    } else if (impl->repeatPad == pad)
        impl->repeatPad = -1;
}
void Engine::holdArpeggioNote(int sourcePad, int note, bool held) {
    if (sourcePad < 0 || sourcePad >= Pads || note < 0 || note > 127)
        return;
    std::scoped_lock lock(impl->mutex, impl->audioMutex);
    impl->arpSource = sourcePad;
    impl->arpHeld[note] = held;
    if (held)
        impl->arpVelocity[note] = 127;
    if (held && impl->arpIndex < 0)
        impl->untilRepeat = 0;
    if (!held && note == impl->arpIndex)
        impl->arpIndex = -1;
}
uint64_t Engine::holdArpeggioNotes(int sourcePad, const MelodyNotes& notes, int velocity) {
    if (sourcePad < 0 || sourcePad >= Pads || notes.front() < 0)
        return 0;
    std::scoped_lock lock(impl->mutex, impl->audioMutex);
    if (!impl->state.arpeggiator)
        return 0;
    impl->arpSource = sourcePad;
    for (int note : notes)
        if (note >= 0 && note < 128) {
            ++impl->arpHeld[note];
            impl->arpVelocity[note] = std::clamp(velocity, 1, 127);
        }
    if (impl->arpIndex < 0)
        impl->untilRepeat = 0;
    return impl->arpGeneration;
}
void Engine::releaseArpeggioNotes(const MelodyNotes& notes, uint64_t generation) {
    if (!generation)
        return;
    std::scoped_lock lock(impl->mutex, impl->audioMutex);
    if (generation != impl->arpGeneration)
        return;
    for (int note : notes) {
        if (note < 0 || note >= 128 || !impl->arpHeld[note])
            continue;
        if (--impl->arpHeld[note] == 0 && note == impl->arpIndex)
            impl->arpIndex = -1;
    }
}
void Engine::snapshotInto(Snapshot& result, int editSequence, int editBar) {
    // Audio can change the active sample layer at a pattern boundary or on a
    // velocity/cycle trigger. Keep state and layer metadata under one coherent
    // lock scope so the UI never observes half of two different Programs.
    {
        std::scoped_lock lock(impl->mutex, impl->metadataMutex);
        const auto& state = impl->state;
        result.active = state.active;
        result.edits = state.edits;
        result.progress = state.progress;
        result.sequences = state.sequences;
        result.programs = state.programs;
        result.returns = state.returns;
        result.metronome = state.metronome;
        result.countInBeats = impl->metronome.beatsRemaining();
        result.song = state.song;
        result.tempo = state.tempo;
        result.hostTempo = state.hostTempo;
        result.volume = state.volume;
        result.playing = state.playing;
        result.songPlaying = state.songPlaying;
        result.noteRepeat = state.noteRepeat;
        result.arpeggiator = state.arpeggiator;
        result.repeatDivision = state.repeatDivision;
        result.step = state.step;
        result.playBar = state.playBar;
        result.viewBar = state.viewBar;
        result.sequence = state.sequence;
        result.queuedSequence = state.queuedSequence;
        result.group = state.group;
        result.queuedGroup = state.queuedGroup;
        result.program = state.program;
        result.queuedProgram = state.queuedProgram;
        result.selectedTrack = state.selectedTrack;
        result.songLength = state.songLength;
        result.songPosition = state.songPosition;
        result.songRepeat = state.songRepeat;
        result.mixPeak = state.mixPeak;
        result.peak = state.peak;
        result.preLimiterPeak = state.preLimiterPeak;
        result.limiterReductionDb = state.limiterReductionDb;
        result.trackPeaks = state.trackPeaks;
        result.trackMeters = state.trackMeters;
        result.masterFx = state.masterFx;
        result.performanceMacros = state.performanceMacros;
        result.macroMotion = state.macroMotion;
        result.performanceScenes = state.performanceScenes;
        result.sceneBlend = state.sceneBlend;
        result.blockSlide = state.blockSlide;
        result.compressorReductionDb = state.compressorReductionDb;
        result.masterLimiterReductionDb = state.masterLimiterReductionDb;
        if (editSequence >= 0 && editSequence < Sequences) {
            result.sequence = editSequence;
            result.program = state.sequences[editSequence].program;
            result.viewBar = std::clamp(editBar, 0, state.sequences[editSequence].bars - 1);
        }
        if (result.program != state.program || result.sequence != state.sequence) {
            result.active = {};
            result.progress = {};
            result.trackPeaks = {};
            result.trackMeters = {};
        }
        const auto& program = state.programs[result.program];
        const bool clipQueue = result.program == state.program && state.playing &&
                               program.type == ProgramType::Clip && program.clipLaunchDivision;
        for (int pad = 0; pad < Pads; ++pad)
            result.queuedClips[pad] = clipQueue && impl->pendingPitch[pad].load() != 1000;
        const auto& sequence = state.sequences[result.sequence];
        const int first = result.viewBar * Steps;
        result.melody.fill(-1);
        for (int p = 0; p < Pads; ++p)
            for (int step = 0; step < Steps; ++step)
                result.pattern[p][step] = sequence.drum[p][first + step];
        for (int step = 0; step < Steps; ++step)
            result.melody[step] = sequence.editMelody().melody[first + step];
        for (int pad = 0; pad < Pads; ++pad) {
            const auto& bank = impl->banks[result.program][pad];
            result.edits[pad] = bank.edit;
            result.keyZones[pad] = bank.zone;
            const auto& primary = bank.layers[0];
            result.names[pad] = primary.name;
            result.paths[pad] = primary.path;
            result.waveforms[pad] = primary.waveform;
            result.durations[pad] = primary.duration;
            for (int layer = 0; layer < PadLayers; ++layer) {
                const auto& source = bank.layers[layer];
                result.layers[pad][layer] = {source.name,          source.path,        source.duration,
                                             source.velocityStart, source.velocityEnd, source.reverse,
                                             source.loaded};
            }
        }
    }
}
Snapshot Engine::snapshot() {
    Snapshot result;
    snapshotInto(result);
    return result;
}
Snapshot Engine::editingSnapshot(int sequence, int bar) {
    Snapshot result;
    snapshotInto(result, sequence, bar);
    return result;
}
bool Engine::refreshRuntimeSnapshot(Snapshot& result) {
    std::lock_guard<std::mutex> lock(impl->mutex);
    const auto& state = impl->state;
    if (result.sequence != state.sequence || result.group != state.group || result.program != state.program ||
        result.viewBar != state.viewBar)
        return false;
    result.active = state.active;
    result.progress = state.progress;
    result.trackPeaks = state.trackPeaks;
    result.trackMeters = state.trackMeters;
    result.compressorReductionDb = state.compressorReductionDb;
    result.masterLimiterReductionDb = state.masterLimiterReductionDb;
    const auto& program = state.programs[state.program];
    const bool clipQueue = state.playing && program.type == ProgramType::Clip && program.clipLaunchDivision;
    for (int pad = 0; pad < Pads; ++pad)
        result.queuedClips[pad] = clipQueue && impl->pendingPitch[pad].load() != 1000;
    result.sequences[state.sequence].localTempo = state.sequences[state.sequence].localTempo;
    result.sequences[state.sequence].signature = state.sequences[state.sequence].signature;
    result.sequences[state.sequence].barTempos = state.sequences[state.sequence].barTempos;
    result.tempo = state.tempo;
    result.hostTempo = state.hostTempo;
    result.volume = state.volume;
    result.playing = state.playing;
    result.songPlaying = state.songPlaying;
    result.noteRepeat = state.noteRepeat;
    result.arpeggiator = state.arpeggiator;
    result.repeatDivision = state.repeatDivision;
    result.step = state.step;
    result.playBar = state.playBar;
    result.queuedSequence = state.queuedSequence;
    result.queuedGroup = state.queuedGroup;
    result.queuedProgram = state.queuedProgram;
    result.selectedTrack = state.selectedTrack;
    result.songPosition = state.songPosition;
    result.songRepeat = state.songRepeat;
    result.mixPeak = state.mixPeak;
    result.peak = state.peak;
    result.preLimiterPeak = state.preLimiterPeak;
    result.limiterReductionDb = state.limiterReductionDb;
    result.countInBeats = impl->metronome.beatsRemaining();
    result.blockSlide = state.blockSlide;
    return true;
}
void Engine::render(float* out) {
    renderBlock(out, false);
}
void Engine::renderBlock(float* out, bool dry) {
    std::fill(out, out + Block * 2, 0.f);
    // Never drop an audio block or pause the sample clock because the UI is reading.
    std::scoped_lock lock(impl->mutex, impl->audioMutex);
    auto& s = impl->state;
    auto& metronome = impl->metronome;
    const bool counting = s.playing && metronome.countFrames > 0;
    const auto advancing = [&]() {
        return s.playing && !counting;
    };
    const bool transportWasPlaying = advancing();
    const double quartersAtStart = impl->transportQuarters;
    int clickOffset = -1;
    int captureStartFrame = 0;
    bool clickAccent = false;
    int transitionFrame = -1;
    bool overlap = false;
    double outgoingStepsPerFrame = 0.;
    const auto& outgoing = s.sequences[s.sequence];
    const int firstStep = outgoing.firstPlaybackBar(s.songPlaying) * Steps;
    const bool songChange = s.songPlaying && s.songPosition + 1 < s.songLength &&
                            s.songRepeat + 1 >= s.song[s.songPosition].repeats;
    const bool pendingChange =
        s.songPlaying ? songChange
                      : (s.queuedSequence >= 0 && (s.queuedSequence != s.sequence ||
                                                   s.sequences[s.queuedSequence].program != s.program));
    // A musical boundary can land inside a render block. Preserve the old
    // audio up to that sample and schedule the new pattern in this same block.
    if (advancing() && impl->nextStep == firstStep && s.step >= 0 && pendingChange &&
        impl->untilStep < Block - .5) {
        transitionFrame = std::max(0, int(std::lround(impl->untilStep)));
        overlap = impl->captureOutgoingAudio(transitionFrame);
        const auto oldMeter = outgoing.meter();
        outgoingStepsPerFrame = s.tempoAtBar(s.sequence, s.playBar) * oldMeter.stepsPerBar() /
                                (Rate * 60. * oldMeter.quarterNotes());
    }
    if (advancing() && (impl->untilStep <= 0 || transitionFrame >= 0) && impl->nextStep == firstStep) {
        int incomingProgram = -1;
        if (s.step >= 0 && s.songPlaying) {
            const auto& item = s.song[s.songPosition];
            if (++s.songRepeat >= item.repeats) {
                s.songRepeat = 0;
                if (++s.songPosition >= s.songLength) {
                    s.playing = s.songPlaying = false;
                    s.songPosition = -1;
                    impl->finishMelodyRecording(true);
                    impl->stopMidiVoices();
                    for (auto* player : impl->players) {
                        if (player->isLoopPlaying())
                            player->release();
                        player->stopRegions();
                    }
                    for (int track = 0; track < Pads; ++track)
                        impl->resetRoutedVoice(track);
                } else {
                    s.sequence = s.song[s.songPosition].sequence;
                    s.viewBar = s.playBar = 0;
                    incomingProgram = s.sequences[s.sequence].program;
                    impl->nextStep = 0;
                }
            }
        } else if (s.step >= 0 && s.queuedSequence >= 0) {
            s.sequence = s.queuedSequence;
            s.queuedSequence = -1;
            incomingProgram = s.sequences[s.sequence].program;
            s.viewBar = s.playBar = s.sequences[s.sequence].firstPlaybackBar();
            impl->nextStep = s.playBar * Steps;
        }
        if (transitionFrame >= 0) {
            impl->timedCount = 0;
            impl->earlyStep = -1;
            impl->ratchetRemaining.fill(0);
            impl->gateRemaining.fill(0);
            impl->stopMidiVoices();
            for (auto* player : impl->players)
                player->stop();
            for (int track = 0; track < Pads; ++track) {
                impl->pendingPitch[track].store(1000);
                impl->resetRoutedVoice(track);
            }
        }
        if (incomingProgram >= 0) {
            impl->prepareProgram(incomingProgram);
            impl->activatePreparedProgram();
            s.queuedProgram = -1;
        }
        if (s.queuedGroup >= 0 && s.sequence == s.queuedGroup) {
            s.group = s.queuedGroup;
            s.queuedGroup = -1;
        }
    }
    const auto& activeSequence = s.sequences[s.sequence];
    const auto meter = activeSequence.meter();
    const int stepsPerBar = meter.stepsPerBar();
    const bool stepDue = impl->untilStep <= 0 || transitionFrame >= 0;
    const int firstFrame = std::max(0, transitionFrame);
    const int tempoBar = advancing() ? (stepDue ? impl->nextStep / Steps : s.playBar) : s.viewBar;
    const double tempo = s.tempoAtBar(s.sequence, tempoBar);
    const auto& program = s.programs[s.program];
    const bool clips = program.type == ProgramType::Clip;
    const bool midi = program.type == ProgramType::Midi;
    const int launchDivision = advancing() && clips ? program.clipLaunchDivision : 0;
    auto launchPad = [&](int pad, int delay = 0) {
        const int pitch = impl->pendingPitch[pad].exchange(1000);
        if (pitch == 1000)
            return false;
        impl->triggerPad(pad, pitch, impl->pendingVelocity[pad].exchange(127), false, delay);
        return true;
    };
    auto automationValue = [&](const AutomationPoints& lane, int step, double fallback) {
        if (step < 0)
            return fallback;
        const int position =
            std::min(step / Steps, activeSequence.bars - 1) * Steps + std::min(step % Steps, stepsPerBar - 1);
        const int point = lane.held(position, activeSequence.bars * Steps, stepsPerBar);
        return point == AutomationUnset ? fallback : point / double(AutomationResolution);
    };
    const bool anySolo = std::any_of(activeSequence.tracks.begin(), activeSequence.tracks.end(),
                                     [](const auto& track) { return track.solo; });
    for (int track = 0; track < Pads; ++track)
        if (impl->routedPrograms[track] >= 0 &&
            (impl->routedPrograms[track] != activeSequence.tracks[track].programOverride ||
             impl->routedPads[track] != activeSequence.tracks[track].sourcePad))
            impl->resetRoutedVoice(track);
    auto applyTrackMix = [&](int absoluteStep) {
        const auto& sequence = s.sequences[s.sequence];
        const bool continuous = clips || program.type == ProgramType::Audio;
        const bool clipSolo = continuous && std::any_of(sequence.tracks.begin(), sequence.tracks.end(),
                                                        [](const auto& track) { return track.solo; });
        for (int p = 0; p < Pads; ++p) {
            const auto& track = sequence.tracks[p];
            const auto& edit = s.edits[p];
            const auto& automation = sequence.trackAutomation[p];
            const double level = automationValue(automation.level, absoluteStep, track.level);
            const double pan = automationValue(automation.pan, absoluteStep, (track.pan + 1.) * .5) * 2. - 1.;
            const bool muted = edit.mute || (continuous && (track.mute || (clipSolo && !track.solo)));
            impl->players[p]->projectTempo = tempo;
            impl->players[p]->setTrackMix(muted ? 0. : level, std::clamp(pan + edit.pan, -1., 1.));
            impl->players[p]->pauseRegions(!advancing());
            auto& routed = *impl->routedPlayers[p];
            routed.projectTempo = tempo;
            routed.pauseRegions(!advancing());
            const bool muteRouted = track.mute || (anySolo && !track.solo);
            routed.setTrackMix(muteRouted ? 0. : level, std::clamp(pan + routed.edit.pan, -1., 1.));
        }
    };
    auto applyEffectAutomation = [&](int absoluteStep) {
        const auto& sequence = s.sequences[s.sequence];
        std::array<std::array<std::array<int, InsertParameters>, InsertSlots>, Pads> desired{};
        for (auto& pad : desired)
            for (auto& slot : pad)
                slot.fill(AutomationUnset);
        if (absoluteStep >= 0)
            for (const auto& lane : sequence.effectAutomation)
                if (lane.pad >= 0 && lane.pad < Pads && lane.slot >= 0 && lane.slot < InsertSlots &&
                    lane.parameter >= 0 && lane.parameter < InsertParameters) {
                    const double held = automationValue(lane.values, absoluteStep, -1.);
                    if (held >= 0)
                        desired[lane.pad][lane.slot][lane.parameter] = std::clamp(
                            int(std::lround(held * AutomationResolution)), 0, AutomationResolution);
                }
        for (int pad = 0; pad < Pads; ++pad)
            for (int slot = 0; slot < InsertSlots; ++slot) {
                const int count = insertParameterCount(s.edits[pad].inserts[slot].effect);
                for (int parameter = 0; parameter < count; ++parameter) {
                    const int requested = desired[pad][slot][parameter];
                    auto& applied = impl->appliedEffectAutomation[pad][slot][parameter];
                    if (requested == applied)
                        continue;
                    const double value = requested == AutomationUnset
                                             ? s.edits[pad].inserts[slot].parameters[parameter]
                                             : requested / double(AutomationResolution);
                    impl->players[pad]->effects->setEffectParameter(slot, parameter, float(value));
                    applied = requested;
                }
            }
    };
    const int modulationStep = advancing() ? std::max(0, s.playBar * Steps + std::max(0, s.step)) : -1;
    impl->applyMacroMotion(activeSequence, modulationStep);
    applyTrackMix(modulationStep);
    applyEffectAutomation(advancing() ? std::max(0, s.playBar * Steps + std::max(0, s.step)) : -1);
    if (!launchDivision)
        for (int p = 0; p < Pads; ++p)
            launchPad(p);
    if (advancing() && stepDue) {
        for (int channel = 0; channel < 16; ++channel)
            for (int note = 0; note < 128; ++note) {
                auto& voice = impl->midiVoices[channel][note];
                if (voice.gate > 0 && --voice.gate == 0)
                    impl->stopMidiNote(note, channel);
            }
    }
    for (int p = 0; p < Pads; ++p)
        if (impl->ratchetRemaining[p] > 0) {
            impl->ratchetUntil[p] -= Block;
            while (impl->ratchetRemaining[p] > 0 && impl->ratchetUntil[p] <= 0) {
                StepEvent event;
                event.velocity = impl->ratchetVelocity[p];
                impl->triggerTrack(p, -1, event, 0., 0);
                --impl->ratchetRemaining[p];
                impl->ratchetUntil[p] += impl->ratchetInterval[p];
            }
        }
    if (s.noteRepeat) {
        if (impl->untilRepeat <= 0) {
            if (s.arpeggiator) {
                int note = -1;
                for (int offset = 1; offset <= 128; ++offset) {
                    const int candidate = (impl->arpIndex + offset + 128) % 128;
                    if (impl->arpHeld[candidate]) {
                        note = candidate;
                        break;
                    }
                }
                if (note >= 0) {
                    impl->arpIndex = note;
                    const int root = s.sequences[s.sequence].rootNote;
                    impl->triggerArpeggio(impl->arpSource, note, root, impl->arpVelocity[note]);
                }
            } else if (impl->repeatPad >= 0)
                impl->triggerPad(impl->repeatPad, impl->repeatPitch, impl->repeatVelocity);
            impl->untilRepeat += Rate * 60. / tempo * 4. / s.repeatDivision;
        }
        impl->untilRepeat -= Block;
    } else
        impl->untilRepeat = 0;
    auto eligible = [&](int track) {
        const auto& data = activeSequence.tracks[track];
        return !data.mute && (!anySolo || data.solo);
    };
    auto enqueue = [&](int pad, int note, StepEvent event, double time, double interval, bool early) {
        if (event.probability == 0)
            return;
        if (event.probability < 100) {
            impl->randomState = impl->randomState * 1664525u + 1013904223u;
            if (int((impl->randomState >> 16) % 100u) >= event.probability)
                return;
        }
        if (early)
            ++event.length;
        impl->timedEvents[impl->timedCount++] = {event, time, interval / event.ratchet, pad, note};
    };
    if (advancing()) {
        if (stepDue) {
            auto& sequence = s.sequences[s.sequence];
            const int absolute = impl->nextStep;
            s.step = absolute % Steps;
            s.playBar = absolute / Steps;
            impl->applyMacroMotion(sequence, absolute);
            applyTrackMix(absolute);
            if (impl->capture.state == LoopCaptureState::Armed && absolute % Steps == 0) {
                impl->capture.state = LoopCaptureState::Recording;
                captureStartFrame = firstFrame;
            }
            impl->recordingSequence = s.sequence;
            impl->recordingStep = absolute;
            applyEffectAutomation(absolute);
            const bool early = impl->earlyStep == absolute;
            const double stepSamples = sequenceStepSamples(tempo, sequence, absolute);
            impl->stepDuration = stepSamples;
            if (metronome.shouldClick(s.metronome.mode)) {
                const int division = s.metronome.division;
                const int interval = division
                                         ? std::max(1, meter.denominator * meter.stepsPerBeat() / division)
                                         : meter.stepsPerBeat();
                if (s.step % interval == 0) {
                    clickOffset = firstFrame;
                    clickAccent = s.step == 0;
                }
            }
            const int launchInterval =
                launchDivision == 1 ? stepsPerBar : recordingQuantum(meter, launchDivision);
            const bool launchStep = launchDivision && s.step % launchInterval == 0;
            for (int p = 0; p < Pads; ++p) {
                if (impl->gateRemaining[p] > 0 && --impl->gateRemaining[p] == 0) {
                    const auto& track = sequence.tracks[p];
                    if (track.programOverride < 0) {
                        if (!clips && s.edits[p].samplePlay == SamplePlayType::NoteOn)
                            impl->players[p]->release();
                    } else if (s.programs[track.programOverride].type != ProgramType::Clip &&
                               impl->routedPlayers[p]->edit.samplePlay == SamplePlayType::NoteOn) {
                        impl->routedPlayers[p]->release();
                    }
                }
                if (launchStep && launchPad(p, firstFrame))
                    continue;
                const auto& event = sequence.drumEvents[p][absolute];
                if (sequence.drum[p][absolute] && eligible(p) && !(early && event.timingOffset < 0))
                    enqueue(p, -1, event,
                            std::max(double(firstFrame),
                                     event.timingOffset * stepSamples * .01 + impl->untilStep),
                            stepSamples, false);
            }
            for (auto* player : impl->players)
                player->advanceMelodyGates();
            for (auto* player : impl->routedPlayers)
                player->advanceMelodyGates();
            for (const auto& region : sequence.audioRegions) {
                if (region.step != absolute || !eligible(region.pad))
                    continue;
                const int remaining =
                    (sequence.endPlaybackBar(s.songPlaying) - s.playBar) * stepsPerBar - s.step;
                if (remaining > 0)
                    impl->triggerAudioRegion(region, std::min(region.length, remaining), firstFrame);
            }
            auto visitLanes = [&](int step, auto visit) {
                sequence.forMelodyNotes(step, [&](int note, const StepEvent& event) {
                    visit(-1, sequence.sourcePad, note, event);
                });
                for (const auto& lane : sequence.trackMelodies) {
                    if (!eligible(lane.track))
                        continue;
                    lane.notes.forMelodyNotes(step, [&](int note, const StepEvent& event) {
                        visit(lane.track, lane.track, note, event);
                    });
                }
            };
            visitLanes(absolute, [&](int lane, int track, int note, const StepEvent& event) {
                if (early && event.timingOffset < 0)
                    return;
                if (!impl->consumeMelodySuppression(s.sequence, absolute, lane, note))
                    enqueue(track, note, event,
                            std::max(double(firstFrame),
                                     event.timingOffset * stepSamples * .01 + impl->untilStep),
                            stepSamples, false);
            });
            impl->nextStep = nextGridStep(s.playBar, s.step + 1, sequence, s.songPlaying);
            // At a pattern boundary the next sequence/Program can change.
            // Clamp negative offsets on its first step to that boundary.
            impl->earlyStep =
                impl->nextStep != sequence.firstPlaybackBar(s.songPlaying) * Steps ? impl->nextStep : -1;
            if (impl->earlyStep >= 0) {
                const int next = impl->earlyStep;
                const double nextTempo = s.tempoAtBar(s.sequence, next / Steps);
                const double interval = sequenceStepSamples(nextTempo, sequence, next);
                for (int p = 0; p < Pads; ++p) {
                    const auto& event = sequence.drumEvents[p][next];
                    if (sequence.drum[p][next] && eligible(p) && event.timingOffset < 0)
                        enqueue(p, -1, event, stepSamples * (1. + event.timingOffset * .01) + impl->untilStep,
                                interval, true);
                }
                visitLanes(next, [&](int lane, int track, int note, const StepEvent& event) {
                    if (event.timingOffset < 0 &&
                        !impl->consumeMelodySuppression(s.sequence, next, lane, note))
                        enqueue(track, note, event,
                                stepSamples * (1. + event.timingOffset * .01) + impl->untilStep, interval,
                                true);
                });
            }
            impl->untilStep += stepSamples;
        }
        auto& pending = impl->timedEvents;
        int stillPending = 0;
        for (int i = 0; i < impl->timedCount; ++i) {
            auto item = pending[i];
            if (item.remaining >= Block) {
                item.remaining -= Block;
                pending[stillPending++] = item;
                continue;
            }
            const int delay = std::clamp(int(std::lround(item.remaining)), 0, Block - 1);
            const int pad = item.pad;
            const auto& event = item.event;
            if (item.note >= 0) {
                impl->triggerTrack(pad, item.note, event, item.interval, delay);
                continue;
            }
            if (!eligible(pad))
                continue;
            impl->triggerTrack(pad, -1, event, item.interval, delay);
            const int routed = activeSequence.tracks[pad].programOverride;
            if (routed < 0 && midi)
                impl->midiVoices[program.midiChannel - 1][impl->midiPadNote(pad)].gate = event.length;
            const bool loop = routed < 0
                                  ? clips && s.edits[pad].samplePlay == SamplePlayType::NoteOn
                                  : s.programs[routed].type == ProgramType::Clip &&
                                        impl->routedPlayers[pad]->edit.samplePlay == SamplePlayType::NoteOn;
            if (loop)
                continue;
            impl->gateRemaining[pad] = event.length;
            impl->ratchetRemaining[pad] = event.ratchet - 1;
            impl->ratchetVelocity[pad] = event.velocity;
            impl->ratchetInterval[pad] = item.interval;
            impl->ratchetUntil[pad] = item.interval + delay;
        }
        impl->timedCount = stillPending;
        impl->untilStep -= Block;
        impl->recordingClock += firstFrame * outgoingStepsPerFrame + (Block - firstFrame) * tempo *
                                                                         stepsPerBar /
                                                                         (Rate * 60. * meter.quarterNotes());
        impl->transportQuarters += Block * tempo / (Rate * 60.);
        for (int i = 0; i < CustomQLinks; ++i)
            if (s.macroMotion[i].wave != MacroWave::Off) {
                auto& phase = impl->macroPhase[i];
                phase = std::fmod(phase + s.macroMotion[i].rate * Block / Rate, 1.);
            }
    }
    std::array<AudIO::Buffer<float>*, SendBuses> sendBuffers{};
    for (int bus = 0; bus < SendBuses; ++bus) {
        auto& send = impl->returns[bus];
        if (!send.effects || !s.returns[bus].active())
            continue;
        send.buffer->clearOutputs();
        sendBuffers[bus] = send.buffer.get();
    }
    for (int track = 0; track < Pads; ++track) {
        impl->players[track]->setSendTargets(sendBuffers, activeSequence.tracks[track].sends);
        impl->routedPlayers[track]->setSendTargets(sendBuffers, activeSequence.tracks[track].sends);
        if (transitionFrame >= 0) {
            impl->players[track]->fadeIn(transitionFrame, overlap);
            impl->routedPlayers[track]->fadeIn(transitionFrame, overlap);
        }
    }
    impl->graph->process(*impl->buffer);
    impl->mixOutgoingAudio(sendBuffers);
    impl->mixReturns();
    const auto* left = impl->buffer->getOutputBuffer(0);
    const auto* right = impl->buffer->getOutputBuffer(1);
    if (dry) {
        for (int frame = 0; frame < Block; ++frame) {
            out[frame * 2] = left[frame];
            out[frame * 2 + 1] = right[frame];
        }
        return;
    }
    auto* decks = impl->slideDecks.get();
    const bool sliding =
        decks && s.blockSlide.enabled && transportWasPlaying && !s.songPlaying && !impl->offlineRender;
    std::array<std::array<float, Block * 2>, 2> deckAudio{};
    if (sliding) {
        for (int deck = 0; deck < 2; ++deck) {
            auto& engine = *decks->deck[deck];
            engine.followHost(tempo, true, quartersAtStart, impl->slideResync || !decks->running);
            engine.renderBlock(deckAudio[deck].data(), true);
        }
        impl->slideResync = false;
    }
    if (decks)
        decks->running = sliding;
    impl->previewBuffer->clearOutputs();
    impl->previewPlayer->renderTransition(*impl->previewBuffer);
    const auto* previewLeft = impl->previewBuffer->getOutputBuffer(0);
    const auto* previewRight = impl->previewBuffer->getOutputBuffer(1);
    float mixPeak = 0, preLimiterPeak = 0;
    impl->masterFx.beginBlock(s.masterFx);
    for (int n = 0; n < Block; ++n) {
        float l = std::isfinite(left[n]) ? left[n] : 0.f;
        float r = std::isfinite(right[n]) ? right[n] : 0.f;
        if (sliding) {
            decks->mix += (s.blockSlide.position - decks->mix) * .004;
            decks->amount += (1. - decks->amount) * .004;
            const auto mix = [&](int channel, float primary) {
                const int i = n * 2 + channel;
                const double blend = deckAudio[0][i] * (1. - decks->mix) + deckAudio[1][i] * decks->mix;
                return float(primary * (1. - decks->amount) + blend * decks->amount);
            };
            l = mix(0, l);
            r = mix(1, r);
        } else if (decks)
            decks->amount = 0.;
        l += previewLeft[n];
        r += previewRight[n];
        mixPeak = std::max({mixPeak, std::abs(l), std::abs(r)});
        impl->masterFx.process(l, r);
        impl->currentVolume += (float(s.volume) - impl->currentVolume) * .004f;
        const float master = s.volume == 0 ? 0.f : impl->currentVolume;
        out[n * 2] = l * master;
        out[n * 2 + 1] = r * master;
        preLimiterPeak = std::max({preLimiterPeak, std::abs(out[n * 2]), std::abs(out[n * 2 + 1])});
    }
    s.compressorReductionDb = impl->masterFx.compressorReduction();
    s.masterLimiterReductionDb = impl->masterFx.limiterReduction();
    // Stereo-linked sample peak limiter.  The previous block-wide limiter
    // reduced the complete 5.3 ms block from one isolated transient and then
    // recovered for roughly a third of a second.  On drums this audibly
    // pumped and made the output weak.  Attack only at the offending sample;
    // release smoothly over 50 ms while keeping the hard ceiling as a final
    // numerical safety net.
    // 1 - exp(-1 / (48000 * 0.050)); written explicitly because std::exp is
    // not constexpr in the C++17 mode used by the MSVC release build.
    constexpr float limiterRelease = .0004165799f;
    float postLimiterPeak = 0, minimumLimiterGain = 1;
    for (int frame = 0; frame < Block; ++frame) {
        const float framePeak = std::max(std::abs(out[frame * 2]), std::abs(out[frame * 2 + 1]));
        const float targetGain = framePeak > MasterCeiling ? MasterCeiling / framePeak : 1.f;
        if (targetGain < 1.f)
            impl->limiterGain = std::min(impl->limiterGain, targetGain);
        else
            impl->limiterGain += (1.f - impl->limiterGain) * limiterRelease;
        impl->limiterGain = std::clamp(impl->limiterGain, 0.f, 1.f);
        minimumLimiterGain = std::min(minimumLimiterGain, impl->limiterGain);
        for (int channel = 0; channel < 2; ++channel) {
            auto& sample = out[frame * 2 + channel];
            sample = std::clamp(sample * impl->limiterGain, -MasterCeiling, MasterCeiling);
            postLimiterPeak = std::max(postLimiterPeak, std::abs(sample));
        }
    }
    if (transportWasPlaying && impl->capture.state == LoopCaptureState::Recording) {
        auto& capture = impl->capture;
        const int count = std::min(Block - captureStartFrame, capture.total - capture.frames);
        const auto* input = out + captureStartFrame * 2;
        auto destination = impl->loopInProgress.audio.begin() + capture.frames * 2;
        if (impl->captureOverdub) {
            const auto previous = impl->loopTake.audio.begin() + capture.frames * 2;
            for (int i = 0; i < count * 2; ++i)
                destination[i] = std::clamp(previous[i] + input[i], -MasterCeiling, MasterCeiling);
        } else
            std::copy_n(input, count * 2, destination);
        capture.frames += count;
        if (capture.frames == capture.total)
            capture.state = LoopCaptureState::Ready;
    }
    if (!impl->offlineRender) {
        if (counting) {
            if (metronome.untilBeat < Block) {
                clickOffset = std::max(0, int(metronome.untilBeat));
                clickAccent = metronome.beatsRemaining() % meter.numerator == 0;
                metronome.untilBeat += metronome.beatFrames;
            }
            metronome.untilBeat -= Block;
            metronome.countFrames -= Block;
        }
        metronome.mix(out, float(s.metronome.level * s.volume), clickOffset, clickAccent);
    }
    // A deterministic 250 ms peak hold makes short drums readable without
    // leaving an obsolete red peak on screen after a fader was lowered.
    constexpr int meterHoldBlocks = 47;
    constexpr float meterRelease = .95f;
    auto updateMeter = [&](float current, float& held, int& hold, int duration) {
        if (current >= held) {
            held = current;
            hold = duration;
        } else if (hold > 0)
            --hold;
        else
            held = std::max(current, held * meterRelease);
    };
    updateMeter(mixPeak, s.mixPeak, impl->mixMeterHold, meterHoldBlocks);
    updateMeter(preLimiterPeak, s.preLimiterPeak, impl->preMeterHold, meterHoldBlocks);
    updateMeter(postLimiterPeak, s.peak, impl->outMeterHold, 8);
    s.limiterReductionDb =
        minimumLimiterGain < 1.f ? float(-20. * std::log10(std::max(minimumLimiterGain, 1e-6f))) : 0.f;
    for (int pad = 0; pad < Pads; ++pad) {
        s.active[pad] = impl->players[pad]->isPlaying();
        s.progress[pad] = impl->players[pad]->progress();
        const float peak = std::max(impl->players[pad]->outputPeak(), impl->routedPlayers[pad]->outputPeak());
        s.trackMeters[pad] = std::max(peak, s.trackMeters[pad] * .86f);
        updateMeter(peak, s.trackPeaks[pad], impl->trackMeterHold[pad], 28);
    }
}
namespace {
bool readKeyZone(std::istream& input, KeyZone& zone) {
    return bool(input >> zone.root >> zone.low >> zone.high) && zone.root >= 0 && zone.root <= 127 &&
           zone.low >= 0 && zone.high <= 127 && zone.low <= zone.high;
}
void writeKeyZone(std::ostream& output, const KeyZone& zone) {
    output << zone.root << ' ' << zone.low << ' ' << zone.high << '\n';
}
void writeSequenceLanes(std::ostream& f, const SequenceData& sequence, int bars, bool longFormat,
                        bool extended) {
    const int steps = bars * Steps;
    f << "DRUM";
    for (const auto& lane : sequence.drum) {
        // Older files store one 64-bit mask per track. Version 30 stores
        // one mask per measure and keeps the track-major order.
        const int maskSteps = longFormat ? Steps : LegacyBars * Steps;
        for (int start = 0; start < steps; start += maskSteps) {
            uint64_t bits = 0;
            for (int step = 0; step < maskSteps; ++step)
                if (lane[start + step])
                    bits |= uint64_t{1} << step;
            f << ' ' << bits;
        }
    }
    f << "\nMELO";
    for (int step = 0; step < steps; ++step)
        f << ' ' << sequence.melody[step];
    f << "\nEVENTS\n";
    for (int track = 0; track < Pads; ++track) {
        f << "DEVT " << track;
        for (int step = 0; step < steps; ++step)
            writeStepEvent(f, sequence.drumEvents[track][step], extended);
        f << '\n';
    }
    f << "MEVT";
    for (int step = 0; step < steps; ++step)
        writeStepEvent(f, sequence.melodyEvents[step], extended);
    f << "\nAUTOMATION\n";
    for (int track = 0; track < Pads; ++track) {
        const auto& lane = sequence.trackAutomation[track];
        f << "TAUTO " << track;
        for (int step = 0; step < steps; ++step)
            f << ' ' << lane.level[step] << ' ' << lane.pan[step];
        f << '\n';
    }
    f << "FXAUTOMATION " << MaxEffectAutomationLanes << '\n';
    for (int index = 0; index < MaxEffectAutomationLanes; ++index) {
        const auto& lane = sequence.effectAutomation[index];
        f << "FXAUTO " << index << ' ' << lane.pad << ' ' << lane.slot << ' ' << lane.parameter;
        for (int step = 0; step < steps; ++step)
            f << ' ' << lane.values[step];
        f << '\n';
    }
}

bool readSequenceLanes(std::istream& f, SequenceData& sequence, int bars, int version, std::string& error) {
    const int steps = bars * Steps;
    std::string tag;
    if (!(f >> tag) || tag != "DRUM") {
        error = "Pistes de sequence manquantes.";
        return false;
    }
    const int maskSteps = version >= 30 ? Steps : LegacyBars * Steps;
    for (auto& lane : sequence.drum) {
        for (int start = 0; start < steps; start += maskSteps) {
            uint64_t bits = 0;
            if (!(f >> bits) || (version >= 30 && bits >= (uint64_t{1} << Steps))) {
                error = "Piste de batterie invalide.";
                return false;
            }
            for (int step = 0; step < maskSteps; ++step)
                lane.set(start + step, (bits & (uint64_t{1} << step)) != 0);
        }
    }
    if (!(f >> tag) || tag != "MELO") {
        error = "Piste melodique manquante.";
        return false;
    }
    for (int step = 0; step < steps; ++step) {
        int note = -1;
        if (!(f >> note) || note < -1 || note > 127) {
            error = "Note melodique invalide.";
            return false;
        }
        sequence.melody.set(step, note);
    }
    if (version >= 12) {
        if (!(f >> tag) || tag != "EVENTS") {
            error = "Données Events manquantes.";
            return false;
        }
        const auto readEvents = [&](auto& lane) {
            for (int step = 0; step < steps; ++step) {
                StepEvent event;
                if (!readStepEvent(f, event, version >= 27))
                    return false;
                lane.set(step, event);
            }
            return true;
        };
        for (int track = 0; track < Pads; ++track) {
            int index = -1;
            if (!(f >> tag >> index) || tag != "DEVT" || index != track ||
                !readEvents(sequence.drumEvents[track])) {
                error = "Events de piste invalides.";
                return false;
            }
        }
        if (!(f >> tag) || tag != "MEVT" || !readEvents(sequence.melodyEvents)) {
            error = "Events mélodiques invalides.";
            return false;
        }
    }
    const auto readPoint = [&](AutomationPoints& lane, int step) {
        int value = AutomationUnset;
        if (!(f >> value) || value < AutomationUnset || value > AutomationResolution)
            return false;
        lane.set(step, value);
        return true;
    };
    if (version >= 15) {
        if (!(f >> tag) || tag != "AUTOMATION") {
            error = "Automation de piste manquante.";
            return false;
        }
        for (int track = 0; track < Pads; ++track) {
            int index = -1;
            if (!(f >> tag >> index) || tag != "TAUTO" || index != track) {
                error = "Automation de piste invalide.";
                return false;
            }
            auto& lane = sequence.trackAutomation[track];
            for (int step = 0; step < steps; ++step) {
                if (readPoint(lane.level, step) && readPoint(lane.pan, step))
                    continue;
                error = "Point d'automation invalide.";
                return false;
            }
        }
    }
    if (version >= 16) {
        int count = 0;
        if (!(f >> tag >> count) || tag != "FXAUTOMATION" || count != MaxEffectAutomationLanes) {
            error = "Automation d'effets manquante.";
            return false;
        }
        for (int index = 0; index < count; ++index) {
            int parsed = -1;
            auto& lane = sequence.effectAutomation[index];
            if (!(f >> tag >> parsed >> lane.pad >> lane.slot >> lane.parameter) || tag != "FXAUTO" ||
                parsed != index || lane.pad < -1 || lane.pad >= Pads || lane.slot < 0 ||
                lane.slot >= InsertSlots || lane.parameter < 0 || lane.parameter >= InsertParameters) {
                error = "Cible d'automation d'effet invalide.";
                return false;
            }
            for (int step = 0; step < steps; ++step) {
                if (readPoint(lane.values, step))
                    continue;
                error = "Point d'automation d'effet invalide.";
                return false;
            }
        }
    }
    return true;
}
} // namespace

bool Engine::save(const std::string& path, std::string& error) {
    std::ofstream file(std::filesystem::u8path(path));
    if (!file) {
        error = "Impossible d’enregistrer.";
        return false;
    }
    if (!save(file, error))
        return false;
    file.close();
    if (!file) {
        error = "L'écriture du projet n'a pas pu être terminée.";
        return false;
    }
    return true;
}
bool Engine::save(std::ostream& f, std::string& error) {
    auto s = snapshot();
    std::array<std::array<std::array<PadLayerInfo, PadLayers>, Pads>, Programs> layers;
    std::array<std::array<PadEdit, Pads>, Programs> edits;
    std::array<std::array<KeyZone, Pads>, Programs> zones{};
    {
        std::scoped_lock lock(impl->mutex, impl->metadataMutex);
        for (int program = 0; program < Programs; ++program)
            for (int pad = 0; pad < Pads; ++pad) {
                const auto& bank = impl->banks[program][pad];
                edits[program][pad] = bank.edit;
                zones[program][pad] = bank.zone;
                for (int layer = 0; layer < PadLayers; ++layer) {
                    const auto& source = bank.layers[layer];
                    layers[program][pad][layer] = {source.name,          source.path,        source.duration,
                                                   source.velocityStart, source.velocityEnd, source.reverse,
                                                   source.loaded};
                }
            }
    }
    const bool hasHarmony = std::any_of(s.sequences.begin(), s.sequences.end(),
                                        [](const auto& sequence) { return !sequence.harmony.empty(); });
    const int keygroupCount = int(std::count_if(s.programs.begin(), s.programs.end(),
                                                [](const auto& program) { return program.keyZones; }));
    const bool hasChordSettings =
        std::any_of(s.sequences.begin(), s.sequences.end(),
                    [](const auto& sequence) { return !sequence.chords.isDefault(); });
    const bool hasSwing = std::any_of(s.sequences.begin(), s.sequences.end(),
                                      [](const auto& sequence) { return sequence.swing != 50; });
    const bool hasLocalTempo = std::any_of(s.sequences.begin(), s.sequences.end(),
                                           [](const auto& sequence) { return sequence.localTempo > 0; });
    const bool hasClip = std::any_of(s.programs.begin(), s.programs.end(),
                                     [](const auto& program) { return program.type == ProgramType::Clip; });
    const bool hasBarTiming = std::any_of(s.sequences.begin(), s.sequences.end(), [](const auto& sequence) {
        return sequence.signature != 0 || std::any_of(sequence.barTempos.begin(), sequence.barTempos.end(),
                                                      [](double tempo) { return tempo > 0; });
    });
    const bool hasMidi = std::any_of(s.programs.begin(), s.programs.end(),
                                     [](const auto& program) { return program.type == ProgramType::Midi; });
    const bool hasAudio =
        std::any_of(s.programs.begin(), s.programs.end(),
                    [](const auto& program) { return program.type == ProgramType::Audio; }) ||
        std::any_of(s.sequences.begin(), s.sequences.end(),
                    [](const auto& sequence) { return !sequence.audioRegions.empty(); });
    const bool hasQLinks = std::any_of(s.programs.begin(), s.programs.end(), [](const auto& program) {
        return program.customQLinks ||
               std::any_of(program.qLinks.begin(), program.qLinks.end(),
                           [](const auto& target) { return target.parameter != QLinkParameter::None; });
    });
    const bool writeChains = std::any_of(s.returns.begin(), s.returns.end(), [](const auto& send) {
        return send.inserts.front().bypass ||
               std::any_of(send.inserts.begin() + 1, send.inserts.end(),
                           [](const auto& insert) { return insert.effect != InsertEffect::None; });
    });
    std::array<int, Sequences> storedBars{};
    const bool writeMasterFx =
        !s.masterFx.isDefault() ||
        std::any_of(s.performanceMacros.begin(), s.performanceMacros.end(),
                    [](const auto& target) { return target.parameter != QLinkParameter::None; });
    bool longFormat = writeMasterFx;
    for (int index = 0; index < Sequences; ++index) {
        storedBars[index] = s.sequences[index].storedBars();
        longFormat = longFormat || storedBars[index] > LegacyBars;
    }
    if (!longFormat)
        storedBars.fill(LegacyBars);
    const bool hasLoopPoints = std::any_of(s.sequences.begin(), s.sequences.end(),
                                           [](const auto& sequence) { return sequence.loopEnd != 0; });
    const bool writePerformanceSettings =
        longFormat || hasLoopPoints || !s.metronome.isDefault() ||
        std::any_of(edits.begin(), edits.end(), [](const auto& bank) {
            return std::any_of(bank.begin(), bank.end(), voiceEnvelopeSettings);
        });
    const bool writeTrackExtensions =
        writePerformanceSettings || writeChains ||
        std::any_of(s.sequences.begin(), s.sequences.end(), [](const auto& sequence) {
            return sequence.editMelodyTrack >= 0 || !sequence.trackMelodies.empty();
        });
    const bool extended =
        writeTrackExtensions ||
        std::any_of(
            edits.begin(), edits.end(),
            [](const auto& bank) { return std::any_of(bank.begin(), bank.end(), extendedPadSettings); }) ||
        std::any_of(
            s.sequences.begin(), s.sequences.end(),
            [](const auto& sequence) {
                const auto timed = [](const auto& event) {
                    return event.timingOffset != 0;
                };
                const bool routing =
                    std::any_of(sequence.tracks.begin(), sequence.tracks.end(), [](const auto& track) {
                        return track.programOverride >= 0 ||
                               std::any_of(track.sends.begin(), track.sends.end(),
                                           [](double level) { return level != 0.; });
                    });
                const auto laneTimed = [&](const auto& lane) {
                    for (int step = 0; step < lane.size(); ++step)
                        if (timed(lane[step]))
                            return true;
                    return false;
                };
                return routing ||
                       std::any_of(sequence.drumEvents.begin(), sequence.drumEvents.end(), laneTimed) ||
                       laneTimed(sequence.melodyEvents) ||
                       std::any_of(sequence.harmony.begin(), sequence.harmony.end(),
                                   [&](const auto& note) { return timed(note.event); });
            }) ||
        std::any_of(s.returns.begin(), s.returns.end(), [](const auto& send) {
            return send.level != 1. || send.inserts.front().effect != InsertEffect::None;
        });
    const bool writeAudioRegions = hasAudio || hasQLinks || extended;
    const bool writeMidiPrograms = hasMidi || writeAudioRegions;
    const bool writeBarTiming = hasBarTiming || writeMidiPrograms;
    const bool writeClipGrids = hasClip || writeBarTiming;
    const bool writeTempos = hasLocalTempo || writeClipGrids;
    f << std::setprecision(17) << "KICKLAB "
      << (writeMasterFx              ? 31
          : longFormat               ? 30
          : writePerformanceSettings ? 29
          : writeTrackExtensions     ? 28
          : extended                 ? 27
          : hasQLinks                ? 26
          : hasAudio                 ? 25
          : hasMidi                  ? 24
          : hasBarTiming             ? 23
          : hasClip                  ? 22
          : hasLocalTempo            ? 21
          : hasSwing                 ? 20
          : hasChordSettings         ? 19
          : keygroupCount            ? 18
          : hasHarmony               ? 17
                                     : 16)
      << '\n'
      << s.tempo << ' ' << s.volume << ' ' << s.group << ' ' << s.selectedTrack << '\n';
    f << "PROGRAMS " << Programs << '\n';
    for (int program = 0; program < Programs; ++program) {
        const auto& info = s.programs[program];
        f << "PROGRAM " << program << ' ' << info.used << ' ' << int(info.type) << ' '
          << std::quoted(info.name) << ' ' << int(info.emptyPadColor) << ' ' << int(info.padOffColor) << ' '
          << int(info.padOnColor) << '\n';
        for (int p = 0; p < Pads; ++p) {
            const auto& e = edits[program][p];
            f << "PAD " << p << ' ' << int(e.samplePlay) << ' ' << int(e.layerPlay) << ' ' << e.chokeGroup
              << ' ' << e.color;
            writePadSettings(f, e);
            f << ' ' << e.pan << ' ' << e.mute;
            if (extended)
                writeExtendedPadSettings(f, e);
            if (writePerformanceSettings)
                writeVoiceEnvelopeSettings(f, e);
            f << '\n';
            for (int layer = 0; layer < PadLayers; ++layer) {
                const auto& item = layers[program][p][layer];
                f << "LAYER " << layer << ' ' << std::quoted(item.path) << ' ' << item.velocityStart << ' '
                  << item.velocityEnd << ' ' << item.reverse << '\n';
            }
        }
    }
    if (keygroupCount || hasChordSettings || hasSwing || writeTempos) {
        f << "KEYGROUPS " << keygroupCount << '\n';
        for (int program = 0; program < Programs; ++program) {
            if (!s.programs[program].keyZones)
                continue;
            f << "KEYGROUP " << program << '\n';
            for (const auto& zone : zones[program])
                writeKeyZone(f, zone);
        }
    }
    f << "SEQUENCES " << Sequences << ' ' << s.sequence << ' ' << s.viewBar << '\n';
    for (int index = 0; index < Sequences; ++index) {
        const auto& sequence = s.sequences[index];
        f << "SEQ " << index << ' ' << std::quoted(sequence.name) << ' ' << sequence.bars << ' '
          << int(sequence.mode) << ' ' << sequence.sourcePad << ' ' << sequence.rootNote << ' '
          << sequence.program;
        if (longFormat)
            f << ' ' << storedBars[index];
        f << "\nTRACKS " << Pads << '\n';
        for (int track = 0; track < Pads; ++track) {
            const auto& t = sequence.tracks[track];
            f << "TRACK " << track << ' ' << std::quoted(t.name) << ' ' << int(t.program) << ' '
              << t.sourcePad << ' ' << t.level << ' ' << t.pan << ' ' << t.mute << ' ' << t.solo << ' '
              << t.armed << '\n';
        }
        writeSequenceLanes(f, sequence, storedBars[index], longFormat, extended);
    }
    if (hasHarmony || keygroupCount || hasChordSettings || hasSwing || writeTempos) {
        f << "HARMONY\n";
        for (const auto& sequence : s.sequences) {
            f << sequence.harmony.size() << '\n';
            for (const auto& note : sequence.harmony) {
                const auto& event = note.event;
                f << note.step << ' ' << note.note;
                writeStepEvent(f, event, extended);
                f << '\n';
            }
        }
    }
    if (hasChordSettings || hasSwing || writeTempos) {
        f << "PADCHORDS " << Sequences << '\n';
        for (const auto& sequence : s.sequences) {
            const auto& settings = sequence.chords;
            f << int(settings.bank) << ' ' << settings.tonic << ' ' << settings.minor << ' '
              << settings.sevenths << '\n';
        }
    }
    if (hasSwing || writeTempos) {
        f << "SWING " << Sequences;
        for (const auto& sequence : s.sequences)
            f << ' ' << sequence.swing;
        f << '\n';
    }
    if (writeTempos) {
        f << "TEMPOS " << Sequences;
        for (const auto& sequence : s.sequences)
            f << ' ' << sequence.localTempo;
        f << '\n';
    }
    if (writeClipGrids) {
        f << "CLIPGRIDS " << Programs;
        for (const auto& program : s.programs)
            f << ' ' << program.clipLaunchDivision;
        f << '\n';
    }
    if (writeBarTiming) {
        f << "BAR_TIMING " << Sequences << '\n';
        for (int index = 0; index < Sequences; ++index) {
            const auto& sequence = s.sequences[index];
            f << sequence.signature;
            for (int bar = 0; bar < storedBars[index]; ++bar)
                f << ' ' << sequence.barTempos[bar];
            f << '\n';
        }
    }
    if (writeMidiPrograms) {
        f << "MIDI_PROGRAMS " << Programs << '\n';
        for (const auto& program : s.programs)
            f << program.midiChannel << ' ' << program.midiFirstNote << '\n';
    }
    if (writeAudioRegions) {
        f << "AUDIO_REGIONS " << Sequences << '\n';
        for (const auto& sequence : s.sequences) {
            f << sequence.audioRegions.size() << '\n';
            for (const auto& region : sequence.audioRegions)
                f << region.pad << ' ' << region.step << ' ' << region.length << ' ' << region.offset << ' '
                  << region.level << '\n';
        }
    }
    if (hasQLinks || extended) {
        f << "QLINKS " << Programs << '\n';
        for (const auto& program : s.programs) {
            f << program.customQLinks;
            for (const auto& target : program.qLinks)
                f << ' ' << int(target.parameter) << ' ' << target.pad << ' ' << target.slot << ' '
                  << target.control << ' ' << int(target.effect);
            f << '\n';
        }
    }
    if (extended) {
        f << "RETURNS " << SendBuses << '\n';
        for (const auto& send : s.returns) {
            f << send.level;
            for (int slot = 0; slot < (writeTrackExtensions ? InsertSlots : 1); ++slot) {
                const auto& insert = send.inserts[slot];
                const int count = insertParameterCount(insert.effect);
                f << ' ' << int(insert.effect);
                if (writeTrackExtensions)
                    f << ' ' << insert.bypass;
                f << ' ' << count;
                for (int i = 0; i < count; ++i)
                    f << ' ' << insert.parameters[i];
            }
            f << '\n';
        }
        f << "TRACK_ROUTING " << Sequences << '\n';
        for (const auto& sequence : s.sequences)
            for (const auto& track : sequence.tracks) {
                f << track.programOverride;
                for (double send : track.sends)
                    f << ' ' << send;
                f << '\n';
            }
    }
    if (writeTrackExtensions) {
        f << "MELODY_TRACKS " << Sequences << '\n';
        for (int index = 0; index < Sequences; ++index) {
            const auto& sequence = s.sequences[index];
            f << sequence.editMelodyTrack << ' ' << sequence.trackMelodies.size() << '\n';
            for (const auto& lane : sequence.trackMelodies) {
                f << lane.track << ' ' << lane.notes.harmony.size() << '\n';
                for (int step = 0; step < storedBars[index] * Steps; ++step) {
                    f << lane.notes.melody[step];
                    writeStepEvent(f, lane.notes.melodyEvents[step], true);
                    f << '\n';
                }
                for (const auto& note : lane.notes.harmony) {
                    f << note.step << ' ' << note.note;
                    writeStepEvent(f, note.event, true);
                    f << '\n';
                }
            }
        }
    }
    if (writePerformanceSettings) {
        f << "METRONOME " << int(s.metronome.mode) << ' ' << s.metronome.division << ' '
          << s.metronome.countInBars << ' ' << s.metronome.level << '\n';
        f << "LOOP_POINTS " << Sequences << '\n';
        for (const auto& sequence : s.sequences)
            f << sequence.loopFirst << ' ' << sequence.loopEnd << '\n';
    }
    if (writeMasterFx) {
        f << "MASTER_FX";
        for (bool enabled : s.masterFx.enabled)
            f << ' ' << enabled;
        for (double value : s.masterFx.values)
            f << ' ' << value;
        f << "\nPERFORMANCE_MACROS\n";
        for (const auto& target : s.performanceMacros)
            f << int(target.parameter) << ' ' << target.pad << ' ' << target.slot << ' ' << target.control
              << ' ' << int(target.effect) << '\n';
        f << "PERFORMANCE_SCENES " << s.sceneBlend << '\n';
        for (const auto& scene : s.performanceScenes) {
            for (double value : scene.values)
                f << value << ' ';
            f << '\n';
        }
    }
    const bool hasMacroMotion =
        std::any_of(s.macroMotion.begin(), s.macroMotion.end(), [](const auto& motion) {
            return motion.value >= 0. || motion.wave != MacroWave::Off || motion.rate != 1. ||
                   motion.depth != 0. || motion.curve != 0.;
        });
    if (hasMacroMotion) {
        f << "MACRO_MOTION\n";
        for (const auto& motion : s.macroMotion)
            f << motion.value << ' ' << motion.rate << ' ' << motion.depth << ' ' << motion.curve << ' '
              << int(motion.wave) << '\n';
        int lanes = 0;
        for (const auto& sequence : s.sequences)
            for (const auto& points : sequence.macroAutomation)
                if (points.count())
                    ++lanes;
        f << lanes << '\n';
        for (int sequence = 0; sequence < Sequences; ++sequence)
            for (int macro = 0; macro < CustomQLinks; ++macro) {
                const auto& points = s.sequences[sequence].macroAutomation[macro];
                if (!points.count())
                    continue;
                f << sequence << ' ' << macro << ' ' << points.count();
                for (int step = 0; step < points.extent(); ++step)
                    if (points[step] != AutomationUnset)
                        f << ' ' << step << ' ' << points[step];
                f << '\n';
            }
    }
    if (s.blockSlide.enabled || s.blockSlide.blocks != std::array<int, 2>{0, 1} ||
        s.blockSlide.position != 0.)
        f << "BLOCK_SLIDE " << s.blockSlide.enabled << ' ' << s.blockSlide.blocks[0] << ' '
          << s.blockSlide.blocks[1] << ' ' << s.blockSlide.position << '\n';
    f << "SONG " << s.songLength << '\n';
    for (int index = 0; index < s.songLength; ++index)
        f << "STEP " << s.song[index].sequence << ' ' << s.song[index].repeats << '\n';
    if (!f) {
        error = "Erreur d'ecriture.";
        return false;
    }
    return true;
}
bool Engine::saveKit(const std::string& path, const std::string& sampleRoot, std::string& error,
                     int sequence) {
    std::array<std::array<PadLayerInfo, PadLayers>, Pads> layers;
    std::array<PadEdit, Pads> edits;
    int program = 0;
    ProgramInfo programInfo;
    std::array<KeyZone, Pads> zones{};
    {
        std::scoped_lock lock(impl->mutex, impl->metadataMutex);
        program = sequence < 0 ? impl->state.program
                               : impl->state.sequences[std::clamp(sequence, 0, Sequences - 1)].program;
        programInfo = impl->state.programs[program];
        for (int pad = 0; pad < Pads; ++pad) {
            const auto& bank = impl->banks[program][pad];
            edits[pad] = bank.edit;
            zones[pad] = bank.zone;
            for (int layer = 0; layer < PadLayers; ++layer) {
                const auto& source = bank.layers[layer];
                layers[pad][layer] = {source.name,          source.path,        source.duration,
                                      source.velocityStart, source.velocityEnd, source.reverse,
                                      source.loaded};
            }
        }
    }
    if (programInfo.type == ProgramType::Midi) {
        error = "Enregistre le projet pour conserver le Program MIDI.";
        return false;
    }
    const auto root = std::filesystem::absolute(std::filesystem::u8path(sampleRoot)).lexically_normal();
    std::ofstream file(std::filesystem::u8path(path), std::ios::trunc);
    if (!file) {
        error = "Impossible d'enregistrer le kit.";
        return false;
    }
    const bool clip = programInfo.type == ProgramType::Clip;
    const bool envelopes = std::any_of(edits.begin(), edits.end(), voiceEnvelopeSettings);
    const bool extended = envelopes || std::any_of(edits.begin(), edits.end(), extendedPadSettings);
    file << std::setprecision(17) << "KICKKIT "
         << (envelopes              ? 8
             : extended             ? 7
             : clip                 ? 6
             : programInfo.keyZones ? 5
                                    : 4)
         << '\n';
    if (extended)
        file << "TYPE " << int(programInfo.type) << ' ' << programInfo.keyZones << '\n';
    file << "COLOURS " << int(programInfo.emptyPadColor) << ' ' << int(programInfo.padOffColor) << ' '
         << int(programInfo.padOnColor) << '\n';
    if (programInfo.keyZones) {
        file << "KEYGROUP\n";
        for (const auto& zone : zones)
            writeKeyZone(file, zone);
    }
    if (clip)
        file << "CLIPGRID " << programInfo.clipLaunchDivision << '\n';
    for (int pad = 0; pad < Pads; ++pad) {
        const auto& edit = edits[pad];
        file << "PAD " << pad << ' ' << int(edit.samplePlay) << ' ' << int(edit.layerPlay) << ' '
             << edit.chokeGroup << ' ' << edit.color;
        writePadSettings(file, edit);
        file << ' ' << edit.pan << ' ' << edit.mute;
        if (extended)
            writeExtendedPadSettings(file, edit);
        if (envelopes)
            writeVoiceEnvelopeSettings(file, edit);
        file << '\n';
        for (int layer = 0; layer < PadLayers; ++layer) {
            char location = 'E';
            std::string stored;
            const auto& source = layers[pad][layer];
            if (!source.path.empty()) {
                const auto absolute =
                    std::filesystem::absolute(std::filesystem::u8path(source.path)).lexically_normal();
                const auto relative = absolute.lexically_relative(root);
                if (safeRelativePath(relative)) {
                    location = 'R';
                    stored = relative.generic_u8string();
                } else {
                    location = 'A';
                    stored = absolute.u8string();
                }
            }
            file << "LAYER " << layer << ' ' << location << ' ' << std::quoted(stored) << ' '
                 << source.velocityStart << ' ' << source.velocityEnd << ' ' << source.reverse << '\n';
        }
    }
    if (!file) {
        error = "Erreur d'ecriture du kit.";
        return false;
    }
    return true;
}
namespace {
struct KitManifest {
    std::array<std::array<std::string, PadLayers>, Pads> paths{};
    std::array<PadEdit, Pads> edits{};
    std::array<std::array<int, PadLayers>, Pads> velocityStart{}, velocityEnd{};
    std::array<std::array<bool, PadLayers>, Pads> reverse{};
    std::array<KeyZone, Pads> zones{};
    EmptyPadColorMode emptyMode = EmptyPadColorMode::Off;
    PadOffColorMode offMode = PadOffColorMode::Dim;
    PadOnColorMode onMode = PadOnColorMode::Velocity;
    int version = 0, kitType = int(ProgramType::Drum), clipDivision = 4;
    bool keyZones = false;
};
bool readKitManifest(const std::string& path, const std::string& sampleRoot, KitManifest& manifest,
                     std::string& error) {
    auto& [paths, edits, velocityStart, velocityEnd, reverse, zones, emptyMode, offMode, onMode, version,
           kitType, clipDivision, keyZones] = manifest;
    std::ifstream file(std::filesystem::u8path(path), std::ios::ate);
    if (!file || file.tellg() > 512 * 1024) {
        error = "Kit introuvable ou trop volumineux.";
        return false;
    }
    file.seekg(0);
    std::string tag;
    if (!(file >> tag >> version) || tag != "KICKKIT" || (version < 1 || version > 8)) {
        error = "Fichier KICKKIT invalide.";
        return false;
    }
    kitType = version == 6   ? int(ProgramType::Clip)
              : version == 5 ? int(ProgramType::Keygroup)
                             : int(ProgramType::Drum);
    keyZones = version == 5;
    if (version >= 7 && (!(file >> tag >> kitType >> keyZones) || tag != "TYPE" || kitType < 0 ||
                         kitType > int(ProgramType::Audio) || kitType == int(ProgramType::Midi) ||
                         (keyZones && kitType != int(ProgramType::Keygroup)))) {
        error = "Type de KICKKIT invalide.";
        return false;
    }
    const auto root = std::filesystem::absolute(std::filesystem::u8path(sampleRoot)).lexically_normal();
    if (version >= 4) {
        int empty = 0, off = 0, on = 0;
        if (!(file >> tag >> empty >> off >> on) || tag != "COLOURS" || empty < 0 || empty > 1 || off < 0 ||
            off > 1 || on < 0 || on > 2) {
            error = "Modes de couleur KICKKIT invalides.";
            return false;
        }
        emptyMode = EmptyPadColorMode(empty);
        offMode = PadOffColorMode(off);
        onMode = PadOnColorMode(on);
    }
    if (keyZones) {
        if (!(file >> tag) || tag != "KEYGROUP") {
            error = "Zones KICKKIT manquantes.";
            return false;
        }
        for (auto& zone : zones)
            if (!readKeyZone(file, zone)) {
                error = "Zone KICKKIT invalide.";
                return false;
            }
    }
    if (kitType == int(ProgramType::Clip) &&
        (!(file >> tag >> clipDivision) || tag != "CLIPGRID" || !validClipDivision(clipDivision))) {
        error = "Quantification de Clip invalide.";
        return false;
    }
    for (auto& row : velocityStart)
        row.fill(1);
    for (auto& row : velocityEnd)
        row.fill(127);
    SampleLibrary library(root);
    library.readMoves();
    for (int expected = 0; expected < Pads; ++expected) {
        int pad = -1;
        if (!(file >> tag >> pad) || tag != "PAD" || pad != expected) {
            error = "Liste de pads KICKKIT invalide.";
            return false;
        }
        if (version == 1) {
            char location = 0;
            std::string stored;
            if (!(file >> location >> std::quoted(stored)) ||
                (location != 'E' && location != 'R' && location != 'A')) {
                error = "Chemin KICKKIT invalide.";
                return false;
            }
            if (location == 'R') {
                const auto relative = std::filesystem::u8path(stored);
                if (!safeRelativePath(relative)) {
                    error = "Chemin relatif KICKKIT invalide.";
                    return false;
                }
                paths[pad][0] = (root / relative).lexically_normal().u8string();
            } else if (location == 'A') {
                const auto absolute = std::filesystem::u8path(stored);
                if (!absolute.is_absolute()) {
                    error = "Chemin absolu KICKKIT invalide.";
                    return false;
                }
                paths[pad][0] = absolute.lexically_normal().u8string();
            } else if (!stored.empty()) {
                error = "Pad vide KICKKIT invalide.";
                return false;
            }
            if (!readPadSettings(file, edits[pad], error)) {
                error = "Pad " + std::to_string(pad + 1) + " : " + error;
                return false;
            }
        } else {
            int samplePlay = 0, layerPlay = 0;
            if (!(file >> samplePlay >> layerPlay >> edits[pad].chokeGroup >> edits[pad].color) ||
                samplePlay < 0 || samplePlay > 2 || layerPlay < 0 || layerPlay > 2 ||
                edits[pad].chokeGroup < -1 || edits[pad].chokeGroup > 15 || edits[pad].color < 0 ||
                edits[pad].color >= PadColors) {
                error = "Comportement de pad invalide.";
                return false;
            }
            edits[pad].samplePlay = SamplePlayType(samplePlay);
            edits[pad].layerPlay = LayerPlayType(layerPlay);
            if (!readPadSettings(file, edits[pad], error)) {
                error = "Pad " + std::to_string(pad + 1) + " : " + error;
                return false;
            }
            if (version >= 3 &&
                (!(file >> edits[pad].pan >> edits[pad].mute) || !std::isfinite(edits[pad].pan) ||
                 edits[pad].pan < -1 || edits[pad].pan > 1)) {
                error = "Mixage de pad KICKKIT invalide.";
                return false;
            }
            if (version >= 7 && !readExtendedPadSettings(file, edits[pad])) {
                error = "Warp ou modulation de kit invalide.";
                return false;
            }
            if (version >= 8 && !readVoiceEnvelopeSettings(file, edits[pad])) {
                error = "Enveloppe de kit invalide.";
                return false;
            }
            for (int expectedLayer = 0; expectedLayer < PadLayers; ++expectedLayer) {
                int layer = -1, start = 1, end = 127;
                bool backwards = false;
                char location = 0;
                std::string stored;
                if (!(file >> tag >> layer >> location >> std::quoted(stored) >> start >> end >> backwards) ||
                    tag != "LAYER" || layer != expectedLayer ||
                    (location != 'E' && location != 'R' && location != 'A') || start < 1 || end > 127 ||
                    start > end) {
                    error = "Couche KICKKIT invalide.";
                    return false;
                }
                velocityStart[pad][layer] = start;
                velocityEnd[pad][layer] = end;
                reverse[pad][layer] = backwards;
                if (location == 'R') {
                    const auto relative = std::filesystem::u8path(stored);
                    if (!safeRelativePath(relative)) {
                        error = "Chemin relatif KICKKIT invalide.";
                        return false;
                    }
                    paths[pad][layer] = (root / relative).lexically_normal().u8string();
                } else if (location == 'A') {
                    const auto absolute = std::filesystem::u8path(stored);
                    if (!absolute.is_absolute()) {
                        error = "Chemin absolu KICKKIT invalide.";
                        return false;
                    }
                    paths[pad][layer] = absolute.lexically_normal().u8string();
                } else if (!stored.empty()) {
                    error = "Couche vide KICKKIT invalide.";
                    return false;
                }
            }
        }
    }
    for (auto& pad : paths)
        for (auto& file : pad)
            file = library.resolve(file);
    return true;
}
} // namespace

std::vector<std::string> Engine::kitSamples(const std::string& path, const std::string& sampleRoot,
                                            std::string& error) {
    KitManifest manifest;
    if (!readKitManifest(path, sampleRoot, manifest, error))
        return {};
    std::vector<std::string> samples;
    for (const auto& pad : manifest.paths)
        for (const auto& sample : pad)
            if (!sample.empty())
                samples.push_back(sample);
    return samples;
}
bool Engine::openKit(const std::string& path, const std::string& sampleRoot, std::string& error,
                     int sequence) {
    KitManifest manifest;
    if (!readKitManifest(path, sampleRoot, manifest, error))
        return false;
    auto& [paths, edits, velocityStart, velocityEnd, reverse, zones, emptyMode, offMode, onMode, version,
           kitType, clipDivision, keyZones] = manifest;
    std::array<Impl::BankPad, Pads> parsed;
    for (int pad = 0; pad < Pads; ++pad) {
        auto& destination = parsed[pad];
        destination.edit = edits[pad];
        destination.zone = zones[pad];
        for (int layer = 0; layer < PadLayers; ++layer) {
            auto& item = destination.layers[layer];
            item.path = paths[pad][layer];
            item.velocityStart = velocityStart[pad][layer];
            item.velocityEnd = velocityEnd[pad][layer];
            item.reverse = reverse[pad][layer];
            if (item.path.empty())
                continue;
            try {
                item.file = decode(item.path);
                item.loaded = true;
                item.name = std::filesystem::u8path(item.path).stem().u8string();
                item.duration = double(item.file->getNumSamplesPerChannel()) / Rate;
                item.waveform.assign(320, 0.f);
                const auto& audio = item.file->samples[0];
                for (size_t sample = 0; sample < audio.size(); ++sample) {
                    const size_t point = std::min<size_t>(319, sample * 320 / audio.size());
                    item.waveform[point] = std::max(item.waveform[point], std::abs(audio[sample]));
                }
            } catch (const std::exception& exception) {
                error = "Kit non charge, pad " + std::to_string(pad + 1) + ", couche " +
                        std::to_string(layer + 1) + " : " + exception.what();
                return false;
            }
        }
    }
    for (auto& pad : parsed)
        pad.effects = std::make_unique<PadEffects>(pad.edit);
    {
        std::scoped_lock lock(impl->mutex, impl->metadataMutex, impl->audioMutex);
        const int program = sequence < 0
                                ? impl->state.program
                                : impl->state.sequences[std::clamp(sequence, 0, Sequences - 1)].program;
        auto& info = impl->state.programs[program];
        if (info.type == ProgramType::Midi) {
            if (program == impl->state.program)
                impl->stopMidiVoices();
            info.type = ProgramType::Drum;
        }
        if (version >= 5) {
            info.type = ProgramType(kitType);
            info.clipLaunchDivision = clipDivision;
        } else if (info.keyZones)
            info.type = ProgramType::Drum;
        info.keyZones = keyZones;
        info.emptyPadColor = emptyMode;
        info.padOffColor = offMode;
        info.padOnColor = onMode;
        for (int pad = 0; pad < Pads; ++pad)
            impl->installEditedPad(program, pad, parsed[pad]);
    }
    return true;
}
bool Engine::exportCurrentPatternWav(const std::string& path, std::string& error) {
    return exportWav(path, error, false);
}
bool Engine::exportSongWav(const std::string& path, std::string& error) {
    return exportWav(path, error, true);
}
bool Engine::exportWav(const std::string& path, std::string& error, bool song) {
    const auto before = snapshot();
    const auto sequenceFrames = [&](int sequence) {
        double frames = 0;
        const auto& pattern = before.sequences[sequence];
        for (int bar = pattern.firstPlaybackBar(song); bar < pattern.endPlaybackBar(song); ++bar)
            frames += before.barFrames(sequence, bar);
        return frames;
    };
    double length = sequenceFrames(before.sequence);
    if (song) {
        if (!before.songLength) {
            error = "Ajoute une séquence dans Song avant d'exporter.";
            return false;
        }
        length = 0;
        for (int i = 0; i < before.songLength; ++i) {
            const auto& step = before.song[i];
            length += sequenceFrames(step.sequence) * step.repeats;
        }
    }
    const auto frameCount = std::llround(length);
    if (frameCount > (std::numeric_limits<uint32_t>::max() - 36) / 6) {
        error = "L'arrangement dépasse la taille maximale d'un WAV RIFF.";
        return false;
    }
    const auto frames = uint32_t(frameCount);
    const uint32_t dataBytes = frames * 6;
    std::ofstream file(std::filesystem::u8path(path), std::ios::binary | std::ios::trunc);
    if (!file) {
        error = "Impossible de creer le fichier WAV.";
        return false;
    }
    auto write16 = [&](uint32_t value) {
        const char data[2] = {char(value & 255), char((value >> 8) & 255)};
        file.write(data, 2);
    };
    auto write32 = [&](uint32_t value) {
        const char data[4] = {char(value & 255), char((value >> 8) & 255), char((value >> 16) & 255),
                              char((value >> 24) & 255)};
        file.write(data, 4);
    };
    file.write("RIFF", 4);
    write32(36 + dataBytes);
    file.write("WAVEfmt ", 8);
    write32(16);
    write16(1);
    write16(2);
    write32(Rate);
    write32(Rate * 6);
    write16(6);
    write16(24);
    file.write("data", 4);
    write32(dataBytes);

    stop();
    {
        std::lock_guard<std::mutex> lock(impl->mutex);
        impl->offlineRender = true;
        impl->masterFx = {};
        impl->currentVolume = float(impl->state.volume);
        impl->limiterGain = 1.f;
    }
    if (song)
        playSong();
    else
        setPlaying(true);
    std::array<float, Block * 2> rendered{};
    uint32_t written = 0;
    while (written < frames && file) {
        render(rendered.data());
        const int count = int(std::min<uint32_t>(Block, frames - written));
        for (int frame = 0; frame < count; ++frame)
            for (int channel = 0; channel < 2; ++channel) {
                const double sample = std::clamp(double(rendered[frame * 2 + channel]), -1., 1.);
                const int32_t value = int32_t(std::llround(sample * 8388607.));
                const uint32_t word = static_cast<uint32_t>(value);
                const char data[3] = {char(word & 255), char((word >> 8) & 255), char((word >> 16) & 255)};
                file.write(data, 3);
            }
        written += count;
    }
    // Export uses the real engine offline. Restore the musician's transport
    // intent afterwards instead of leaving a running session silently stopped.
    stop();
    {
        std::lock_guard<std::mutex> lock(impl->mutex);
        impl->offlineRender = false;
    }
    if (song)
        selectSequence(before.sequence);
    setViewBar(before.viewBar);
    setRepeatDivision(before.repeatDivision);
    if (before.noteRepeat)
        setNoteRepeat(true, before.arpeggiator);
    if (before.songPlaying)
        playSong();
    else if (before.playing)
        setPlaying(true);
    file.flush();
    const bool success = bool(file) && written == frames;
    file.close();
    if (!success) {
        std::error_code ignored;
        std::filesystem::remove(std::filesystem::u8path(path), ignored);
        error = "Erreur pendant l'export WAV.";
        return false;
    }
    return true;
}
bool Engine::open(const std::string& path, std::string& error, const std::string& sampleRoot) {
    std::ifstream file(std::filesystem::u8path(path), std::ios::binary);
    return open(file, error, sampleRoot);
}
bool Engine::open(std::istream& f, std::string& error, const std::string& sampleRoot) {
    constexpr std::streamoff legacySizeLimit = 4 * 1024 * 1024;
    // A project may contain sixteen fully populated 100-bar patterns,
    // each with up to seventeen polyphonic lanes and 64 automation lanes.
    constexpr std::streamoff longSizeLimit = 192 * 1024 * 1024;
    f.seekg(0, std::ios::end);
    const std::streamoff size = f.tellg();
    if (size < 0 || size > longSizeLimit) {
        error = "Projet introuvable ou trop volumineux.";
        return false;
    }
    f.seekg(0);
    auto project = std::make_unique<ProjectFile>();
    auto& s = project->state;
    auto& bankPaths = project->paths;
    auto& bankEdits = project->edits;
    auto& zones = project->zones;
    auto& velocityStart = project->velocityStart;
    auto& velocityEnd = project->velocityEnd;
    auto& reverse = project->reverse;
    std::string tag;
    int version = 0;
    if (!(f >> tag >> version >> s.tempo >> s.volume) || tag != "KICKLAB" || (version < 1 || version > 31) ||
        !std::isfinite(s.tempo) || !std::isfinite(s.volume) || s.tempo < 40 || s.tempo > 240 ||
        s.volume < 0 || s.volume > 1) {
        error = "Projet KICKLAB invalide.";
        return false;
    }
    if (version < 30 && size > legacySizeLimit) {
        error = "Ancien projet trop volumineux.";
        return false;
    }
    if (version >= 10) {
        const auto maximumProgramType = version >= 25   ? ProgramType::Audio
                                        : version >= 24 ? ProgramType::Midi
                                        : version >= 22 ? ProgramType::Clip
                                                        : ProgramType::Keygroup;
        if (!(f >> s.group >> s.selectedTrack) || s.group < 0 || s.group >= Groups || s.selectedTrack < 0 ||
            s.selectedTrack >= Pads) {
            error = "État actif invalide.";
            return false;
        }
        int programCount = 0;
        if (!(f >> tag >> programCount) || tag != "PROGRAMS" || programCount != Programs) {
            error = "Liste de Programs invalide.";
            return false;
        }
        for (int program = 0; program < Programs; ++program) {
            int parsed = -1, type = 0;
            bool used = false;
            if (!(f >> tag >> parsed >> used >> type >> std::quoted(s.programs[program].name)) ||
                tag != "PROGRAM" || parsed != program || type < 0 || type > int(maximumProgramType) ||
                s.programs[program].name.size() > 64) {
                error = "Program invalide.";
                return false;
            }
            s.programs[program].used = used;
            s.programs[program].type = ProgramType(type);
            if (version >= 14) {
                int empty = 0, off = 0, on = 0;
                if (!(f >> empty >> off >> on) || empty < 0 || empty > 1 || off < 0 || off > 1 || on < 0 ||
                    on > 2) {
                    error = "Modes de couleur de Program invalides.";
                    return false;
                }
                s.programs[program].emptyPadColor = EmptyPadColorMode(empty);
                s.programs[program].padOffColor = PadOffColorMode(off);
                s.programs[program].padOnColor = PadOnColorMode(on);
            }
            for (int p = 0; p < Pads; ++p) {
                int parsedPad = -1;
                if (!(f >> tag >> parsedPad) || tag != "PAD" || parsedPad != p) {
                    error = "Pad de Program invalide.";
                    return false;
                }
                auto& edit = bankEdits[program][p];
                if (version == 10) {
                    if (!(f >> std::quoted(bankPaths[program][p][0]))) {
                        error = "Chemin de pad invalide.";
                        return false;
                    }
                } else {
                    int samplePlay = 0, layerPlay = 0;
                    if (!(f >> samplePlay >> layerPlay >> edit.chokeGroup >> edit.color) || samplePlay < 0 ||
                        samplePlay > 2 || layerPlay < 0 || layerPlay > 2 || edit.chokeGroup < -1 ||
                        edit.chokeGroup > 15 || edit.color < 0 || edit.color >= PadColors) {
                        error = "Comportement de pad invalide.";
                        return false;
                    }
                    edit.samplePlay = SamplePlayType(samplePlay);
                    edit.layerPlay = LayerPlayType(layerPlay);
                }
                if (!readPadSettings(f, edit, error)) {
                    error = "Program " + std::to_string(program + 1) + ", pad " + std::to_string(p + 1) +
                            " : " + error;
                    return false;
                }
                if (version >= 13 && (!(f >> edit.pan >> edit.mute) || !std::isfinite(edit.pan) ||
                                      edit.pan < -1 || edit.pan > 1)) {
                    error = "Mixage de pad de Program invalide.";
                    return false;
                }
                if (version >= 27 && !readExtendedPadSettings(f, edit)) {
                    error = "Warp ou modulation de pad invalide.";
                    return false;
                }
                if (version >= 29 && !readVoiceEnvelopeSettings(f, edit)) {
                    error = "Enveloppe de pad invalide.";
                    return false;
                }
                if (version >= 11)
                    for (int expectedLayer = 0; expectedLayer < PadLayers; ++expectedLayer) {
                        int layer = -1, start = 1, end = 127;
                        bool backwards = false;
                        std::string layerPath;
                        if (!(f >> tag >> layer >> std::quoted(layerPath) >> start >> end >> backwards) ||
                            tag != "LAYER" || layer != expectedLayer || start < 1 || end > 127 ||
                            start > end) {
                            error = "Couche de Program invalide.";
                            return false;
                        }
                        bankPaths[program][p][layer] = std::move(layerPath);
                        velocityStart[program][p][layer] = start;
                        velocityEnd[program][p][layer] = end;
                        reverse[program][p][layer] = backwards;
                    }
            }
        }
    } else if (version >= 6) {
        if (!(f >> s.group) || s.group < 0 || s.group >= Groups) {
            error = "Groupe actif invalide.";
            return false;
        }
        if (version >= 7 && (!(f >> s.selectedTrack) || s.selectedTrack < 0 || s.selectedTrack >= Pads)) {
            error = "Piste sélectionnée invalide.";
            return false;
        }
        for (int group = 0; group < Groups; ++group) {
            int parsedGroup = -1;
            if (!(f >> tag >> parsedGroup) || tag != "GROUP" || parsedGroup != group) {
                error = "Banque de pads invalide.";
                return false;
            }
            for (int p = 0; p < Pads; ++p) {
                int parsedPad = -1;
                if (!(f >> tag >> parsedPad >> std::quoted(bankPaths[group][p][0])) || tag != "PAD" ||
                    parsedPad != p) {
                    error = "Pad de banque invalide.";
                    return false;
                }
                auto& e = bankEdits[group][p];
                if (!(f >> e.start >> e.end >> e.gain >> e.semitones >> e.fadeMs >> e.attack >> e.decay >>
                      e.sustain >> e.release)) {
                    error = "Reglages du pad invalides.";
                    return false;
                }
                if (version >= 9) {
                    if (!(f >> e.loopSync >> e.sourceBpm)) {
                        error = "Synchronisation du pad invalide.";
                        return false;
                    }
                }
                if (!(f >> e.insertsBypass)) {
                    error = "Reglages du pad invalides.";
                    return false;
                }
                for (auto& insert : e.inserts) {
                    int effect = 0, count = 0;
                    bool bypass = false;
                    if (!(f >> effect >> bypass >> count) || effect < int(InsertEffect::None) ||
                        effect >= int(InsertEffect::Count) || count < 0 || count > InsertParameters ||
                        count != insertParameterCount(InsertEffect(effect))) {
                        error = "Insert invalide.";
                        return false;
                    }
                    InsertState parsed;
                    parsed.effect = InsertEffect(effect);
                    parsed.bypass = bypass;
                    for (int parameter = 0; parameter < count; ++parameter) {
                        if (!(f >> parsed.parameters[parameter]) ||
                            !std::isfinite(parsed.parameters[parameter]) ||
                            parsed.parameters[parameter] < 0 || parsed.parameters[parameter] > 1) {
                            error = "Parametre d'insert invalide.";
                            return false;
                        }
                    }
                    insert = parsed;
                }
                const double values[] = {e.start,  e.end,   e.gain,    e.semitones, e.fadeMs,
                                         e.attack, e.decay, e.sustain, e.release,   e.sourceBpm};
                for (double value : values)
                    if (!std::isfinite(value)) {
                        error = "Reglages non finis.";
                        return false;
                    }
                if (e.start < 0 || e.end > 1 || e.end - e.start < .000999 || e.gain < 0 || e.gain > 2 ||
                    e.semitones < -24 || e.semitones > 24 || e.fadeMs < 0 || e.fadeMs > 20 || e.attack < 0 ||
                    e.attack > 1 || e.decay < 0 || e.decay > 1 || e.sustain < 0 || e.sustain > 1 ||
                    e.release < 0 || e.release > 1 || e.sourceBpm < 40 || e.sourceBpm > 240) {
                    error = "Reglages hors limites.";
                    return false;
                }
            }
        }
    } else
        for (int p = 0; p < Pads; ++p) {
            unsigned bits;
            if (!(f >> bits >> std::quoted(s.paths[p])) || bits > 65535) {
                error = "Pattern invalide.";
                return false;
            }
            for (int k = 0; k < Steps; ++k)
                s.pattern[p][k] = (bits & (1u << k)) != 0;
            auto& e = s.edits[p];
            if (version == 2) {
                double filterOpen = 1, drive = 0;
                bool bypass = false;
                if (!(f >> e.start >> e.end >> e.gain >> e.semitones >> e.fadeMs >> filterOpen >> drive >>
                      bypass) ||
                    !std::isfinite(filterOpen) || !std::isfinite(drive) || filterOpen < 0 || filterOpen > 1 ||
                    drive < 0 || drive > 1) {
                    error = "Reglages du pad invalides.";
                    return false;
                }
                e.insertsBypass = bypass;
                e.inserts[0].parameters[0] = filterOpen;
                e.inserts[0].bypass = filterOpen >= .9999;
                e.inserts[1].parameters[0] = drive;
                e.inserts[1].bypass = drive <= .0001;
            }
            if (version >= 3) {
                if (!(f >> e.start >> e.end >> e.gain >> e.semitones >> e.fadeMs)) {
                    error = "Reglages du pad invalides.";
                    return false;
                }
                if (version >= 4 && !(f >> e.attack >> e.decay >> e.sustain >> e.release)) {
                    error = "Enveloppe du pad invalide.";
                    return false;
                }
                if (!(f >> e.insertsBypass)) {
                    error = "Reglages du pad invalides.";
                    return false;
                }
                for (auto& insert : e.inserts) {
                    int effect = 0, count = 0;
                    bool bypass = false;
                    if (!(f >> effect >> bypass >> count) || effect < int(InsertEffect::None) ||
                        effect >= int(InsertEffect::Count) || count < 0 || count > InsertParameters ||
                        count != insertParameterCount(InsertEffect(effect))) {
                        error = "Insert invalide.";
                        return false;
                    }
                    InsertState parsed;
                    parsed.effect = InsertEffect(effect);
                    parsed.bypass = bypass;
                    for (int parameter = 0; parameter < count; ++parameter) {
                        if (!(f >> parsed.parameters[parameter]) ||
                            !std::isfinite(parsed.parameters[parameter]) ||
                            parsed.parameters[parameter] < 0 || parsed.parameters[parameter] > 1) {
                            error = "Parametre d'insert invalide.";
                            return false;
                        }
                    }
                    insert = parsed;
                }
            }
            const double v[] = {e.start,  e.end,   e.gain,    e.semitones, e.fadeMs,
                                e.attack, e.decay, e.sustain, e.release};
            for (double x : v)
                if (!std::isfinite(x)) {
                    error = "Reglages non finis.";
                    return false;
                }
            if (e.start < 0 || e.end > 1 || e.end - e.start < .000999 || e.gain < 0 || e.gain > 2 ||
                e.semitones < -24 || e.semitones > 24 || e.fadeMs < 0 || e.fadeMs > 20 || e.attack < 0 ||
                e.attack > 1 || e.decay < 0 || e.decay > 1 || e.sustain < 0 || e.sustain > 1 ||
                e.release < 0 || e.release > 1) {
                error = "Reglages hors limites.";
                return false;
            }
            bankPaths[0][p][0] = s.paths[p];
            bankEdits[0][p] = s.edits[p];
        }
    if (version >= 18) {
        int count = 0;
        if (!(f >> tag >> count) || tag != "KEYGROUPS" || count < (version == 18 ? 1 : 0) ||
            count > Programs) {
            error = "Liste des Keygroups invalide.";
            return false;
        }
        for (int index = 0; index < count; ++index) {
            int program = -1;
            if (!(f >> tag >> program) || tag != "KEYGROUP" || program < 0 || program >= Programs ||
                !s.programs[program].used || s.programs[program].type != ProgramType::Keygroup ||
                s.programs[program].keyZones) {
                error = "Keygroup invalide.";
                return false;
            }
            for (auto& zone : zones[program])
                if (!readKeyZone(f, zone)) {
                    error = "Zone de Keygroup invalide.";
                    return false;
                }
            s.programs[program].keyZones = true;
        }
    }
    if (version < 5) {
        for (int p = 0; p < Pads; ++p)
            for (int step = 0; step < Steps; ++step)
                s.sequences[0].drum[p].set(step, s.pattern[p][step]);
    } else {
        int count = 0, current = 0, view = 0;
        if (!(f >> tag >> count >> current >> view) || tag != "SEQUENCES" || count != Sequences ||
            current < 0 || current >= Sequences) {
            error = "Liste de sequences invalide.";
            return false;
        }
        s.sequence = current;
        std::array<int, Sequences> storedBars{};
        for (int expected = 0; expected < Sequences; ++expected) {
            int index = 0, bars = 0, mode = 0, source = 0, root = 0,
                program = expected < Groups ? expected : 0;
            auto& sequence = s.sequences[expected];
            bool read =
                bool(f >> tag >> index >> std::quoted(sequence.name) >> bars >> mode >> source >> root);
            if (version >= 10)
                read = read && bool(f >> program);
            int storage = LegacyBars;
            if (version >= 30)
                read = read && bool(f >> storage);
            if (!read || tag != "SEQ" || index != expected || sequence.name.size() > 128 || bars < 1 ||
                bars > storage || storage > MaxBars || mode < 0 || mode > int(PerformanceMode::Minor) ||
                source < 0 || source >= Pads || root < 0 || root > 101 || program < 0 ||
                program >= Programs || !s.programs[program].used) {
                error = "Sequence invalide.";
                return false;
            }
            storedBars[expected] = storage;
            sequence.bars = bars;
            sequence.mode = PerformanceMode(mode);
            sequence.sourcePad = source;
            sequence.rootNote = root;
            sequence.program = program;
            if (version >= 7) {
                int trackCount = 0;
                if (!(f >> tag >> trackCount) || tag != "TRACKS" || trackCount != Pads) {
                    error = "Liste de pistes invalide.";
                    return false;
                }
                for (int expectedTrack = 0; expectedTrack < Pads; ++expectedTrack) {
                    int parsedTrack = -1, program = 0, sourcePad = 0;
                    auto& track = sequence.tracks[expectedTrack];
                    if (!(f >> tag >> parsedTrack >> std::quoted(track.name) >> program >> sourcePad >>
                          track.level >> track.pan >> track.mute >> track.solo >> track.armed) ||
                        tag != "TRACK" || parsedTrack != expectedTrack || track.name.size() > 128 ||
                        program < 0 || program > int(ProgramType::Keygroup) || sourcePad < 0 ||
                        sourcePad >= Pads || !std::isfinite(track.level) || !std::isfinite(track.pan) ||
                        track.level < 0 || track.level > 1 || track.pan < -1 || track.pan > 1) {
                        error = "Piste invalide.";
                        return false;
                    }
                    track.program = ProgramType(program);
                    track.sourcePad = sourcePad;
                }
            }
            if (!readSequenceLanes(f, sequence, storage, version, error))
                return false;
        }
        if (version >= 17) {
            if (!(f >> tag) || tag != "HARMONY") {
                error = "Notes polyphoniques manquantes.";
                return false;
            }
            for (int index = 0; index < Sequences; ++index) {
                auto& sequence = s.sequences[index];
                const int steps = storedBars[index] * Steps;
                int count = 0;
                if (!(f >> count) || count < 0 || count > steps * (MelodyPolyphony - 1)) {
                    error = "Nombre de notes polyphoniques invalide.";
                    return false;
                }
                for (int i = 0; i < count; ++i) {
                    int step = 0, note = 0;
                    StepEvent event;
                    if (!(f >> step >> note) || !readStepEvent(f, event, version >= 27) || step < 0 ||
                        step >= steps || note < 0 || note > 127 || sequence.melody[step] < 0 ||
                        sequence.melodyEvent(step, note) || !sequence.putMelodyNote(step, note, event)) {
                        error = "Note polyphonique invalide.";
                        return false;
                    }
                }
            }
        }
        if (version >= 19) {
            int count = 0;
            if (!(f >> tag >> count) || tag != "PADCHORDS" || count != Sequences) {
                error = "Réglages de Pad Perform manquants.";
                return false;
            }
            for (auto& sequence : s.sequences) {
                int bank = -1;
                auto& settings = sequence.chords;
                if (!(f >> bank >> settings.tonic >> settings.minor >> settings.sevenths) ||
                    bank < int(ChordBank::Free) || bank > int(ChordBank::Progressions) ||
                    settings.tonic < 0 || settings.tonic > 127) {
                    error = "Réglages de Pad Perform invalides.";
                    return false;
                }
                settings.bank = ChordBank(bank);
            }
        }
        if (version >= 20) {
            int count = 0;
            if (!(f >> tag >> count) || tag != "SWING" || count != Sequences) {
                error = "Swing manquant.";
                return false;
            }
            for (auto& sequence : s.sequences)
                if (!(f >> sequence.swing) || sequence.swing < 50 || sequence.swing > 75) {
                    error = "Swing invalide.";
                    return false;
                }
        }
        if (version >= 21) {
            int count = 0;
            if (!(f >> tag >> count) || tag != "TEMPOS" || count != Sequences) {
                error = "Tempos de séquence manquants.";
                return false;
            }
            for (auto& sequence : s.sequences) {
                auto& tempo = sequence.localTempo;
                if (!(f >> tempo) || !std::isfinite(tempo) || (tempo != 0 && (tempo < 40 || tempo > 240))) {
                    error = "Tempo de séquence invalide.";
                    return false;
                }
            }
        }
        if (version >= 22) {
            int count = 0;
            if (!(f >> tag >> count) || tag != "CLIPGRIDS" || count != Programs) {
                error = "Quantification des Clips manquante.";
                return false;
            }
            for (auto& program : s.programs)
                if (!(f >> program.clipLaunchDivision) || !validClipDivision(program.clipLaunchDivision)) {
                    error = "Quantification de Clip invalide.";
                    return false;
                }
        }
        if (version >= 23) {
            int count = 0;
            if (!(f >> tag >> count) || tag != "BAR_TIMING" || count != Sequences) {
                error = "Réglages de mesure manquants.";
                return false;
            }
            for (int index = 0; index < Sequences; ++index) {
                auto& sequence = s.sequences[index];
                if (!(f >> sequence.signature) || sequence.signature < 0 ||
                    sequence.signature >= int(TimeSignatures.size())) {
                    error = "Signature rythmique invalide.";
                    return false;
                }
                for (int bar = 0; bar < storedBars[index]; ++bar) {
                    auto& tempo = sequence.barTempos[bar];
                    if (!(f >> tempo) || !std::isfinite(tempo) ||
                        (tempo != 0 && (tempo < 40 || tempo > 240))) {
                        error = "Tempo de mesure invalide.";
                        return false;
                    }
                }
            }
        }
        if (version >= 24) {
            int count = 0;
            if (!(f >> tag >> count) || tag != "MIDI_PROGRAMS" || count != Programs) {
                error = "Réglages de Programs MIDI manquants.";
                return false;
            }
            for (auto& program : s.programs)
                if (!(f >> program.midiChannel >> program.midiFirstNote) || program.midiChannel < 1 ||
                    program.midiChannel > 16 || program.midiFirstNote < 0 ||
                    program.midiFirstNote > 128 - Pads) {
                    error = "Réglages de Program MIDI invalides.";
                    return false;
                }
        }
        if (version >= 25) {
            int count = 0;
            if (!(f >> tag >> count) || tag != "AUDIO_REGIONS" || count != Sequences) {
                error = "Régions audio manquantes.";
                return false;
            }
            for (auto& sequence : s.sequences) {
                int regions = 0;
                if (!(f >> regions) || regions < 0 || regions > MaxAudioRegions) {
                    error = "Nombre de régions audio invalide.";
                    return false;
                }
                sequence.audioRegions.resize(regions);
                for (auto& region : sequence.audioRegions) {
                    if (!(f >> region.pad >> region.step >> region.length >> region.offset >> region.level) ||
                        region.pad < 0 || region.pad >= Pads || region.step < 0 ||
                        region.step >= MaxSequenceSteps || region.length < 1 ||
                        region.length > MaxSequenceSteps || !std::isfinite(region.offset) ||
                        region.offset < 0 || region.offset > .99 || !std::isfinite(region.level) ||
                        region.level < 0 || region.level > 1) {
                        error = "Région audio invalide.";
                        return false;
                    }
                }
            }
        }
        if (version >= 26) {
            int count = 0;
            if (!(f >> tag >> count) || tag != "QLINKS" || count != Programs) {
                error = "Assignations Q-Link manquantes.";
                return false;
            }
            for (auto& program : s.programs) {
                if (!(f >> program.customQLinks)) {
                    error = "Mode Q-Link invalide.";
                    return false;
                }
                for (auto& target : program.qLinks) {
                    int parameter = 0, effect = 0;
                    if (!(f >> parameter >> target.pad >> target.slot >> target.control >> effect)) {
                        error = "Assignation Q-Link incomplète.";
                        return false;
                    }
                    target.parameter = QLinkParameter(parameter);
                    target.effect = InsertEffect(effect);
                    if (!validQLinkTarget(target)) {
                        error = "Cible Q-Link invalide.";
                        return false;
                    }
                }
            }
        }
        if (version >= 27) {
            int count = 0;
            const auto level = [](double value) {
                return std::isfinite(value) && value >= 0. && value <= 1.;
            };
            if (!(f >> tag >> count) || tag != "RETURNS" || count != SendBuses) {
                error = "Retours d’effets manquants.";
                return false;
            }
            for (auto& send : s.returns) {
                if (!(f >> send.level) || !level(send.level)) {
                    error = "Niveau de retour invalide.";
                    return false;
                }
                for (int slot = 0; slot < (version >= 28 ? InsertSlots : 1); ++slot) {
                    int effect = 0, parameters = 0;
                    bool bypass = false;
                    if (!(f >> effect) || (version >= 28 && !(f >> bypass)) || !(f >> parameters) ||
                        effect < 0 || effect >= int(InsertEffect::Count) ||
                        parameters != insertParameterCount(InsertEffect(effect))) {
                        error = "Insert de retour invalide.";
                        return false;
                    }
                    auto& insert = send.inserts[slot];
                    insert = defaultInsertState(InsertEffect(effect));
                    insert.bypass = bypass;
                    for (int index = 0; index < parameters; ++index)
                        if (!(f >> insert.parameters[index]) || !level(insert.parameters[index])) {
                            error = "Paramètre de retour invalide.";
                            return false;
                        }
                }
            }
            if (!(f >> tag >> count) || tag != "TRACK_ROUTING" || count != Sequences) {
                error = "Routage des pistes manquant.";
                return false;
            }
            for (auto& sequence : s.sequences)
                for (auto& track : sequence.tracks) {
                    if (!(f >> track.programOverride) || track.programOverride < -1 ||
                        track.programOverride >= Programs ||
                        (track.programOverride >= 0 && !s.programs[track.programOverride].used)) {
                        error = "Program de piste invalide.";
                        return false;
                    }
                    for (auto& send : track.sends)
                        if (!(f >> send) || !level(send)) {
                            error = "Niveau d’envoi invalide.";
                            return false;
                        }
                }
        }
        if (version >= 28) {
            int count = 0;
            if (!(f >> tag >> count) || tag != "MELODY_TRACKS" || count != Sequences) {
                error = "Pistes mélodiques manquantes.";
                return false;
            }
            for (int sequenceIndex = 0; sequenceIndex < Sequences; ++sequenceIndex) {
                auto& sequence = s.sequences[sequenceIndex];
                const int steps = storedBars[sequenceIndex] * Steps;
                int tracks = 0;
                if (!(f >> sequence.editMelodyTrack >> tracks) || sequence.editMelodyTrack < -1 ||
                    sequence.editMelodyTrack >= Pads || tracks < 0 || tracks > Pads) {
                    error = "Sélection de piste mélodique invalide.";
                    return false;
                }
                for (int index = 0; index < tracks; ++index) {
                    int track = 0, extraNotes = 0;
                    if (!(f >> track >> extraNotes) || track < 0 || track >= Pads ||
                        sequence.melodyLane(track) || extraNotes < 0 ||
                        extraNotes > steps * (MelodyPolyphony - 1)) {
                        error = "Piste mélodique invalide.";
                        return false;
                    }
                    auto& lane = sequence.ensureMelodyLane(track);
                    for (int step = 0; step < steps; ++step) {
                        int note = -1;
                        StepEvent event;
                        if (!(f >> note) || note < -1 || note > 127 || !readStepEvent(f, event, true)) {
                            error = "Note de piste invalide.";
                            return false;
                        }
                        lane.melody.set(step, note);
                        lane.melodyEvents.set(step, event);
                    }
                    for (int index = 0; index < extraNotes; ++index) {
                        HarmonyNote note;
                        if (!(f >> note.step >> note.note) || !readStepEvent(f, note.event, true) ||
                            note.step < 0 || note.step >= steps || note.note < 0 || note.note > 127 ||
                            lane.melody[note.step] < 0 || lane.melodyEvent(note.step, note.note) ||
                            !lane.putMelodyNote(note.step, note.note, note.event)) {
                            error = "Accord de piste invalide.";
                            return false;
                        }
                    }
                }
                if (!sequence.melodyLane(sequence.editMelodyTrack)) {
                    error = "Piste mélodique sélectionnée absente.";
                    return false;
                }
            }
        }
        if (version >= 29) {
            auto& met = s.metronome;
            int mode = 0;
            if (!(f >> tag >> mode >> met.division >> met.countInBars >> met.level) || tag != "METRONOME" ||
                mode < 0 || mode > int(MetronomeMode::Both) ||
                (met.division != 0 && met.division != 2 && met.division != 4 && met.division != 8 &&
                 met.division != 16) ||
                met.countInBars < 0 || met.countInBars > 2 || !std::isfinite(met.level) || met.level < 0 ||
                met.level > 1) {
                error = "Métronome invalide.";
                return false;
            }
            met.mode = MetronomeMode(mode);
            int count = 0;
            if (!(f >> tag >> count) || tag != "LOOP_POINTS" || count != Sequences) {
                error = "Points de boucle manquants.";
                return false;
            }
            for (auto& sequence : s.sequences)
                if (!(f >> sequence.loopFirst >> sequence.loopEnd) || sequence.loopFirst < 0 ||
                    (sequence.loopEnd == 0
                         ? sequence.loopFirst != 0
                         : (sequence.loopFirst >= sequence.loopEnd || sequence.loopEnd > sequence.bars))) {
                    error = "Points de boucle invalides.";
                    return false;
                }
        }
        if (version >= 31) {
            if (!(f >> tag) || tag != "MASTER_FX") {
                error = "Rack Master manquant.";
                return false;
            }
            for (auto& enabled : s.masterFx.enabled)
                if (!(f >> enabled)) {
                    error = "Bypass Master invalide.";
                    return false;
                }
            for (auto& value : s.masterFx.values)
                if (!(f >> value) || !std::isfinite(value) || value < 0. || value > 1.) {
                    error = "Paramètre Master invalide.";
                    return false;
                }
            if (!(f >> tag) || tag != "PERFORMANCE_MACROS") {
                error = "Macros LPD8 manquantes.";
                return false;
            }
            for (auto& target : s.performanceMacros) {
                int parameter = 0, effect = 0;
                if (!(f >> parameter >> target.pad >> target.slot >> target.control >> effect)) {
                    error = "Macro LPD8 invalide.";
                    return false;
                }
                target.parameter = QLinkParameter(parameter);
                target.effect = InsertEffect(effect);
                if (!validQLinkTarget(target)) {
                    error = "Cible LPD8 invalide.";
                    return false;
                }
            }
            if (!(f >> tag >> s.sceneBlend) || tag != "PERFORMANCE_SCENES" || !std::isfinite(s.sceneBlend) ||
                s.sceneBlend < 0. || s.sceneBlend > 1.) {
                error = "Position du crossfader invalide.";
                return false;
            }
            for (auto& scene : s.performanceScenes)
                for (auto& value : scene.values)
                    if (!(f >> value) || !std::isfinite(value) ||
                        (value != -1. && (value < 0. || value > 1.))) {
                        error = "Scène LPD8 invalide.";
                        return false;
                    }
        }
        if (!(f >> tag)) {
            error = "Arrangement Song manquant.";
            return false;
        }
        if (tag == "MACRO_MOTION") {
            for (auto& motion : s.macroMotion) {
                int wave = 0;
                if (!(f >> motion.value >> motion.rate >> motion.depth >> motion.curve >> wave) ||
                    !std::isfinite(motion.value) || !std::isfinite(motion.rate) ||
                    !std::isfinite(motion.depth) || !std::isfinite(motion.curve) || motion.value < -1. ||
                    motion.value > 1. || motion.rate < .1 || motion.rate > 20. || motion.depth < 0. ||
                    motion.depth > 1. || motion.curve < -1. || motion.curve > 1. || wave < 0 ||
                    wave > int(MacroWave::Saw)) {
                    error = "Modulation Macro invalide.";
                    return false;
                }
                motion.wave = MacroWave(wave);
            }
            int lanes = 0;
            if (!(f >> lanes) || lanes < 0 || lanes > Sequences * CustomQLinks) {
                error = "Pistes Macro invalides.";
                return false;
            }
            for (int i = 0; i < lanes; ++i) {
                int sequence = -1, macro = -1, count = 0;
                if (!(f >> sequence >> macro >> count) || sequence < 0 || sequence >= Sequences ||
                    macro < 0 || macro >= CustomQLinks || count < 1 || count > MaxSequenceSteps) {
                    error = "Piste Macro invalide.";
                    return false;
                }
                auto& points = s.sequences[sequence].macroAutomation[macro];
                int previous = -1;
                for (int point = 0; point < count; ++point) {
                    int step = -1, value = -1;
                    if (!(f >> step >> value) || step <= previous || step >= MaxSequenceSteps || value < 0 ||
                        value > AutomationResolution) {
                        error = "Point Macro invalide.";
                        return false;
                    }
                    points.set(step, value);
                    previous = step;
                }
            }
            if (!(f >> tag)) {
                error = "Arrangement Song manquant.";
                return false;
            }
        }
        if (tag == "BLOCK_SLIDE") {
            auto& slide = s.blockSlide;
            if (!(f >> slide.enabled >> slide.blocks[0] >> slide.blocks[1] >> slide.position >> tag) ||
                slide.blocks[0] < 0 || slide.blocks[0] >= Groups || slide.blocks[1] < 0 ||
                slide.blocks[1] >= Groups || slide.blocks[0] == slide.blocks[1] ||
                !std::isfinite(slide.position) || slide.position < 0. || slide.position > 1.) {
                error = "Réglages Slide invalides.";
                return false;
            }
        }
        s.viewBar = std::clamp(view, 0, s.sequences[s.sequence].bars - 1);
        if (!(f >> s.songLength) || tag != "SONG" || s.songLength < 0 || s.songLength > MaxSongSteps) {
            error = "Arrangement Song invalide.";
            return false;
        }
        for (int index = 0; index < s.songLength; ++index) {
            if (!(f >> tag >> s.song[index].sequence >> s.song[index].repeats) || tag != "STEP" ||
                s.song[index].sequence < 0 || s.song[index].sequence >= Sequences ||
                s.song[index].repeats < 1 || s.song[index].repeats > 128) {
                error = "Etape Song invalide.";
                return false;
            }
        }
    }
    return applyProjectFile(*project, error, sampleRoot);
}

bool Engine::importKickProject(const std::string& path, std::string& error,
                               std::vector<std::string>& warnings, const std::string& sampleRoot) {
    auto project = std::make_unique<ProjectFile>();
    warnings.clear();
    if (!readKickProject(path, sampleRoot, *project, warnings, error))
        return false;
    return applyProjectFile(*project, error, {});
}

bool Engine::applyProjectFile(ProjectFile& project, std::string& error, const std::string& sampleRoot) {
    auto& s = project.state;
    auto& bankPaths = project.paths;
    auto& bankEdits = project.edits;
    auto& zones = project.zones;
    auto& velocityStart = project.velocityStart;
    auto& velocityEnd = project.velocityEnd;
    auto& reverse = project.reverse;
    s.queuedSequence = -1;
    s.queuedProgram = -1;
    s.queuedGroup = -1;
    s.songPlaying = false;
    s.songPosition = -1;
    s.songRepeat = 0;
    s.step = -1;
    s.playBar = 0;
    s.program = s.sequences[s.sequence].program;
    if (!sampleRoot.empty()) {
        SampleLibrary library(std::filesystem::u8path(sampleRoot));
        library.readMoves();
        for (auto& program : bankPaths)
            for (auto& pad : program)
                for (auto& path : pad)
                    path = library.resolve(path);
    }
    std::array<std::array<std::array<std::shared_ptr<const AudioFile<float>>, PadLayers>, Pads>, Programs>
        clips;
    struct DecodedWave {
        std::shared_ptr<const AudioFile<float>> file;
        int sourceFrames = 0;
    };
    std::map<std::string, DecodedWave> decoded;
    for (int program = 0; program < Programs; ++program)
        for (int p = 0; p < Pads; ++p)
            for (int layer = 0; layer < PadLayers; ++layer) {
                const auto& path = bankPaths[program][p][layer];
                if (path.empty())
                    continue;
                try {
                    auto& audio = decoded[path];
                    if (!audio.file)
                        audio.file = decode(path, &audio.sourceFrames);
                    clips[program][p][layer] = audio.file;
                    const auto trim = project.trims[program][p];
                    if (trim.layer == layer) {
                        auto& edit = bankEdits[program][p];
                        edit.start = double(trim.first) / audio.sourceFrames;
                        edit.end = trim.last > 0 ? std::min(1., double(trim.last) / audio.sourceFrames) : 1.;
                        if (edit.start < 0. || edit.end - edit.start < .000999)
                            throw std::runtime_error("Bornes de découpe hors plage pour ce WAV.");
                    }
                } catch (const std::exception& e) {
                    error = "Projet non chargé. " + path + " : " + e.what();
                    return false;
                }
            }
    std::array<std::array<Impl::BankPad, Pads>, Programs> parsedBanks;
    for (int program = 0; program < Programs; ++program)
        for (int p = 0; p < Pads; ++p) {
            auto& bank = parsedBanks[program][p];
            bank.edit = bankEdits[program][p];
            bank.zone = zones[program][p];
            for (int layer = 0; layer < PadLayers; ++layer) {
                auto& item = bank.layers[layer];
                item.path = bankPaths[program][p][layer];
                item.velocityStart = velocityStart[program][p][layer];
                item.velocityEnd = velocityEnd[program][p][layer];
                item.reverse = reverse[program][p][layer];
                item.loaded = bool(clips[program][p][layer]);
                if (clips[program][p][layer]) {
                    item.duration = double(clips[program][p][layer]->getNumSamplesPerChannel()) / Rate;
                    item.name = std::filesystem::u8path(item.path).stem().u8string();
                    item.waveform.assign(320, 0.f);
                    auto& audio = clips[program][p][layer]->samples[0];
                    for (size_t n = 0; n < audio.size(); ++n) {
                        size_t j = std::min<size_t>(319, n * 320 / audio.size());
                        item.waveform[j] = std::max(item.waveform[j], std::abs(audio[n]));
                    }
                    item.file = std::move(clips[program][p][layer]);
                }
            }
        }
    for (int p = 0; p < Pads; ++p) {
        const auto& bank = parsedBanks[s.program][p];
        const auto& primary = bank.layers[0];
        s.paths[p] = primary.path;
        s.edits[p] = bank.edit;
        s.durations[p] = primary.duration;
        s.names[p] = primary.name;
        s.waveforms[p] = primary.waveform;
        for (int layer = 0; layer < PadLayers; ++layer) {
            const auto& item = bank.layers[layer];
            s.layers[p][layer] = {item.name,        item.path,    item.duration, item.velocityStart,
                                  item.velocityEnd, item.reverse, item.loaded};
        }
    }
    std::array<std::unique_ptr<PadEffects>, Pads> fx;
    for (int p = 0; p < Pads; ++p)
        fx[p] = std::make_unique<PadEffects>(s.edits[p]);
    std::array<std::unique_ptr<PadEffects>, SendBuses> returns;
    for (int bus = 0; bus < SendBuses; ++bus)
        returns[bus] = Impl::buildReturn(s.returns[bus]);
    std::array<std::shared_ptr<const AudioFile<float>>, Pads> old;
    std::unique_ptr<Impl::BankPad> oldClipboard;
    {
        std::scoped_lock lock(impl->returnSettingsMutex, impl->mutex, impl->metadataMutex, impl->audioMutex);
        impl->cancelPreparedProgram();
        oldClipboard = std::move(impl->padClipboard);
        for (int p = 0; p < Pads; ++p) {
            auto& active = parsedBanks[s.program][p];
            active.activeLayer = 0;
            impl->loaded[p] = active.layers[0].loaded;
            impl->players[p]->stopMelody();
            old[p] = impl->players[p]->replaceFile(std::move(active.layers[0].file));
            impl->pendingPitch[p].store(1000);
            impl->players[p]->edit = s.edits[p];
            impl->players[p]->effects.swap(fx[p]);
            impl->players[p]->resetMix();
        }
        for (int bus = 0; bus < SendBuses; ++bus) {
            impl->returns[bus].effects.swap(returns[bus]);
            impl->returns[bus].tail = 0;
        }
        for (int track = 0; track < Pads; ++track)
            impl->resetRoutedVoice(track);
        impl->stopMidiVoices();
        impl->discardOutgoingAudio();
        impl->banks = std::move(parsedBanks);
        std::swap(impl->state, s);
        impl->resetLoopCapture();
        impl->metronome.reset();
        impl->metronome.recordArmed = false;
        impl->untilStep = 0;
        impl->nextStep = 0;
        impl->timedCount = 0;
        impl->earlyStep = -1;
        impl->masterFx = {};
        impl->currentVolume = float(impl->state.volume);
        impl->limiterGain = 1.f;
        impl->heldMelody = {};
        impl->recordingSequence = -1;
        impl->resetArpeggio();
        impl->macroPhase = {};
        impl->macroWasMoving = {};
        impl->transportQuarters = 0.;
        impl->slideResync = true;
    }
    // Retired clips and metadata are destroyed here, on the loading thread.
    const auto slide = impl->state.blockSlide;
    configureBlockSlide(slide);
    return true;
}
} // namespace lab
