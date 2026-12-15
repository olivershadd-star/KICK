// SPDX-License-Identifier: AGPL-3.0-or-later
// Region operations adapted from KICK Claude V1 sample_edit.inc.
namespace {
void writeLe32(unsigned char* bytes, uint32_t value) {
    for (unsigned i = 0; i < 4; ++i)
        bytes[i] = static_cast<unsigned char>(value >> (i * 8));
}

std::filesystem::path writeSampleRevision(const std::string& folder, const std::string& source,
                                          const char* suffix, const AudioFile<float>& audio,
                                          const std::filesystem::path& destination = {}) {
    static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559, "WAV requires IEEE-754 float");
    const auto directory = std::filesystem::absolute(std::filesystem::u8path(folder));
    std::filesystem::create_directories(directory);
    auto stem = std::filesystem::u8path(source).stem().u8string();
    if (stem.size() > 100)
        stem = "Sample";

    const size_t frames = audio.samples[0].size();
    const uint32_t dataSize = uint32_t(frames * 8);
    // Stereo float PCM at the engine rate, with an IEEE-float fact chunk.
    std::array<unsigned char, 56> header{};
    std::memcpy(header.data(), "RIFF", 4);
    writeLe32(header.data() + 4, 48 + dataSize);
    std::memcpy(header.data() + 8, "WAVEfmt ", 8);
    writeLe32(header.data() + 16, 16);
    header[20] = 3;
    header[22] = 2;
    writeLe32(header.data() + 24, Rate);
    writeLe32(header.data() + 28, Rate * 8);
    header[32] = 8;
    header[34] = 32;
    std::memcpy(header.data() + 36, "fact", 4);
    writeLe32(header.data() + 40, 4);
    writeLe32(header.data() + 44, uint32_t(frames));
    std::memcpy(header.data() + 48, "data", 4);
    writeLe32(header.data() + 52, dataSize);

    for (int index = 1; index <= 99999; ++index) {
        auto path = destination.empty() ? directory / std::filesystem::u8path(stem + "-" + suffix + "-" +
                                                                              std::to_string(index) + ".wav")
                                        : destination;
        // Exclusive creation keeps other copies and the source intact even
        // when two instances edit samples in the same library.
#ifdef _WIN32
        std::FILE* file = _wfopen(path.c_str(), L"wbx");
#else
        std::FILE* file = std::fopen(path.c_str(), "wbx");
#endif
        if (!file) {
            if (errno == EEXIST && destination.empty())
                continue;
            throw std::runtime_error("Impossible de créer le WAV dans le dossier Éditions.");
        }

        bool written = std::fwrite(header.data(), 1, header.size(), file) == header.size();
        constexpr size_t framesPerChunk = 1024;
        std::array<unsigned char, 8 * framesPerChunk> chunk;
        for (size_t start = 0; written && start < frames; start += framesPerChunk) {
            const size_t count = std::min(framesPerChunk, frames - start);
            for (size_t frame = 0; frame < count; ++frame) {
                for (size_t channel = 0; channel < 2; ++channel) {
                    uint32_t bits = 0;
                    std::memcpy(&bits, &audio.samples[channel][start + frame], sizeof(bits));
                    writeLe32(chunk.data() + 8 * frame + 4 * channel, bits);
                }
            }
            written = std::fwrite(chunk.data(), 8, count, file) == count;
        }
        if (std::fclose(file) == 0 && written)
            return path;
        std::error_code ignored;
        std::filesystem::remove(path, ignored);
        throw std::runtime_error("Écriture incomplète du WAV édité.");
    }
    throw std::runtime_error("Trop de versions de ce sample dans le dossier Éditions.");
}

