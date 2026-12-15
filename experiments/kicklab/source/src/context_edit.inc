// SPDX-License-Identifier: AGPL-3.0-or-later
struct Engine::EditContents {
    EditTarget target;
    SequenceData sequence;
    ProgramInfo program;
    std::vector<Impl::BankPad> pads;
    QLinkTarget macro;
    MacroMotion motion;
    std::array<AutomationPoints, Sequences> macroLanes;
    std::array<double, 2> macroScenes{-1., -1.};
};

namespace {
bool validEditTarget(const EditTarget& target) {
    return target.sequence >= 0 && target.sequence < Sequences && target.pad >= 0 && target.pad < Pads &&
           target.track >= 0 && target.track < Pads && target.bar >= 0 && target.bar < MaxBars &&
           target.step >= 0 && target.step < Steps && target.slot >= 0 && target.slot < CustomQLinks &&
           (target.scope != EditScope::Insert || target.slot < InsertSlots);
}

const MelodyLane* trackNotes(const SequenceData& sequence, int track) {
    if (const auto* lane = sequence.melodyLane(track))
        return lane;
    return sequence.sourcePad == track ? &sequence : nullptr;
}

void replaceTrackNotes(SequenceData& target, int track, const SequenceData* source, int sourceTrack) {
    const auto* notes = source ? trackNotes(*source, sourceTrack) : nullptr;
    if (target.sourcePad == track) {
        static_cast<MelodyLane&>(target) = notes ? *notes : MelodyLane{};
        if (auto* lane = target.melodyLane(track))
            *lane = {};
    } else if (notes)
        target.ensureMelodyLane(track) = *notes;
    else if (auto* lane = target.melodyLane(track))
        *lane = {};
    target.drum[track] = source ? source->drum[sourceTrack] : StepLane<uint8_t>{};
    target.drumEvents[track] = source ? source->drumEvents[sourceTrack] : StepLane<StepEvent>{};
    if (source && source->mode == PerformanceMode::Drum && target.mode != PerformanceMode::Drum) {
        auto& melody =
            target.sourcePad == track ? static_cast<MelodyLane&>(target) : target.ensureMelodyLane(track);
        for (int step = 0; step < target.bars * Steps; ++step)
            if (target.activeStep(step) && source->drum[sourceTrack][step])
                melody.putMelodyNote(step, target.rootNote, source->drumEvents[sourceTrack][step]);
    }
    if (source && notes && source->mode != PerformanceMode::Drum && target.mode == PerformanceMode::Drum) {
        for (int step = 0; step < target.bars * Steps; ++step)
            if (target.activeStep(step) && notes->melody[step] >= 0) {
                target.drum[track].set(step, true);
                target.drumEvents[track].set(step, notes->melodyEvents[step]);
            }
    }
}

void copyTrackEffects(SequenceData& target, int pad, const SequenceData* source, int sourcePad,
                      int slot = -1) {
    for (auto& lane : target.effectAutomation)
        if (lane.pad == pad && (slot < 0 || lane.slot == slot))
            lane = {};
    if (!source)
        return;
    for (const auto& lane : source->effectAutomation) {
        if (lane.pad != sourcePad || !lane.values.count())
            continue;
        if (slot >= 0 && lane.slot != slot)
            continue;
        const auto free =
            std::find_if(target.effectAutomation.begin(), target.effectAutomation.end(),
                         [](const auto& entry) { return entry.pad < 0 || !entry.values.count(); });
        if (free == target.effectAutomation.end())
            return;
        *free = lane;
        free->pad = pad;
    }
}

bool changeBarEvents(SequenceData& target, int bar, const SequenceData* source, int sourceBar) {
    const int first = bar * Steps, sourceFirst = sourceBar * Steps;
    if (bar >= target.bars || (source && sourceBar >= source->bars))
        return false;
    for (int track = 0; track < Pads; ++track) {
        for (int offset = 0; offset < Steps; ++offset) {
            const int step = first + offset;
            target.drum[track].set(step, source ? source->drum[track][sourceFirst + offset] : 0);
            target.drumEvents[track].set(step, source ? source->drumEvents[track][sourceFirst + offset]
                                                      : StepEvent{});
        }
        const auto* sourceNotes = source ? source->melodyLane(track) : nullptr;
        if (sourceNotes)
            target.ensureMelodyLane(track).copyBarFrom(*sourceNotes, sourceFirst, first);
        else if (auto* lane = target.melodyLane(track))
            lane->clear(first, first + Steps);
    }
    if (source)
        target.copyBarFrom(*source, sourceFirst, first);
    else
        target.clear(first, first + Steps);
    return true;
}
} // namespace

