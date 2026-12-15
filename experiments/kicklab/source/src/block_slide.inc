// SPDX-License-Identifier: AGPL-3.0-or-later
bool Engine::configureBlockSlide(BlockSlide slide) {
    if (slide.blocks[0] < 0 || slide.blocks[0] >= Groups || slide.blocks[1] < 0 ||
        slide.blocks[1] >= Groups || slide.blocks[0] == slide.blocks[1] || !std::isfinite(slide.position))
        return false;
    slide.position = std::clamp(slide.position, 0., 1.);
    std::unique_ptr<Impl::SlideDecks> decks;
    if (slide.enabled) {
        decks = std::make_unique<Impl::SlideDecks>();
        decks->mix = slide.position;
        // Both decks run the same sequencer against the transport phase. Build
        // their processors here and share decoded WAVs with the project's pads.
        for (int i = 0; i < 2; ++i) {
            const int sequence = slide.blocks[i];
            auto& deck = decks->deck[i];
            deck = std::make_unique<Engine>();
            auto& target = *deck->impl;
            auto& state = target.state;
            std::array<bool, Programs> required{};
            {
                std::scoped_lock lock(impl->mutex, impl->metadataMutex, impl->audioMutex);
                const auto& source = impl->state;
                state.sequences[sequence] = source.sequences[sequence];
                state.programs = source.programs;
                state.sequence = sequence;
                state.program = source.sequences[sequence].program;
                state.tempo = source.tempo;
                state.returns = source.returns;
                state.performanceMacros = source.performanceMacros;
                state.macroMotion = source.macroMotion;
                required[state.program] = true;
                for (const auto& track : state.sequences[sequence].tracks)
                    if (track.programOverride >= 0)
                        required[track.programOverride] = true;
                for (int program = 0; program < Programs; ++program)
                    if (required[program])
                        for (int pad = 0; pad < Pads; ++pad)
                            target.banks[program][pad] = impl->capturePad(pad, program);
            }
            target.offlineRender = true;
            for (int program = 0; program < Programs; ++program)
                if (required[program])
                    for (int pad = 0; pad < Pads; ++pad) {
                        auto& bank = target.banks[program][pad];
                        bank.effects = std::make_unique<PadEffects>(bank.edit);
                        if (program != state.program)
                            continue;
                        target.loaded[pad] = bank.layers[0].loaded;
                        auto& player = *target.players[pad];
                        player.replaceFile(std::move(bank.layers[0].file));
                        player.effects = std::move(bank.effects);
                        player.edit = state.edits[pad] = bank.edit;
                        player.resetMix();
                    }
            for (int bus = 0; bus < SendBuses; ++bus) {
                PadEdit edit;
                edit.inserts = state.returns[bus].inserts;
                if (state.returns[bus].active())
                    target.returns[bus].effects = std::make_unique<PadEffects>(edit);
            }
        }
    }
    {
        std::scoped_lock lock(impl->mutex, impl->audioMutex);
        impl->slideDecks.swap(decks);
        impl->state.blockSlide = slide;
        impl->slideResync = true;
    }
    return true;
}
bool Engine::setBlockSlidePosition(double position) {
    if (!std::isfinite(position))
        return false;
    std::lock_guard<std::mutex> lock(impl->mutex);
    if (!impl->slideDecks)
        return false;
    impl->state.blockSlide.position = std::clamp(position, 0., 1.);
    return true;
}