// Waveform-similarity overlap-add. Select the same source position for
// both channels to keep their phase relationship. Runs on the command
// thread, with no change to voice playback or the audio callback.
void stretchSampleRegion(AudioFile<float>& audio, int first, int length, int targetLength) {
    constexpr int overlap = Rate / 50;
    constexpr int search = Rate / 100;
    if (length < 2 * overlap || targetLength < 2 * overlap)
        throw std::runtime_error("Il faut une région d’au moins 40 ms avant et après l’étirement.");

    std::array<std::vector<float>, 2> result;
    for (int channel = 0; channel < 2; ++channel) {
        result[channel].resize(targetLength);
        std::copy_n(audio.samples[channel].begin() + first, 2 * overlap, result[channel].begin());
    }
    const double ratio = double(length) / targetLength;
    for (int position = overlap; position + overlap < targetLength; position += overlap) {
        const int count = std::min(overlap * 2, targetLength - position);
        const int lastSource = length - count;
        const int nominal = std::min(lastSource, int(std::lround(position * ratio)));
        int best = nominal;
        auto similarity = [&](int source) {
            double product = 0, sourceEnergy = 0, targetEnergy = 0;
            for (int channel = 0; channel < 2; ++channel) {
                for (int frame = 0; frame < overlap; frame += 8) {
                    const float a = audio.samples[channel][first + source + frame];
                    const float b = result[channel][position + frame];
                    product += a * b;
                    sourceEnergy += a * a;
                    targetEnergy += b * b;
                }
            }
            return product / std::sqrt(std::max(1e-18, sourceEnergy * targetEnergy)) -
                   .015 * std::abs(source - nominal) / search;
        };
        double score = similarity(best);
        for (int source = std::max(0, nominal - search); source <= std::min(lastSource, nominal + search);
             source += 8) {
            const double match = similarity(source);
            if (match > score) {
                best = source;
                score = match;
            }
        }
        for (int channel = 0; channel < 2; ++channel) {
            for (int frame = 0; frame < count; ++frame) {
                const float source = audio.samples[channel][first + best + frame];
                auto& output = result[channel][position + frame];
                if (frame < overlap) {
                    const float mix = float(frame) / overlap;
                    output = output * (1.f - mix) + source * mix;
                } else
                    output = source;
            }
        }
    }
    for (int channel = 0; channel < 2; ++channel)
        audio.samples[channel] = std::move(result[channel]);
}
} // namespace