std::shared_ptr<const Engine::EditContents> Engine::captureEdit(EditTarget target) {
    if (!validEditTarget(target))
        return {};
    auto contents = std::make_shared<EditContents>();
    std::scoped_lock lock(impl->mutex, impl->metadataMutex, impl->audioMutex);
    contents->target = target;
    contents->sequence = impl->state.sequences[target.sequence];
    const int program = contents->sequence.program;
    contents->program = impl->state.programs[program];
    switch (target.scope) {
        case EditScope::Kit:
            contents->pads.reserve(Pads);
            for (int pad = 0; pad < Pads; ++pad)
                contents->pads.push_back(impl->capturePad(pad, program));
            break;
        case EditScope::Pad:
            contents->pads.push_back(impl->capturePad(target.pad, program));
            break;
        case EditScope::Insert:
        case EditScope::Inserts: {
            Impl::BankPad pad;
            pad.edit = impl->banks[program][target.pad].edit;
            contents->pads.push_back(std::move(pad));
            break;
        }
        case EditScope::Macro:
            contents->macro = impl->state.performanceMacros[target.slot];
            contents->motion = impl->state.macroMotion[target.slot];
            for (int i = 0; i < Sequences; ++i)
                contents->macroLanes[i] = impl->state.sequences[i].macroAutomation[target.slot];
            for (int i = 0; i < 2; ++i)
                contents->macroScenes[i] = impl->state.performanceScenes[i].values[target.slot];
            break;
        default:
            break;
    }
    return contents;
}

