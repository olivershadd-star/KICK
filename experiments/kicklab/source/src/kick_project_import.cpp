// SPDX-License-Identifier: AGPL-3.0-or-later
#include "project_file.hpp"
#include "tinyxml2.h"

#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <stdexcept>

namespace lab {
namespace {
namespace fs = std::filesystem;
using Element = tinyxml2::XMLElement;

const Element* child(const Element* parent, const char* tag) {
    return parent ? parent->FirstChildElement(tag) : nullptr;
}
std::string attr(const Element& element, const char* key) {
    const auto* value = element.Attribute(key);
    return value ? value : "";
}
int integer(const Element& element, const char* key, int fallback) {
    int value = fallback;
    if (element.Attribute(key) && element.QueryIntAttribute(key, &value) != tinyxml2::XML_SUCCESS)
        throw std::runtime_error(std::string("Entier KICK invalide : ") + key + ".");
    return value;
}
double number(const Element& element, const char* key, double fallback) {
    double value = fallback;
    if (element.Attribute(key) &&
        (element.QueryDoubleAttribute(key, &value) != tinyxml2::XML_SUCCESS || !std::isfinite(value)))
        throw std::runtime_error(std::string("Valeur KICK invalide : ") + key + ".");
    return value;
}
bool flag(const Element& element, const char* key, bool fallback = false) {
    bool value = fallback;
    if (element.Attribute(key) && element.QueryBoolAttribute(key, &value) != tinyxml2::XML_SUCCESS)
        throw std::runtime_error(std::string("Option KICK invalide : ") + key + ".");
    return value;
}
std::string name(const Element& element, const std::string& fallback, size_t limit = 128) {
    const auto value = attr(element, "name");
    if (value.size() > limit)
        throw std::runtime_error("Nom KICK trop long : " + value.substr(0, 40) + ".");
    return value.empty() ? fallback : value;
}
std::string lower(std::string value) {
    for (auto& c : value)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    return value;
}
std::string pathText(std::string value) {
    std::replace(value.begin(), value.end(), '\\', '/');
    return value;
}
using Warnings = std::set<std::string>;

class AssetResolver {
public:
    AssetResolver(fs::path directory, fs::path library, const Element* manager)
        : directory(std::move(directory)), library(std::move(library)) {
        for (const auto* section : {"ASSETS", "AUDIO"})
            for (auto* file = child(child(manager, section), "FILE"); file;
                 file = file->NextSiblingElement("FILE")) {
                const auto path = pathText(attr(*file, "path"));
                if (path.empty())
                    continue;
                files.emplace(path, file);
                const auto id = attr(*file, "id");
                if (!id.empty())
                    files.emplace(id, file);
            }
    }
    const Element* file(const std::string& source) const {
        const auto found = files.find(pathText(source));
        return found == files.end() ? nullptr : found->second;
    }
    std::string resolve(const std::string& source) {
        if (const auto found = resolved.find(source); found != resolved.end())
            return found->second;
        const auto* item = file(source);
        const auto original = fs::u8path(item ? pathText(attr(*item, "path")) : pathText(source));
        const auto name = original.filename();
        if (lower(original.extension().u8string()) != ".wav")
            throw std::runtime_error("Le fichier référencé doit être un WAV : " + original.u8string() + ".");
        std::error_code ec;
        for (const auto& candidate :
             {original.is_absolute() ? original : directory / original, directory / name}) {
            if (fs::is_regular_file(candidate, ec))
                return resolved.emplace(source, fs::absolute(candidate).lexically_normal().u8string())
                    .first->second;
        }
        if (!indexed) {
            index(directory);
            index(library);
            indexed = true;
        }
        const auto found = byName.find(lower(name.u8string()));
        if (found == byName.end())
            throw std::runtime_error(
                "WAV introuvable : " + original.u8string() +
                ". Place-le dans le dossier du projet ou dans la bibliothèque samples, puis réessaie.");
        if (found->second.size() != 1)
            throw std::runtime_error("Plusieurs WAV portent le nom " + name.u8string() +
                                     ". Place le son voulu à côté du projet pour lever l’ambiguïté.");
        return resolved.emplace(source, *found->second.begin()).first->second;
    }

private:
    void index(const fs::path& root) {
        if (root.empty())
            return;
        std::error_code ec;
        fs::recursive_directory_iterator item(root, fs::directory_options::skip_permission_denied, ec), end;
        for (; item != end; item.increment(ec)) {
            ec.clear();
            const auto& path = item->path();
            if (lower(path.extension().u8string()) != ".wav" || !item->is_regular_file(ec))
                continue;
            const auto real = fs::weakly_canonical(path, ec);
            if (!ec)
                byName[lower(path.filename().u8string())].insert(real.u8string());
        }
    }
    fs::path directory, library;
    bool indexed = false;
    std::map<std::string, const Element*> files;
    std::map<std::string, std::string> resolved;
    std::map<std::string, std::set<std::string>> byName;
};

struct Meter {
    int signature = 0;
    int ticksPerBar() const {
        const auto meter = TimeSignatures[signature];
        return 96 * 4 * meter.numerator / meter.denominator;
    }
    int stepsPerBar() const { return TimeSignatures[signature].stepsPerBar(); }
};
struct TempoSegment {
    double bpm = 120.;
    int bars = -1;
    Meter meter;
};
using TempoMap = std::vector<TempoSegment>;

Meter readMeter(const Element& point, Meter fallback) {
    const auto base = TimeSignatures[fallback.signature];
    const int numerator = integer(point, "num", base.numerator);
    const int denominator = integer(point, "den", base.denominator);
    const auto signature = std::find_if(TimeSignatures.begin(), TimeSignatures.end(), [&](auto meter) {
        return meter.numerator == numerator && meter.denominator == denominator;
    });
    if (signature == TimeSignatures.end())
        throw std::runtime_error("Signature KICK hors des formats de KICK Lab : " +
                                 std::to_string(numerator) + "/" + std::to_string(denominator) + ".");
    return {int(signature - TimeSignatures.begin())};
}

TempoMap readTempo(const Element& owner, TempoSegment fallback) {
    TempoMap result;
    for (auto* point = child(child(&owner, "TEMPOS"), "TEMPO"); point;
         point = point->NextSiblingElement("TEMPO")) {
        const int bars = integer(*point, "length", -1);
        if (bars < -1 || bars == 0)
            throw std::runtime_error("Longueur de repère de tempo KICK invalide.");
        result.push_back({std::clamp(number(*point, "bpm", fallback.bpm), 40., 240.), bars,
                          readMeter(*point, fallback.meter)});
    }
    if (result.empty()) {
        fallback.meter = readMeter(owner, fallback.meter);
        result.push_back(fallback);
    }
    return result;
}

struct SourceProgram {
    struct Region {
        int pad, start, length;
        double level;
    };
    int slot = -1;
    std::map<int, int> pads;
    std::vector<Region> regions;
    bool supported = false;
};
using ProgramsById = std::map<std::string, SourceProgram>;

int vacant(const std::array<bool, Pads>& used, int preferred) {
    if (preferred >= 0 && preferred < Pads && !used[preferred])
        return preferred;
    const auto free = std::find(used.begin(), used.end(), false);
    if (free == used.end())
        throw std::runtime_error("Ce projet dépasse les seize pistes ou pads disponibles dans KICK Lab.");
    return int(free - used.begin());
}

void readPad(ProjectFile& target, const Element& clip, int program, int pad, AssetResolver& assets,
             Warnings& warnings) {
    auto& edit = target.edits[program][pad];
    edit.gain = std::clamp(number(clip, "gain", 1.), 0., 2.);
    edit.pan = std::clamp(number(clip, "pan", 0.), -1., 1.);
    edit.mute = flag(clip, "mute");
    edit.semitones = std::clamp(number(clip, "semi", 0.) + number(clip, "fine", 0.) * .01, -24., 24.);
    edit.chokeGroup = std::clamp(integer(clip, "muteGroup", 0) - 1, -1, 15);
    edit.layerPlay = LayerPlayType(std::clamp(integer(clip, "layerPlay", 1), 0, 2));
    edit.samplePlay = SamplePlayType(std::clamp(integer(clip, "samplePlay", 0), 0, 2));
    if (target.state.programs[program].type == ProgramType::Clip)
        edit.samplePlay = integer(clip, "padPlay", 1) == 0 ? SamplePlayType::NoteOn : SamplePlayType::OneShot;
    if (const auto* env = child(&clip, "AMPENV")) {
        const auto ratio = [&](const char* key, double fallback) {
            return std::clamp(number(*env, key, fallback * 127.) / 127., 0., 1.);
        };
        edit.attack = ratio("attack", 0.);
        edit.decay = ratio("decay", 0.);
        edit.hold = ratio("hold", 0.);
        edit.sustain = std::clamp(number(*env, "sustain", 1.), 0., 1.);
        edit.release = ratio("release", 0.);
        if (edit.attack > 0. || edit.decay > 0. || edit.hold > 0. || edit.release > 0.)
            warnings.insert("Les temps des enveloppes ont été adaptés à l’échelle de Pad Edit.");
    }
    ProjectFile::Trim trim;
    int layer = 0, loadedLayers = 0;
    for (auto* element = child(child(&clip, "LAYERS"), "LAYER"); element;
         element = element->NextSiblingElement("LAYER"), ++layer) {
        const auto source = attr(*element, "source");
        if (source.empty())
            continue;
        if (layer >= PadLayers)
            throw std::runtime_error("Un pad KICK contient plus de quatre couches de samples.");
        target.paths[program][pad][layer] = assets.resolve(source);
        ++loadedLayers;
        auto& start = target.velocityStart[program][pad][layer];
        auto& end = target.velocityEnd[program][pad][layer];
        start = std::clamp(integer(*element, "velocityStart", 0), 1, 127);
        end = std::clamp(integer(*element, "velocityEnd", 127), start, 127);
        const int slice = integer(*element, "slice", 0);
        const auto* region = child(assets.file(source), "SLICE");
        for (int i = 0; region && i < slice; ++i)
            region = region->NextSiblingElement("SLICE");
        if (region) {
            target.reverse[program][pad][layer] = flag(*region, "reverse");
            const int first = integer(*region, "loopStart", 0),
                      last = integer(*region, "loopEnd", 2147483647);
            if (first || last != 2147483647)
                trim = {first, last, layer};
            if (flag(*region, "warp") || flag(*region, "loop"))
                warnings.insert(
                    "Les réglages de boucle et de Warp des samples doivent être revus dans Pad Edit.");
        } else if (slice != 0)
            warnings.insert("Une découpe de WAV référencée est absente du projet.");
    }
    if (trim.layer >= 0) {
        if (loadedLayers == 1)
            target.trims[program][pad] = trim;
        else
            warnings.insert("Les découpes propres à plusieurs couches doivent être revues dans Pad Edit.");
    }
    if (child(child(&clip, "INSERTS"), "Insert"))
        warnings.insert("Les inserts natifs doivent être rechargés dans KICK Lab.");
    if ((child(&clip, "FILTERENV") && number(*child(&clip, "FILTERENV"), "depth", 0.) != 0.) ||
        (child(&clip, "PITCHENV") && number(*child(&clip, "PITCHENV"), "depth", 0.) != 0.) ||
        (child(&clip, "LFO") && flag(*child(&clip, "LFO"), "isEnabled")))
        warnings.insert("Les modulations de hauteur, de filtre et de LFO doivent être revues dans Pad Edit.");
}

void readAudioProgram(const Element& program, SourceProgram& source, ProjectFile& target,
                      AssetResolver& assets, Warnings& warnings) {
    for (auto* clip = child(child(&program, "AUDIOS"), "CLIP"); clip;
         clip = clip->NextSiblingElement("CLIP")) {
        const auto wave = attr(*clip, "source");
        if (wave.empty())
            continue;
        const int pad = int(source.regions.size());
        if (pad >= Pads)
            throw std::runtime_error("Un Program Audio contient plus de seize régions.");
        const int slot = source.slot;
        target.paths[slot][pad][0] = assets.resolve(wave);
        target.reverse[slot][pad][0] = flag(*clip, "reverse");
        const int start = integer(*clip, "start", 0), end = integer(*clip, "end", 0);
        if (start || end)
            target.trims[slot][pad] = {start, end, 0};
        const int bpm = integer(*clip, "bpm", 0);
        if (flag(*clip, "warp")) {
            if (bpm >= 40 && bpm <= 240) {
                auto& edit = target.edits[slot][pad];
                edit.warp = true;
                edit.sourceBpm = bpm;
            } else
                warnings.insert(
                    "Une région Warp sans BPM source reconnu a été importée à sa vitesse d’origine.");
        }
        source.regions.push_back(
            {pad, integer(*clip, "startTime", 0), integer(*clip, "length", 0),
             flag(*clip, "mute") ? 0. : std::clamp(number(*clip, "level", 127.) / 127., 0., 1.)});
        if (integer(*clip, "slice", 0) != 0)
            warnings.insert("La référence de découpe d’une région Audio reste à vérifier.");
    }
}

ProgramsById readPrograms(const Element& root, ProjectFile& target, AssetResolver& assets,
                          Warnings& warnings) {
    ProgramsById result;
    auto* program = child(child(&root, "PROGRAMS"), "PROGRAM");
    if (!program)
        return result;
    target.state.programs = {};
    for (int slot = 0; program; program = program->NextSiblingElement("PROGRAM"), ++slot) {
        if (slot >= Programs)
            throw std::runtime_error("Ce projet KICK contient plus de seize Programs.");
        const auto id = attr(*program, "id");
        auto& info = target.state.programs[slot];
        info.used = true;
        info.name = name(*program, "Program " + std::to_string(slot + 1), 64);
        const int type = integer(*program, "type", 7);
        switch (type) {
            case 0:
                info.type = ProgramType::Drum;
                break;
            case 1:
                info.type = ProgramType::Keygroup;
                info.keyZones = true;
                break;
            case 2:
                info.type = ProgramType::Midi;
                info.midiChannel = std::clamp(integer(*program, "midiCh", 1), 1, 16);
                break;
            case 3:
                info.type = ProgramType::Audio;
                break;
            case 4:
                info.type = ProgramType::Clip;
                break;
            case 5:
            case 6:
            case 7:
                warnings.insert(
                    "Les Programs Plug-in, CV ou de type inconnu sont importés sans moteur sonore.");
                break;
            default:
                throw std::runtime_error("Type de Program KICK invalide.");
        }
        if (type == 4) {
            const auto division = number(*program, "quantize", 1.);
            info.clipLaunchDivision =
                division == 0. || division == 1. || division == 4. || division == 16. ? int(division) : 4;
        }
        const auto* sends = child(program, "SEND");
        if (child(child(program, "INSERTS"), "Insert") ||
            (sends && (number(*sends, "sg0", 0.) || number(*sends, "sg1", 0.) || number(*sends, "sg2", 0.) ||
                       number(*sends, "sg3", 0.))))
            warnings.insert("Les inserts et le routage de bus natifs doivent être revus dans KICK Lab.");
        const bool samples = type == 0 || type == 1 || type == 4;
        SourceProgram source{slot, {}, {}, samples || type == 2 || type == 3};
        if (type == 3)
            readAudioProgram(*program, source, target, assets, warnings);
        std::vector<std::pair<int, const Element*>> clips;
        for (auto* clip = samples ? child(child(program, "CLIPS"), "CLIP") : nullptr; clip;
             clip = clip->NextSiblingElement("CLIP")) {
            const int note = integer(*clip, "keyNote", 60);
            if (note < 0 || note > 127)
                throw std::runtime_error("Note de pad KICK invalide.");
            for (auto* layer = child(child(clip, "LAYERS"), "LAYER"); layer;
                 layer = layer->NextSiblingElement("LAYER")) {
                if (attr(*layer, "source").empty())
                    continue;
                clips.emplace_back(note, clip);
                break;
            }
        }
        if (type == 0 || type == 4)
            std::stable_partition(clips.begin(), clips.end(), [](const auto& clip) {
                return clip.first >= 36 && clip.first < 36 + Pads;
            });
        std::array<bool, Pads> used{};
        if (type == 1)
            for (auto& zone : target.zones[slot])
                zone = {60, 60, 60};
        for (const auto& [note, clip] : clips) {
            if (source.pads.count(note))
                throw std::runtime_error("Plusieurs pads KICK utilisent la même note dans un Program.");
            const int pad = vacant(used, type == 1 ? -1 : note - 36);
            used[pad] = true;
            source.pads.emplace(note, pad);
            if (type == 1) {
                const int low = std::clamp(integer(*clip, "minNote", note), 0, 127);
                const int high = std::clamp(integer(*clip, "maxNote", note), low, 127);
                target.zones[slot][pad] = {note, low, high};
            }
            readPad(target, *clip, slot, pad, assets, warnings);
        }
        const auto key = id.empty() ? "#" + std::to_string(slot) : id;
        if (!result.emplace(key, std::move(source)).second)
            throw std::runtime_error("Identifiant de Program KICK en double : " + key + ".");
    }
    for (auto& sequence : target.state.sequences)
        sequence.program = 0;
    return result;
}

void readTrackMix(const Element& track, TrackData& target) {
    target.level = std::clamp(number(track, "level", 127.) / 127., 0., 1.);
    target.pan = std::clamp(number(track, "pan", 0.), -1., 1.);
    target.mute = flag(track, "mute");
    target.solo = flag(track, "solo");
}

void readAudioPlacements(const Element& track, const std::string& trackName, const SourceProgram& program,
                         Meter meter, SequenceData& sequence, std::array<bool, Pads>& used,
                         Warnings& warnings) {
    const int stepsPerBar = meter.stepsPerBar();
    const double ticksPerStep = double(meter.ticksPerBar()) / stepsPerBar;
    for (const auto& region : program.regions) {
        if (region.start < 0 || region.start >= sequence.bars * meter.ticksPerBar() || region.length <= 0) {
            warnings.insert("Des régions Audio vides ou hors des bornes du pattern ont été ignorées.");
            continue;
        }
        if (sequence.audioRegions.size() >= MaxAudioRegions)
            throw std::runtime_error("Le nombre de régions dépasse la capacité de KICK Lab.");
        const double exact = region.start / ticksPerStep;
        const int position = std::min(int(std::lround(exact)), sequence.bars * stepsPerBar - 1);
        const int step = position / stepsPerBar * Steps + position % stepsPerBar;
        const int length = std::clamp(int(std::lround(region.length / ticksPerStep)), 1, MaxSequenceSteps);
        if (exact != position)
            warnings.insert("Des débuts de régions Audio ont été alignés sur les pas de KICK Lab.");
        const int channel = vacant(used, region.pad);
        used[channel] = true;
        auto& route = sequence.tracks[channel];
        route.name = trackName;
        readTrackMix(track, route);
        route.programOverride = program.slot;
        route.sourcePad = region.pad;
        sequence.audioRegions.push_back({channel, step, length, 0., region.level});
    }
}

StepEvent readNote(const Element& xml, Meter meter, int bars, int& step, Warnings& warnings) {
    const int ticks = integer(xml, "start", 0);
    if (ticks < 0 || ticks >= bars * meter.ticksPerBar())
        return {};
    const int ticksPerBar = meter.ticksPerBar();
    const int stepsPerBar = meter.stepsPerBar();
    const double ticksPerStep = double(ticksPerBar) / stepsPerBar;
    const double exact = ticks / ticksPerStep;
    const int nearest = std::clamp(int(std::lround(exact)), 0, bars * stepsPerBar - 1);
    step = nearest / stepsPerBar * Steps + nearest % stepsPerBar;
    const int timing = int(std::lround((exact - nearest) * 100.));
    const int length = int(std::lround(integer(xml, "length", 16) / ticksPerStep));
    const int ratchet = integer(xml, "ratchet", 1);
    if (std::abs(timing) > TimingOffsetLimit || length > 16 || ratchet > 8)
        warnings.insert(
            "Certaines durées, répétitions ou positions de note ont été adaptées à la grille KICK Lab.");
    const int velocity = integer(xml, "velocity", 127);
    return {std::clamp(velocity, 1, 127),
            flag(xml, "mute") || velocity <= 0 ? 0 : std::clamp(integer(xml, "probability", 100), 0, 100),
            std::clamp(ratchet, 1, 8), std::clamp(length, 1, 16),
            std::clamp(timing, -TimingOffsetLimit, TimingOffsetLimit)};
}

std::map<std::string, int> readSequences(const Element& root, const TempoMap& master,
                                         const ProgramsById& programs, Snapshot& state, Warnings& warnings) {
    std::map<std::string, int> ids;
    auto* xml = child(child(&root, "SEQUENCES"), "SEQUENCE");
    for (int index = 0; xml; xml = xml->NextSiblingElement("SEQUENCE"), ++index) {
        if (index >= Sequences)
            throw std::runtime_error("Ce projet KICK contient plus de seize séquences.");
        auto& sequence = state.sequences[index];
        sequence.name = name(*xml, sequence.name);
        sequence.bars = integer(*xml, "length", 4);
        if (sequence.bars < 1 || sequence.bars > MaxBars)
            throw std::runtime_error("Longueur de séquence KICK hors de la plage de 1 à 100 mesures.");
        auto id = attr(*xml, "id");
        if (!id.empty() && !ids.emplace(id, index).second)
            throw std::runtime_error("Identifiant de séquence KICK en double.");
        const bool usesMaster = flag(*xml, "isMasterBPM", true);
        const auto tempo =
            usesMaster ? master
                       : readTempo(*xml, {number(*xml, "bpm", state.tempo), -1, master.front().meter});
        const auto meter = tempo.front().meter;
        sequence.signature = meter.signature;
        if (!usesMaster)
            sequence.localTempo = std::clamp(tempo.front().bpm, 40., 240.);
        int bar = 0;
        for (const auto& segment : tempo) {
            if (bar >= sequence.bars)
                break;
            if (segment.meter.signature != meter.signature)
                throw std::runtime_error(
                    "KICK Lab ne peut pas reprendre une signature qui change au milieu de " + sequence.name +
                    ".");
            if (segment.bpm != state.playbackTempo(index) || bar > 0)
                sequence.barTempos[bar] = segment.bpm;
            if (segment.bars < 0)
                break;
            bar += std::min(segment.bars, sequence.bars);
        }
        if (flag(*xml, "loop", true)) {
            const int first = integer(*xml, "loopStart", 0);
            const int end = integer(*xml, "loopEnd", sequence.bars);
            if (first < 0 || end > sequence.bars || end <= first)
                throw std::runtime_error("Bornes de boucle KICK invalides.");
            if (first || end < sequence.bars) {
                sequence.loopFirst = first;
                sequence.loopEnd = end;
            }
        }
        std::array<bool, Pads> used{};
        bool haveDefaultProgram = false;
        for (auto* track = child(xml, "TRACK"); track; track = track->NextSiblingElement("TRACK")) {
            const auto trackName = name(*track, "Piste");
            const auto id = attr(*track, "program");
            const auto found = programs.find(id);
            const SourceProgram* program = found == programs.end() ? nullptr : &found->second;
            auto* notes = child(child(track, "NOTELIST"), "NOTE");
            if (!program && !id.empty())
                throw std::runtime_error("Program introuvable pour la piste " + trackName + " : " + id + ".");
            const int slot = program ? program->slot : 0;
            const auto& info = state.programs[slot];
            if (program && program->supported && !haveDefaultProgram && info.type != ProgramType::Midi &&
                (notes || !program->regions.empty())) {
                sequence.program = slot;
                haveDefaultProgram = true;
            }
            if (program && info.type == ProgramType::Audio) {
                readAudioPlacements(*track, trackName, *program, meter, sequence, used, warnings);
                continue;
            }
            if (!notes)
                continue;
            if (!program)
                warnings.insert("Les notes des pistes sans Program sont conservées sur des pistes muettes.");
            const bool pitched = !program || !program->supported || info.type == ProgramType::Keygroup ||
                                 info.type == ProgramType::Midi;
            const int trackLength = integer(*track, "length", 0);
            if (!flag(*track, "usingSequenceLength") && trackLength > 0 && trackLength < sequence.bars)
                warnings.insert(
                    "Les longueurs de piste autonomes doivent être vérifiées dans les séquences importées.");
            if (!attr(*track, "route").empty())
                warnings.insert("Le routage entre pistes doit être revu dans KICK Lab.");
            const int transpose = std::clamp(integer(*xml, "transpose", 0), -127, 127) +
                                  std::clamp(integer(*track, "transpose", 0), -127, 127);
            std::map<int, int> mapped;
            for (auto* note = notes; note; note = note->NextSiblingElement("NOTE")) {
                const int originalPitch = integer(*note, "no", -1);
                if (originalPitch < 0 || originalPitch > 127)
                    throw std::runtime_error("Hauteur de note KICK invalide.");
                const int pitch = originalPitch + transpose;
                if (pitch < 0 || pitch > 127) {
                    warnings.insert("Des notes transposées sortaient de la plage MIDI et ont été ignorées.");
                    continue;
                }
                int absolute = -1;
                const auto event = readNote(*note, meter, sequence.bars, absolute, warnings);
                if (absolute < 0) {
                    warnings.insert("Des notes situées hors des bornes d’un pattern ont été ignorées.");
                    continue;
                }
                const int key = pitched ? -1 : pitch;
                auto selected = mapped.find(key);
                if (selected == mapped.end()) {
                    int pad = 0;
                    bool silent = !program || !program->supported;
                    if (!pitched) {
                        const auto source = program->pads.find(pitch);
                        silent = source == program->pads.end();
                        if (!silent)
                            pad = source->second;
                        else
                            warnings.insert(
                                "Des notes Drum ou Clip sans sample assigné sont conservées sur des pistes muettes.");
                    }
                    const int channel = vacant(used, pitched || silent ? -1 : pad);
                    used[channel] = true;
                    selected = mapped.emplace(key, channel).first;
                    auto& route = sequence.tracks[channel];
                    route.name = trackName;
                    if (!pitched)
                        route.name += " · " + std::to_string(pitch);
                    if (route.name.size() > 128)
                        route.name = trackName;
                    readTrackMix(*track, route);
                    route.mute = route.mute || silent;
                    route.program = pitched ? ProgramType::Keygroup : ProgramType::Drum;
                    route.programOverride = slot;
                    route.sourcePad = pad;
                }
                const int channel = selected->second;
                if (pitched) {
                    auto& lane = sequence.ensureMelodyLane(channel);
                    if (std::as_const(lane).melodyEvent(absolute, pitch) ||
                        !lane.putMelodyNote(absolute, pitch, event))
                        throw std::runtime_error("Plusieurs notes de " + trackName +
                                                 " occupent le même pas ou dépassent la polyphonie.");
                } else {
                    if (sequence.drum[channel][absolute])
                        throw std::runtime_error("Deux frappes de " + trackName +
                                                 " occupent le même pas après conversion.");
                    sequence.drum[channel].set(absolute, true);
                    sequence.drumEvents[channel].set(absolute, event);
                }
            }
        }
        // Keep ordinary pad editing for direct routes onto the active Program.
        for (int track = 0; track < Pads; ++track) {
            auto& route = sequence.tracks[track];
            if (route.program == ProgramType::Drum && route.programOverride == sequence.program &&
                route.sourcePad == track)
                route.programOverride = -1;
        }
    }
    if (!child(child(&root, "SEQUENCES"), "SEQUENCE")) {
        auto& sequence = state.sequences[0];
        sequence.name = name(root, sequence.name);
        sequence.bars = std::clamp(integer(root, "length", 4), 1, MaxBars);
        sequence.signature = master.front().meter.signature;
    }
    return ids;
}

void readSong(const Element& root, const std::map<std::string, int>& sequences, Snapshot& state,
              Warnings& warnings) {
    auto* song = child(child(&root, "SONGS"), "song");
    if (!song)
        return;
    if (song->NextSiblingElement("song"))
        warnings.insert("KICK Lab a repris le premier Song du projet.");
    for (auto* step = child(song, "step"); step; step = step->NextSiblingElement("step")) {
        if (state.songLength >= MaxSongSteps)
            throw std::runtime_error("Le premier Song dépasse les trente-deux entrées de KICK Lab.");
        const auto found = sequences.find(attr(*step, "id"));
        const int repeats = integer(*step, "repeat", 1);
        if (found == sequences.end() || repeats < 1 || repeats > 128)
            throw std::runtime_error("Entrée de Song KICK invalide.");
        state.song[state.songLength++] = {found->second, repeats};
    }
}
} // namespace

bool readKickProject(const std::string& path, const std::string& sampleRoot, ProjectFile& project,
                     std::vector<std::string>& warnings, std::string& error) {
    try {
        const auto file = fs::u8path(path);
        std::ifstream input(file, std::ios::binary | std::ios::ate);
        const std::streamoff bytes = input.tellg();
        if (bytes <= 0 || bytes > 32 * 1024 * 1024)
            throw std::runtime_error("Fichier .kickPrj introuvable, vide ou trop volumineux.");
        std::string xml(size_t(bytes), '\0');
        input.seekg(0);
        if (!input.read(xml.data(), bytes) || xml.find('\0') != std::string::npos)
            throw std::runtime_error("Lecture du XML UTF-8 impossible.");
        tinyxml2::XMLDocument document;
        if (document.Parse(xml.data(), xml.size()) != tinyxml2::XML_SUCCESS)
            throw std::runtime_error("XML KICK illisible à la ligne " +
                                     std::to_string(document.ErrorLineNum()) + ".");
        const auto* root = document.RootElement();
        if (!root || std::string(root->Name()) != "ROOT" ||
            lower(attr(*root, "manufacturer")) != "musictribe" || attr(*root, "version") != "0.1" ||
            root->NextSiblingElement())
            throw std::runtime_error("Ce fichier ne correspond pas au format .kickPrj 0.1 de Music Tribe.");
        AssetResolver assets(fs::absolute(file).parent_path(), fs::u8path(sampleRoot),
                             child(root, "FILEMANAGER"));
        Warnings diagnostics;
        const auto master = readTempo(*root, {std::clamp(number(*root, "bpm", 120.), 40., 240.), -1, {}});
        project.state.tempo = master.front().bpm;
        const auto programs = readPrograms(*root, project, assets, diagnostics);
        const auto sequences = readSequences(*root, master, programs, project.state, diagnostics);
        readSong(*root, sequences, project.state, diagnostics);
        if (child(child(root, "BUSES"), "BUS"))
            diagnostics.insert("Les bus physiques et leurs inserts doivent être revus dans KICK Lab.");
        warnings.assign(diagnostics.begin(), diagnostics.end());
        return true;
    } catch (const std::exception& e) {
        error = e.what();
        return false;
    }
}
} // namespace lab