bool Engine::editSample(int pad, SampleEditAction action, const std::string& folder, std::string& error) {
    if (pad < 0 || pad >= Pads) {
        error = "Pad invalide.";
        return false;
    }
    std::filesystem::path output;
    try {
        Impl::SampleReplacement target{0, pad, 0};
        double sourceBpm = 0, tempo = 0;
        {
            std::lock_guard<std::mutex> lock(impl->mutex);
            target.program = impl->state.program;
            const auto& bank = impl->banks[target.program][pad];
            if (!bank.layers[0].loaded) {
                error = "Charge un WAV dans la couche principale du pad.";
                return false;
            }
            target.expectedSource = bank.layers[0].path;
            target.region = {bank.edit.start, bank.edit.end};
            sourceBpm = bank.edit.sourceBpm;
            const auto& state = impl->state;
            tempo = state.tempoAtBar(state.sequence, state.playing ? state.playBar : state.viewBar);
        }
        target.undo = Impl::SampleUndo{target.expectedSource, target.region};

        // Decode and process on the command thread, outside the render lock.
        auto audio = decode(target.expectedSource);
        const int frames = audio->getNumSamplesPerChannel();
        const int first = std::min(frames - 1, int(target.region.start * frames));
        const int end = std::clamp(int(std::ceil(target.region.end * frames)), first + 1, frames);
        const int length = end - first;
        const char* suffix = nullptr;
        switch (action) {
            case SampleEditAction::KeepRegion:
                suffix = "selection";
                for (auto& samples : audio->samples)
                    samples = std::vector<float>(samples.begin() + first, samples.begin() + end);
                target.region = {};
                break;
            case SampleEditAction::Reverse:
                suffix = "inverse";
                for (auto& samples : audio->samples)
                    std::reverse(samples.begin() + first, samples.begin() + end);
                break;
            case SampleEditAction::FadeIn:
            case SampleEditAction::FadeOut:
                suffix = action == SampleEditAction::FadeIn ? "fondu-in" : "fondu-out";
                for (auto& samples : audio->samples) {
                    for (int i = 0; i < length; ++i) {
                        const int ramp = action == SampleEditAction::FadeIn ? i : length - 1 - i;
                        samples[first + i] *= float(ramp) / std::max(1, length - 1);
                    }
                }
                break;
            case SampleEditAction::DeleteRegion:
                if (length == frames) {
                    error = "La suppression laisserait un WAV vide.";
                    return false;
                }
                suffix = "suppression";
                for (auto& samples : audio->samples)
                    samples.erase(samples.begin() + first, samples.begin() + end);
                target.region = {};
                break;
            case SampleEditAction::Silence:
                suffix = "silence";
                for (auto& samples : audio->samples)
                    std::fill(samples.begin() + first, samples.begin() + end, 0.f);
                break;
            case SampleEditAction::Normalize: {
                suffix = "normalise";
                float peak = 0;
                for (const auto& samples : audio->samples)
                    for (int frame = first; frame < end; ++frame)
                        peak = std::max(peak, std::abs(samples[frame]));
                if (peak <= 1e-8f) {
                    error = "La région sélectionnée est silencieuse.";
                    return false;
                }
                for (auto& samples : audio->samples)
                    for (int frame = first; frame < end; ++frame)
                        samples[frame] *= .99f / peak;
                break;
            }
            case SampleEditAction::StereoToMono:
                suffix = "mono";
                // The WAV stays stereo for the sampler. Both selected channels
                // receive the same mono sum without adding 6 dB.
                for (int frame = first; frame < end; ++frame) {
                    const float mono = .5f * (audio->samples[0][frame] + audio->samples[1][frame]);
                    audio->samples[0][frame] = audio->samples[1][frame] = mono;
                }
                break;
            case SampleEditAction::StretchToTempo: {
                suffix = "tempo";
                const int outputFrames = int(std::lround(length * sourceBpm / tempo));
                if (length > Rate * 60 || outputFrames > Rate * 60) {
                    error = "L’étirement est limité aux régions de 60 secondes.";
                    return false;
                }
                if (outputFrames == length) {
                    error = "La région est déjà au tempo demandé.";
                    return false;
                }
                stretchSampleRegion(*audio, first, length, outputFrames);
                target.undo->sourceBpm = sourceBpm;
                target.region = {};
                target.detectedBpm = tempo;
                break;
            }
            default:
                error = "Action d'édition invalide.";
                return false;
        }
        const auto outputName = target.detectedBpm
                                    ? "KICK-" + std::to_string(std::lround(*target.detectedBpm)) + "BPM-" +
                                          std::filesystem::u8path(target.expectedSource).filename().u8string()
                                    : target.expectedSource;
        output = writeSampleRevision(folder, outputName, suffix, *audio);
        if (impl->installSample(std::move(target), output.u8string(), std::move(audio), error))
            return true;
    } catch (const std::exception& exception) {
        error = exception.what();
    }
    if (!output.empty()) {
        std::error_code ignored;
        std::filesystem::remove(output, ignored);
    }
    return false;
}

bool Engine::armLoopCapture(int bars, bool overdub, std::string& error) {
    if (bars < 1 || bars > MaxCaptureBars) {
        error = "Choisis de une à seize mesures.";
        return false;
    }
    const auto state = snapshot();
    const auto& sequence = state.sequences[state.sequence];
    const int start = sequence.firstPlaybackBar(state.songPlaying);
    const int end = sequence.endPlaybackBar(state.songPlaying);
    const int first = state.step < 0 || state.playBar + 1 >= end ? start : std::max(start, state.playBar + 1);
    double length = 0;
    const double firstTempo = state.tempoAtBar(state.sequence, first);
    bool constant = true;
    for (int measure = 0; measure < bars; ++measure) {
        const int bar = start + (first - start + measure) % (end - start);
        length += state.barFrames(state.sequence, bar);
        constant = constant && state.tempoAtBar(state.sequence, bar) == firstTempo;
    }
    const int frames = int(std::lround(length));
    const int tempo = constant ? int(std::lround(firstTempo)) : 0;
    std::vector<float> audio;
    try {
        audio.resize(size_t(frames) * 2);
    } catch (const std::bad_alloc&) {
        error = "Mémoire insuffisante pour cette prise.";
        return false;
    }
    std::lock_guard<std::mutex> lock(impl->mutex);
    if (impl->capture.state == LoopCaptureState::Armed ||
        impl->capture.state == LoopCaptureState::Recording) {
        error = "Une capture est déjà en cours.";
        return false;
    }
    impl->commitLoopCapture();
    if (overdub) {
        if (impl->loopTake.audio.empty()) {
            error = "Enregistre une boucle avant l’overdub.";
            return false;
        }
        if (!tempo || tempo != impl->loopTake.tempo || audio.size() != impl->loopTake.audio.size()) {
            error = "L’overdub demande une prise au même tempo constant et de la même durée.";
            return false;
        }
    }
    impl->loopInProgress = {std::move(audio), tempo};
    impl->capture = {LoopCaptureState::Armed, 0, frames};
    impl->captureOverdub = overdub;
    return true;
}