bool Engine::applyEdit(EditTarget target, const EditContents* contents, std::string& error) {
    if (!validEditTarget(target) || (contents && target.scope != contents->target.scope)) {
        error = "Sélectionne une destination du même type que la copie.";
        return false;
    }
    const auto* source = contents ? &contents->sequence : nullptr;
    const auto origin = contents ? contents->target : target;
    std::vector<Impl::BankPad> incoming;
    if (target.scope == EditScope::Kit || target.scope == EditScope::Pad) {
        incoming.resize(target.scope == EditScope::Kit ? Pads : 1);
        for (size_t n = 0; n < incoming.size(); ++n) {
            auto& pad = incoming[n];
            if (contents) {
                const auto& original = contents->pads[n];
                pad.layers = original.layers;
                pad.edit = original.edit;
                pad.zone = original.zone;
            } else
                pad.edit.color = target.scope == EditScope::Kit ? int(n / 4) : target.pad / 4;
            pad.effects = std::make_unique<PadEffects>(pad.edit);
        }
    }
    if (target.scope == EditScope::Inserts || target.scope == EditScope::Insert) {
        int program;
        {
            std::lock_guard<std::mutex> lock(impl->mutex);
            program = impl->state.sequences[target.sequence].program;
        }
        auto edit = padEdit(target.pad, program);
        if (target.scope == EditScope::Inserts) {
            edit.inserts = contents ? contents->pads.front().edit.inserts : decltype(edit.inserts){};
            edit.insertsBypass = contents && contents->pads.front().edit.insertsBypass;
        } else
            edit.inserts[target.slot] =
                contents ? contents->pads.front().edit.inserts[origin.slot] : InsertState{};
        setEdit(target.pad, edit, program);
        std::lock_guard<std::mutex> lock(impl->mutex);
        auto& seq = impl->state.sequences[target.sequence];
        const int firstSlot = target.scope == EditScope::Insert ? target.slot : 0;
        const int lastSlot = target.scope == EditScope::Insert ? target.slot + 1 : InsertSlots;
        for (auto& lane : seq.effectAutomation)
            if (lane.pad == target.pad && lane.slot >= firstSlot && lane.slot < lastSlot)
                lane = {};
        if (source)
            for (const auto& lane : source->effectAutomation) {
                if (lane.pad != origin.pad || !lane.values.count() ||
                    (target.scope == EditScope::Insert && lane.slot != origin.slot))
                    continue;
                const auto free =
                    std::find_if(seq.effectAutomation.begin(), seq.effectAutomation.end(),
                                 [](const auto& item) { return item.pad < 0 || !item.values.count(); });
                if (free == seq.effectAutomation.end())
                    break;
                *free = lane;
                free->pad = target.pad;
                if (target.scope == EditScope::Insert)
                    free->slot = target.slot;
            }
        return true;
    }

    std::scoped_lock lock(impl->mutex, impl->metadataMutex, impl->audioMutex);
    auto& state = impl->state;
    auto& destination = state.sequences[target.sequence];
    int program = destination.program;
    if (target.scope == EditScope::Kit) {
        // A pasted kit belongs to this block even when the previous kit was shared.
        const bool shared = std::any_of(state.sequences.begin(), state.sequences.end(), [&](const auto& seq) {
            return &seq != &destination && seq.program == program;
        });
        const bool usedByAnotherTrack =
            std::any_of(state.sequences.begin(), state.sequences.end(), [&](const auto& seq) {
                return &seq != &destination &&
                       std::any_of(seq.tracks.begin(), seq.tracks.end(),
                                   [&](const auto& track) { return track.programOverride == program; });
            });
        if (shared || usedByAnotherTrack) {
            const auto free = std::find_if(state.programs.begin(), state.programs.end(),
                                           [](const auto& info) { return !info.used; });
            if (free == state.programs.end()) {
                error = "Aucun emplacement Program libre pour créer un kit indépendant.";
                return false;
            }
            program = int(free - state.programs.begin());
        }
        const int oldDestination = destination.program;
        auto settings = contents ? contents->program : ProgramInfo{};
        settings.used = true;
        settings.name = state.programs[oldDestination].name;
        state.programs[program] = std::move(settings);
        for (int pad = 0; pad < Pads; ++pad)
            impl->installEditedPad(program, pad, incoming[pad]);
        const auto name = destination.name;
        if (source)
            destination = *source;
        else
            destination = SequenceData{};
        if (source)
            for (auto& track : destination.tracks)
                if (track.programOverride == source->program)
                    track.programOverride = program;
        destination.name = name;
        destination.program = program;
        if (state.sequence == target.sequence && state.program != program) {
            impl->prepareProgram(program);
            impl->activatePreparedProgram();
        }
        if (state.queuedSequence == target.sequence) {
            impl->prepareProgram(program);
            state.queuedProgram = program;
        }
        impl->cancelMelodyEdits(target.sequence);
    } else if (target.scope == EditScope::Sequence) {
        const auto name = destination.name;
        if (source)
            destination = *source;
        else {
            destination.drum = {};
            destination.drumEvents = {};
            destination.clear(0, MaxSequenceSteps);
            destination.trackMelodies.clear();
            destination.audioRegions.clear();
            destination.trackAutomation = {};
            destination.effectAutomation = {};
        }
        destination.name = name;
        destination.program = program;
        impl->cancelMelodyEdits(target.sequence);
    } else if (target.scope == EditScope::Bar) {
        if (!changeBarEvents(destination, target.bar, source, origin.bar)) {
            error = "Choisis une mesure comprise dans le pattern.";
            return false;
        }
        impl->cancelMelodyEdits(target.sequence, target.bar * Steps, (target.bar + 1) * Steps);
    } else if (target.scope == EditScope::Track || target.scope == EditScope::Pad) {
        const int track = target.scope == EditScope::Pad ? target.pad : target.track;
        const int sourceTrack = target.scope == EditScope::Pad ? origin.pad : origin.track;
        if (target.scope == EditScope::Pad) {
            impl->installEditedPad(program, target.pad, incoming.front());
            destination.trackAutomation[track] =
                source ? source->trackAutomation[sourceTrack] : TrackAutomation{};
            copyTrackEffects(destination, target.pad, source, origin.pad);
        }
        replaceTrackNotes(destination, track, source, sourceTrack);
        impl->cancelMelodyEdits(target.sequence);
    } else if (target.scope == EditScope::Note) {
        const int to = target.bar * Steps + target.step, from = origin.bar * Steps + origin.step;
        if (!destination.activeStep(to)) {
            error = "Ce pas est hors de la mesure.";
            return false;
        }
        if (target.note >= 0) {
            auto& lane = destination.editMelody();
            lane.removeMelodyNote(to, target.note);
            if (source) {
                if (origin.note >= 0) {
                    if (const auto* event = source->editMelody().melodyEvent(from, origin.note))
                        lane.putMelodyNote(to, target.note, *event);
                } else if (source->drum[origin.track][from])
                    lane.putMelodyNote(to, target.note, source->drumEvents[origin.track][from]);
            }
        } else if (source && origin.note >= 0) {
            const auto* event = source->editMelody().melodyEvent(from, origin.note);
            destination.drum[target.track].set(to, event != nullptr);
            destination.drumEvents[target.track].set(to, event ? *event : StepEvent{});
        } else {
            destination.drum[target.track].set(to, source ? source->drum[origin.track][from] : 0);
            destination.drumEvents[target.track].set(to, source ? source->drumEvents[origin.track][from]
                                                                : StepEvent{});
        }
        impl->cancelMelodyEdits(target.sequence, to, to + 1);
    } else if (target.scope == EditScope::Macro) {
        state.performanceMacros[target.slot] = contents ? contents->macro : QLinkTarget{};
        state.macroMotion[target.slot] = contents ? contents->motion : MacroMotion{};
        for (int i = 0; i < Sequences; ++i)
            state.sequences[i].macroAutomation[target.slot] =
                contents ? contents->macroLanes[i] : AutomationPoints{};
        for (int i = 0; i < 2; ++i)
            state.performanceScenes[i].values[target.slot] = contents ? contents->macroScenes[i] : -1.;
        impl->macroPhase[target.slot] = 0.;
        impl->macroWasMoving[target.slot] = false;
    }
    if (target.sequence == state.sequence) {
        state.viewBar = std::min(state.viewBar, destination.bars - 1);
        if (impl->nextStep >= destination.bars * Steps)
            impl->nextStep = destination.firstPlaybackBar() * Steps;
        impl->earlyStep = -1;
        impl->timedCount = 0;
    }
    return true;
}