void Engine::cancelLoopCapture() {
    std::lock_guard<std::mutex> lock(impl->mutex);
    if (impl->capture.state == LoopCaptureState::Armed ||
        impl->capture.state == LoopCaptureState::Recording) {
        impl->loopInProgress = {};
        impl->setCompletedLoopInfo();
    } else
        impl->resetLoopCapture();
}
void Engine::clearLoopCapture() {
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->resetLoopCapture();
}
bool Engine::stepLoopHistory(bool redo) {
    std::lock_guard<std::mutex> lock(impl->mutex);
    if (impl->capture.state == LoopCaptureState::Armed || impl->capture.state == LoopCaptureState::Recording)
        return false;
    impl->commitLoopCapture();
    auto& from = redo ? impl->loopRedo : impl->loopUndo;
    auto& to = redo ? impl->loopUndo : impl->loopRedo;
    if (from.empty())
        return false;
    impl->pushLoopHistory(to, std::move(impl->loopTake));
    impl->loopTake = std::move(from.back());
    from.pop_back();
    impl->setCompletedLoopInfo();
    return true;
}

LoopCaptureInfo Engine::loopCaptureInfo() {
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->commitLoopCapture();
    auto info = impl->capture;
    if (info.state != LoopCaptureState::Armed && info.state != LoopCaptureState::Recording) {
        info.canUndo = !impl->loopUndo.empty();
        info.canRedo = !impl->loopRedo.empty();
    }
    return info;
}

std::string Engine::saveInputCapture(const std::vector<int16_t>& samples, int channels,
                                     const std::string& folder, std::string& error) {
    if ((channels != 1 && channels != 2) || samples.empty() || samples.size() % channels ||
        samples.size() / channels > Rate * 60) {
        error = "La prise audio est vide ou invalide.";
        return {};
    }
    try {
        const int frames = int(samples.size() / channels);
        AudioFile<float> audio;
        audio.setAudioBufferSize(2, frames);
        audio.setSampleRate(Rate);
        for (int frame = 0; frame < frames; ++frame) {
            audio.samples[0][frame] = samples[frame * channels] / 32768.f;
            audio.samples[1][frame] = samples[frame * channels + channels - 1] / 32768.f;
        }
        return writeSampleRevision(folder, "KICK-Entree", "prise", audio).u8string();
    } catch (const std::exception& exception) {
        error = exception.what();
        return {};
    }
}

std::string Engine::saveLoopCapture(const std::string& folder, bool reverse, std::string& error) {
    std::vector<float> capture;
    int tempo = 0;
    {
        std::lock_guard<std::mutex> lock(impl->mutex);
        if (impl->capture.state != LoopCaptureState::Ready) {
            error = "La prise n’est pas encore prête.";
            return {};
        }
        impl->commitLoopCapture();
        capture = impl->loopTake.audio;
        tempo = impl->loopTake.tempo;
    }
    try {
        const int frames = int(capture.size() / 2);
        AudioFile<float> audio;
        audio.setAudioBufferSize(2, frames);
        audio.setSampleRate(Rate);
        for (int i = 0; i < frames; ++i) {
            const int source = (reverse ? frames - 1 - i : i) * 2;
            audio.samples[0][i] = capture[source];
            audio.samples[1][i] = capture[source + 1];
        }
        const auto name = tempo ? "KICK-Loop-" + std::to_string(tempo) + "BPM" : "KICK-Song";
        return writeSampleRevision(folder, name, reverse ? "inverse" : "prise", audio).u8string();
    } catch (const std::exception& exception) {
        error = exception.what();
        return {};
    }
}

bool Engine::splitSampleRegion(int pad, int slices, const std::string& folder, std::string& error) {
    return splitSampleRegion(pad, SampleSplitMode::Equal, slices, folder, error) > 0;
}

int Engine::splitSampleRegion(int pad, SampleSplitMode mode, int setting, const std::string& folder,
                              std::string& error) {
    return createSampleSlices(pad, mode, setting, folder, nullptr, error);
}

int Engine::assignSampleSlices(int pad, SampleSplitMode mode, int setting, const std::string& folder,
                               int& program, std::string& error) {
    program = -1;
    return createSampleSlices(pad, mode, setting, folder, &program, error);
}
int Engine::splitSampleAtMarkers(int pad, const std::vector<double>& markers, const std::string& folder,
                                 int* program, std::string& error) {
    if (program)
        *program = -1;
    return createSampleSlices(pad, SampleSplitMode::Equal, 0, folder, program, error, &markers);
}

int Engine::createSampleSlices(int pad, SampleSplitMode mode, int setting, const std::string& folder,
                               int* program, std::string& error, const std::vector<double>* markers) {
    if (pad < 0 || pad >= Pads) {
        error = "Pad invalide.";
        return 0;
    }
    std::vector<std::filesystem::path> outputs;
    try {
        PadEdit edit;
        std::string source;
        int sourceProgram = -1;
        {
            std::lock_guard<std::mutex> lock(impl->mutex);
            sourceProgram = impl->state.program;
            const auto& bank = impl->banks[sourceProgram][pad];
            source = bank.layers[0].path;
            edit = bank.edit;
            if (program && std::all_of(impl->state.programs.begin(), impl->state.programs.end(),
                                       [](const auto& candidate) { return candidate.used; })) {
                error = "Aucun emplacement libre dans Program Manager.";
                return 0;
            }
        }
        if (source.empty()) {
            error = "Charge un WAV sur ce pad.";
            return 0;
        }
        const auto audio = decode(source);
        const int frames = audio->getNumSamplesPerChannel();
        const int first = std::min(frames - 1, int(edit.start * frames));
        const int end = std::clamp(int(std::ceil(edit.end * frames)), first + 1, frames);
        std::vector<int> boundaries{first};
        if (markers) {
            if (markers->size() > 255) {
                error = "Utilise au maximum 255 marqueurs.";
                return 0;
            }
            for (double marker : *markers) {
                if (!std::isfinite(marker) || marker <= edit.start || marker >= edit.end) {
                    error = "Les marqueurs doivent rester entre le début et la fin de la région.";
                    return 0;
                }
                const int cut = int(std::lround(marker * frames));
                if (cut <= boundaries.back() || cut >= end) {
                    error = "Deux coupes sont trop rapprochées ou dans le mauvais ordre.";
                    return 0;
                }
                boundaries.push_back(cut);
            }
        } else if (mode == SampleSplitMode::Equal && setting >= 2 && setting <= 16) {
            if (end - first < setting) {
                error = "La région est trop courte pour ce nombre de tranches.";
                return 0;
            }
            for (int slice = 1; slice < setting; ++slice)
                boundaries.push_back(first + int(int64_t(end - first) * slice / setting));
        } else if (mode == SampleSplitMode::Beat && (setting == 4 || setting == 8 || setting == 16)) {
            const double interval = 4. * Rate * 60. / edit.sourceBpm / setting;
            for (int slice = 1; first + std::lround(slice * interval) < end; ++slice) {
                if (slice >= 256) {
                    error = "Réduis la région à 256 tranches maximum.";
                    return 0;
                }
                boundaries.push_back(first + int(std::lround(slice * interval)));
            }
        } else if (mode == SampleSplitMode::Threshold && setting >= 1 && setting <= 60) {
            const float threshold = std::pow(10.f, -setting / 20.f);
            const int minSlice = Rate / 20;
            bool above = false;
            float envelope = 0;
            for (int frame = first; frame < end; ++frame) {
                const float peak =
                    std::max(std::abs(audio->samples[0][frame]), std::abs(audio->samples[1][frame]));
                envelope = std::max(peak, envelope * .9974f);
                if (envelope < threshold * .5f)
                    above = false;
                if (above || envelope < threshold)
                    continue;
                above = true;
                if (frame - boundaries.back() < minSlice || end - frame < minSlice)
                    continue;
                if (boundaries.size() >= 256) {
                    error = "Réduis la région à 256 tranches maximum.";
                    return 0;
                }
                boundaries.push_back(frame);
            }
        } else {
            error = "Réglage de découpe invalide.";
            return 0;
        }
        if (boundaries.size() < 2) {
            error = "Aucune coupe trouvée dans la région.";
            return 0;
        }
        boundaries.push_back(end);
        if (program && boundaries.size() - 1 > Pads) {
            error = "Ce découpage dépasse seize pads. Resserre la région ou utilise l’export WAV.";
            return 0;
        }
        std::array<Impl::BankPad, Pads> chopped;
        if (program)
            for (int index = 0; index < Pads; ++index)
                chopped[index].edit.color = (index / 4) % 4;
        outputs.reserve(boundaries.size() - 1);
        for (size_t slice = 0; slice + 1 < boundaries.size(); ++slice) {
            const int start = boundaries[slice], stop = boundaries[slice + 1];
            AudioFile<float> fragment;
            fragment.setAudioBufferSize(2, stop - start);
            fragment.setSampleRate(Rate);
            for (int channel = 0; channel < 2; ++channel)
                std::copy(audio->samples[channel].begin() + start, audio->samples[channel].begin() + stop,
                          fragment.samples[channel].begin());
            const std::string suffix =
                "tranche-" + std::string(slice < 9 ? "0" : "") + std::to_string(slice + 1);
            outputs.push_back(writeSampleRevision(folder, source, suffix.c_str(), fragment));
            if (program) {
                auto& layer = chopped[slice].layers[0];
                layer.path = outputs.back().u8string();
                layer.name = outputs.back().stem().u8string();
                layer.duration = double(stop - start) / Rate;
                layer.loaded = true;
                layer.waveform.assign(320, 0.f);
                for (int frame = 0; frame < stop - start; ++frame) {
                    const size_t point = size_t(frame) * layer.waveform.size() / (stop - start);
                    layer.waveform[point] =
                        std::max(layer.waveform[point], std::abs(fragment.samples[0][frame]));
                }
                layer.file = std::make_shared<AudioFile<float>>(std::move(fragment));
            }
        }
        if (program) {
            std::scoped_lock lock(impl->mutex, impl->metadataMutex);
            const auto& original = impl->banks[sourceProgram][pad];
            if (impl->state.program != sourceProgram || original.layers[0].path != source ||
                original.edit.start != edit.start || original.edit.end != edit.end ||
                original.edit.sourceBpm != edit.sourceBpm)
                throw std::runtime_error("Le sample ou ses marqueurs ont changé pendant le découpage.");
            auto& programs = impl->state.programs;
            const auto free = std::find_if(programs.begin(), programs.end(),
                                           [](const auto& candidate) { return !candidate.used; });
            if (free == programs.end())
                throw std::runtime_error("Aucun emplacement libre dans Program Manager.");
            const int index = int(free - programs.begin());
            ProgramInfo info{"Tranches " + std::to_string(index + 1), ProgramType::Drum, true};
            impl->banks[index] = std::move(chopped);
            *free = std::move(info);
            *program = index;
        }
        return int(outputs.size());
    } catch (const std::exception& exception) {
        for (const auto& path : outputs) {
            std::error_code ignored;
            std::filesystem::remove(path, ignored);
        }
        error = exception.what();
        return 0;
    }
}

bool Engine::canUndoSampleEdit(int pad) {
    if (pad < 0 || pad >= Pads)
        return false;
    std::lock_guard<std::mutex> lock(impl->mutex);
    return impl->banks[impl->state.program][pad].sampleUndo.has_value();
}

bool Engine::undoSampleEdit(int pad, std::string& error) {
    if (pad < 0 || pad >= Pads) {
        error = "Pad invalide.";
        return false;
    }
    try {
        Impl::SampleReplacement target{0, pad, 0};
        std::string previousPath;
        {
            std::lock_guard<std::mutex> lock(impl->mutex);
            target.program = impl->state.program;
            const auto& bank = impl->banks[target.program][pad];
            if (!bank.sampleUndo) {
                error = "Aucune édition de ce pad à annuler.";
                return false;
            }
            target.expectedSource = bank.layers[0].path;
            previousPath = bank.sampleUndo->path;
            target.region = bank.sampleUndo->region;
            target.detectedBpm = bank.sampleUndo->sourceBpm;
        }
        auto audio = decode(previousPath);
        return impl->installSample(std::move(target), previousPath, std::move(audio), error);
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}