bool Engine::loadForSequence(int sequence, int pad, const std::string& path, std::string& error) {
    if (sequence < 0 || sequence >= Sequences || pad < 0 || pad >= Pads)
        return false;
    try {
        const auto state = snapshot();
        if (state.sequence == sequence && state.queuedProgram < 0)
            return load(pad, path, error, true);
        const int program = state.sequences[sequence].program;
        auto file = decode(path);
        Impl::BankPad incoming;
        {
            std::scoped_lock lock(impl->mutex, impl->metadataMutex, impl->audioMutex);
            incoming = impl->capturePad(pad, program);
        }
        auto& layer = incoming.layers[0];
        layer.file = file;
        layer.path = path;
        layer.loaded = true;
        layer.name = std::filesystem::u8path(path).stem().u8string();
        layer.duration = double(file->samples[0].size()) / Rate;
        layer.waveform.assign(320, 0.f);
        for (size_t i = 0; i < file->samples[0].size(); ++i) {
            const auto point = std::min<size_t>(319, i * 320 / file->samples[0].size());
            layer.waveform[point] = std::max(layer.waveform[point], std::abs(file->samples[0][i]));
        }
        double bpm = 0;
        if (detectLoopAndBpm(path, layer.duration, state.tempoAtBar(sequence, 0), bpm)) {
            incoming.edit.loopSync = true;
            incoming.edit.sourceBpm = bpm;
        }
        incoming.effects = std::make_unique<PadEffects>(incoming.edit);
        {
            std::scoped_lock lock(impl->mutex, impl->metadataMutex, impl->audioMutex);
            if (impl->state.sequences[sequence].program != program) {
                error = "Le Program du bloc a changé pendant le chargement.";
                return false;
            }
            impl->installEditedPad(program, pad, incoming);
        }
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

bool Engine::exportPadWav(int sequence, int pad, const std::string& path, std::string& error) {
    if (sequence < 0 || sequence >= Sequences || pad < 0 || pad >= Pads)
        return false;
    try {
        Impl::BankPad source;
        double tempo;
        std::unique_ptr<AudIO::Buffer<float>> scratch;
        {
            std::scoped_lock lock(impl->mutex, impl->metadataMutex, impl->audioMutex);
            source = impl->capturePad(pad, impl->state.sequences[sequence].program);
            tempo = impl->state.tempoAtBar(sequence, 0);
            scratch = std::make_unique<AudIO::Buffer<float>>(0, false, 2, true);
        }
        const auto layer = std::find_if(source.layers.begin(), source.layers.end(),
                                        [](const auto& slot) { return bool(slot.file); });
        if (layer == source.layers.end()) {
            error = "Le pad est vide.";
            return false;
        }
        PadPlayback voice;
        static_cast<AudIO::Object&>(voice).prepareToPlay(Rate, Block);
        voice.edit = source.edit;
        voice.effects = std::make_unique<PadEffects>(voice.edit);
        voice.projectTempo = tempo;
        voice.replaceFile(layer->file);
        voice.setTrackMix(1., voice.edit.pan);
        voice.resetMix();
        voice.trigger(0., 1., layer->reverse);
        AudioFile<float> rendered;
        rendered.setSampleRate(Rate);
        rendered.setAudioBufferSize(2, 0);
        // Keep the new WAV within the decoder's one-minute sample limit.
        int lastSound = 0;
        for (int frame = 0; frame + Block <= Rate * 60; frame += Block) {
            scratch->clearOutputs();
            const bool heard = voice.renderTransition(*scratch);
            if (heard)
                lastSound = frame + Block;
            if (!voice.isPlaying() && frame > lastSound + Rate / 4)
                break;
            for (int channel = 0; channel < 2; ++channel) {
                const auto* samples = scratch->getOutputBuffer(channel);
                rendered.samples[channel].insert(rendered.samples[channel].end(), samples, samples + Block);
            }
        }
        for (auto& channel : rendered.samples)
            channel.resize(std::max(Block, lastSound));
        {
            std::lock_guard<std::mutex> lock(impl->audioMutex);
            scratch.reset();
        }
        const auto destination = std::filesystem::u8path(path);
        writeSampleRevision(destination.parent_path().u8string(), source.layers[0].path, "pad", rendered,
                            destination);
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}
