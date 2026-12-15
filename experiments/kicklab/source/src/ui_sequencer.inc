// SPDX-License-Identifier: AGPL-3.0-or-later
// STEP / SÉQ / PATTERN / SONG : séquenceur, Events, List Edit, boucle, métronome, tempo, Variation.
// Fichier inclus dans la classe App de windows.cpp (fonctions membres uniquement).

Box surfaceSongActionBox(int display, int action) const {
    return {surfaceX(display) + 14 + action * 132, SurfaceY + 46, 124, 32};
}

Box surfaceSongRowBox(int display, int row) const {
    return {surfaceX(display) + 14, SurfaceY + 94 + row * 43, SurfaceContentWidth, 36};
}

Box sequencerPanelBox() const {
    return {778, 466, 456, 368};
}

Box sequencerPreviousBarBox() const {
    return {938, 476, 26, 28};
}

Box sequencerNextBarBox() const {
    return {1038, 476, 26, 28};
}

Box sequencerBarLabelBox() const {
    return {968, 476, 66, 28};
}

Box sequencerLengthBox(int bars) const {
    return {1072 + (bars - 1) * 25, 476, 22, 28};
}

Box sequencerCustomLengthBox() const {
    return {1174, 476, 52, 28};
}

Box sequencerRowLabelBox(int row) const {
    return {788, 516 + row * 19, 72, 17};
}

Box sequencerCellBox(int row, int step) const {
    return {864 + step * 22, 517 + row * 19, 18, 14};
}

void showSurfaceTempo(int display) {
    display = std::clamp(display, 0, 1);
    surface.bindDisplay(display, lab::DisplayModule::Tempo);
    surface.focusDisplay(display);
    status = L"Tempo — P1 et P2 règlent le BPM · P3 choisit Projet ou Séquence.";
}

std::wstring timeSignatureName(const lab::TimeSignature& meter) const {
    return number(meter.numerator) + L"/" + number(meter.denominator);
}

Box surfaceTempoScopeBox(int display) const {
    const auto box = surfaceDisplayBox(display);
    return {box.x + box.w / 2 - 101, box.y + 215, 202, 34};
}

Box surfaceTempoPageBox(int display) const {
    const auto box = surfaceDisplayBox(display);
    return {box.x + box.w / 2 - 101, box.y + 253, 202, 29};
}

void setBarTimingRatio(int knob, double ratio) {
    const auto snapshot = engine.snapshot();
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    if (knob == 0) {
        selectStepBar(int(std::lround(ratio * (sequence.bars - 1))));
        return;
    }
    if (knob == 1)
        engine.setBarTempo(snapshot.viewBar, std::round((40. + ratio * 200.) * 10.) / 10.);
    if (knob == 2)
        engine.setTimeSignature(int(std::lround(ratio * (lab::TimeSignatures.size() - 1))));
    if (knob == 3)
        engine.setBarTempo(snapshot.viewBar,
                           ratio >= .5 ? snapshot.tempoAtBar(snapshot.sequence, snapshot.viewBar) : 0.);
    markProjectDirty();
}

void turnBarTiming(int knob, int delta) {
    const auto snapshot = engine.snapshot();
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    if (knob == 0) {
        selectStepBar(snapshot.viewBar + delta);
        return;
    }
    if (knob == 1)
        engine.setBarTempo(
            snapshot.viewBar,
            std::clamp(snapshot.tempoAtBar(snapshot.sequence, snapshot.viewBar) + delta, 40., 240.));
    if (knob == 2)
        engine.setTimeSignature(
            std::clamp(sequence.signature + delta, 0, int(lab::TimeSignatures.size()) - 1));
    if (knob == 3)
        engine.setBarTempo(snapshot.viewBar,
                           delta > 0 ? snapshot.tempoAtBar(snapshot.sequence, snapshot.viewBar) : 0.);
    markProjectDirty();
}

void enterStepMode() {
    const auto snapshot = engine.snapshot();
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    const bool fromKeyboard = melodicPadMode() && sequence.mode != lab::PerformanceMode::Drum;
    if (!fromKeyboard && padMode != 3)
        stepTrack = selected;
    tab = 0;
    stepEditScope = lab::EditScope::Track;
    padMode = 3;
    for (int display = 0; display < 2; ++display)
        surface.bindDisplay(display, lab::DisplayModule::Sequencer, 0, 0, display);
    const auto current = engine.snapshot();
    const auto mode = current.sequences[current.sequence].mode;
    if (current.sequences[current.sequence].mode != sequence.mode)
        markProjectDirty();
    status = mode == lab::PerformanceMode::Drum
                 ? L"Step — les 16 pads éditent la piste du pad " + padName(stepTrack) + L"."
                 : L"Step mélodique — les 16 pads éditent la note " +
                       noteName(lab::sequencerNote(snapshot.sequences[snapshot.sequence], stepTrack)) + L".";
}

void selectStepBar(int bar) {
    stepFollow = false;
    const auto snapshot = workspaceSnapshot();
    const int maximum = std::max(0, snapshot.sequences[snapshot.sequence].bars - 1);
    bar = std::clamp(bar, 0, maximum);
    editMeasure = bar;
    stepEditScope = lab::EditScope::Bar;
    if (engine.snapshot().sequence == snapshot.sequence)
        engine.setViewBar(bar);
    paintSnapshotDirty = true;
    status = L"Step · mesure " + number(bar + 1) + L" / " + number(maximum + 1);
}

void selectStepTrack(int track) {
    track = std::clamp(track, 0, lab::Pads - 1);
    selectTrack(track);
    stepEditScope = lab::EditScope::Track;
    const auto snapshot = workspaceSnapshot();
    if (snapshot.sequences[snapshot.sequence].mode == lab::PerformanceMode::Drum)
        selectPad(track);
    status = L"Step — piste " + number(track + 1) + L" · mesure " + number(snapshot.viewBar + 1) + L".";
}

void changeSequenceLength(int bars) {
    engine.setSequenceBars(bars, selectedSequence());
    markProjectDirty();
    status = L"Longueur du pattern · " + number(std::clamp(bars, 1, lab::MaxBars)) + L" mesure(s).";
}

void chooseSequenceLength(int current) {
    const int count = chooseMeasureNumber(L"Longueur du pattern · 1 à 100 mesures", current, lab::MaxBars);
    if (count)
        changeSequenceLength(count);
}

void chooseSequenceBar(int bar, int length) {
    const int chosen = chooseMeasureNumber(L"Aller à la mesure", bar + 1, length);
    if (chosen)
        selectStepBar(chosen - 1);
}

void copyCurrentBar() {
    const auto snapshot = engine.snapshot();
    copiedBarSequence = snapshot.sequence;
    copiedBar = snapshot.viewBar;
    status = L"Mesure " + number(copiedBar + 1) + L" du pattern " + number(copiedBarSequence + 1) +
             L" copiée (16 pistes + Events).";
}

void pasteCurrentBar() {
    const auto snapshot = engine.snapshot();
    if (copiedBarSequence < 0 ||
        !engine.copyBar(copiedBarSequence, copiedBar, snapshot.sequence, snapshot.viewBar)) {
        status = L"Aucune mesure valide à coller.";
        return;
    }
    markProjectDirty();
    status = L"Mesure collée vers " + number(snapshot.viewBar + 1) + L" · notes et Events conservés.";
}

void duplicateCurrentBar() {
    const auto snapshot = engine.snapshot();
    const int destination = snapshot.viewBar + 1;
    if (destination >= lab::MaxBars) {
        status = L"La dernière mesure ne peut pas être dupliquée au-delà de " + number(lab::MaxBars) + L".";
        return;
    }
    if (engine.copyBar(snapshot.sequence, snapshot.viewBar, snapshot.sequence, destination)) {
        engine.setSequenceBars(std::max(snapshot.sequences[snapshot.sequence].bars, destination + 1));
        selectStepBar(destination);
        markProjectDirty();
        status = L"Mesure dupliquée vers " + number(destination + 1) + L".";
    }
}

void clearCurrentBar() {
    const auto snapshot = engine.snapshot();
    if (engine.clearBar(snapshot.sequence, snapshot.viewBar)) {
        markProjectDirty();
        status = L"Mesure " + number(snapshot.viewBar + 1) + L" effacée sur les 16 pistes.";
    }
}

void showSurfaceNextSequence(int display) {
    display = std::clamp(display, 0, 1);
    surface.bindDisplay(display, lab::DisplayModule::NextSequence);
    surface.focusDisplay(display);
    status = L"Next Sequence — les pads 1 à 16 sélectionnent ou mettent en attente une séquence.";
}

void showSurfaceSong(int display) {
    surface.openSection(lab::DisplayModule::Song, lab::DisplayModule::Song, display);
    auto snapshot = engine.snapshot();
    songSelected = std::clamp(songSelected, 0, std::max(0, snapshot.songLength - 1));
    status = L"Song Editor — choisis une séquence avec les pads, règle Repeat puis ajoute-la.";
}

void showVariation() {
    const auto snapshot = engine.snapshot();
    variationSource = snapshot.sequence;
    variationDestination = (variationSource + 1) % lab::Sequences;
    variationFills = 1;
    openPerformancePage(lab::DisplayModule::Variation);
    status =
        L"VARIATION · P1 choisit la destination, P2 la piste, P3 le nombre d'ajouts. GÉNÉRER préserve la source.";
}

void generateVariation() {
    if (variationDestination == variationSource) {
        status = L"VARIATION · choisis une destination différente de la source.";
        return;
    }
    const auto snapshot = engine.snapshot();
    if (snapshot.sequences[variationSource].mode != lab::PerformanceMode::Drum) {
        status = L"VARIATION · sélectionne un pattern en mode Drum.";
        return;
    }
    const auto message = L"Remplacer le pattern " + number(variationDestination + 1) +
                         L" par une variation du pattern " + number(variationSource + 1) + L" ?";
    if (MessageBoxW(window, message.c_str(), L"Créer une variation",
                    MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) != IDYES)
        return;
    if (!engine.createDrumVariation(variationSource, variationDestination, stepTrack, variationFills,
                                    GetTickCount())) {
        status = L"VARIATION · destination en cours de lecture ou aucun contretemps libre sur la piste.";
        return;
    }
    markProjectDirty();
    status = L"Variation enregistrée dans le pattern " + number(variationDestination + 1) +
             L" · sélectionne-le pour écouter.";
}

Box surfaceStepCell(int display, int step) const {
    return {surfaceX(display) + 14 + (step % 8) * 65, SurfaceY + 58 + (step / 8) * 82, 59, 70};
}

lab::DisplayBinding stepEventBinding() const {
    return {lab::DisplayModule::Sequencer, stepTrack, eventStep, 0, false};
}

void showSurfaceMetronome() {
    openPerformancePage(lab::DisplayModule::Metronome);
    status = L"Métronome · mode, subdivision, niveau et décompte d’enregistrement.";
}

double metronomeRatio(const lab::MetronomeSettings& settings, int knob) const {
    const auto position = std::find(MetronomeDivisions.begin(), MetronomeDivisions.end(), settings.division) -
                          MetronomeDivisions.begin();
    return std::array<double, 4>{int(settings.mode) / 3., position / 4., settings.level,
                                 settings.countInBars * .5}[knob];
}

void setMetronomeRatio(int knob, double ratio) {
    auto settings = engine.snapshot().metronome;
    ratio = std::clamp(ratio, 0., 1.);
    if (knob == 0)
        settings.mode = lab::MetronomeMode(std::lround(3. * ratio));
    else if (knob == 1)
        settings.division = MetronomeDivisions[std::lround(4. * ratio)];
    else if (knob == 2)
        settings.level = ratio;
    else
        settings.countInBars = int(std::lround(2. * ratio));
    engine.setMetronome(settings);
    markProjectDirty();
}

void showSurfaceLoopPoints() {
    openPerformancePage(lab::DisplayModule::LoopPoints);
    status = L"Boucle du pattern · choisis les mesures de début et de fin.";
}

double loopPointRatio(const lab::Snapshot& snapshot, int knob) const {
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    const int range = std::max(1, sequence.bars - 1);
    return std::array<double, 4>{sequence.firstPlaybackBar() / double(range),
                                 (sequence.endPlaybackBar() - 1) / double(range),
                                 snapshot.viewBar / double(range), 0.}[knob];
}

void setLoopPoint(int control, int bar) {
    const auto snapshot = engine.snapshot();
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    bar = std::clamp(bar, 0, sequence.bars - 1);
    int first = sequence.firstPlaybackBar(), end = sequence.endPlaybackBar();
    if (control == 0) {
        first = bar;
        end = std::max(end, first + 1);
    } else if (control == 1) {
        end = bar + 1;
        first = std::min(first, end - 1);
    } else if (control == 2) {
        selectStepBar(bar);
        return;
    } else
        return;
    engine.setSequenceLoop(first, end);
    markProjectDirty();
}

void showSurfaceEvents(int display) {
    display = std::clamp(display, 0, 1);
    padMode = 3;
    surface.bindDisplay(display, lab::DisplayModule::Events, stepTrack, eventStep);
    surface.focusDisplay(display);
    status =
        L"Events KICK — choisis un step avec les pads, puis règle Velocity, Probability, Ratchet et Length avec P1–P4.";
}

int surfaceEventPitch(const lab::Snapshot& snapshot, const lab::DisplayBinding& binding, int absolute) const {
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    const int selected = lab::sequencerNote(sequence, std::clamp(binding.pad, 0, lab::Pads - 1));
    return binding.module == lab::DisplayModule::Sequencer ||
                   sequence.editMelody().melodyEvent(absolute, selected)
               ? selected
               : sequence.editMelody().melody[absolute];
}

lab::StepEvent surfaceStepEvent(const lab::Snapshot& snapshot, const lab::DisplayBinding& binding) const {
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    const int absolute = snapshot.viewBar * lab::Steps + std::clamp(binding.slot, 0, lab::Steps - 1);
    if (sequence.mode == lab::PerformanceMode::Drum)
        return sequence.drumEvents[std::clamp(binding.pad, 0, lab::Pads - 1)][absolute];
    const auto* event =
        sequence.editMelody().melodyEvent(absolute, surfaceEventPitch(snapshot, binding, absolute));
    return event ? *event : lab::StepEvent{};
}

double surfaceEventRatio(const lab::StepEvent& event, int knob, bool timing = false) const {
    if (knob == 3 && timing)
        return .5 + event.timingOffset / 100.;
    if (knob == 0)
        return (event.velocity - 1) / 126.;
    if (knob == 1)
        return event.probability / 100.;
    if (knob == 2)
        return (event.ratchet - 1) / 7.;
    return (event.length - 1) / 15.;
}

void setSurfaceEventRatio(int display, int knob, double ratio) {
    auto binding = surface.displays[display];
    const bool timing = binding.module == lab::DisplayModule::Events && binding.page == 1;
    const bool direct = binding.module == lab::DisplayModule::Sequencer && display == 1;
    if (direct)
        binding = stepEventBinding();
    else if (binding.module != lab::DisplayModule::Events)
        return;
    const auto snapshot = workspaceSnapshot();
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    const int absolute = snapshot.viewBar * lab::Steps + binding.slot;
    const int track = std::clamp(binding.pad, 0, lab::Pads - 1);
    const bool melodic = sequence.mode != lab::PerformanceMode::Drum;
    const int note = melodic ? surfaceEventPitch(snapshot, binding, absolute) : -1;
    if (direct && !(melodic ? sequence.editMelody().melodyEvent(absolute, note) != nullptr
                            : sequence.drum[track][absolute])) {
        status = L"STEP · sélectionne un pas actif pour modifier ses paramètres.";
        return;
    }
    auto event = surfaceStepEvent(snapshot, binding);
    ratio = std::clamp(ratio, 0., 1.);
    if (knob == 0)
        event.velocity = 1 + int(std::lround(ratio * 126));
    else if (knob == 1)
        event.probability = int(std::lround(ratio * 100));
    else if (knob == 2)
        event.ratchet = 1 + int(std::lround(ratio * 7));
    else if (timing)
        event.timingOffset = int(std::lround((ratio - .5) * 100));
    else
        event.length = 1 + int(std::lround(ratio * 15));
    engine.setStepEvent(track, absolute, event, melodic, note, snapshot.sequence);
    markProjectDirty();
}

std::wstring listEditTimeText(int step) const {
    return number(step / lab::Steps + 1) + L":" + number((step % lab::Steps) / 4 + 1) + L":" +
           number(step % 4 + 1);
}

std::vector<ListEditItem> listEditItems(const lab::Snapshot& snapshot) const {
    std::vector<ListEditItem> items;
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    const int total = sequence.bars * lab::Steps;
    for (int step = 0; step < total; ++step) {
        for (int track = 0; track < lab::Pads; ++track)
            if (sequence.drum[track][step])
                items.push_back({false, track, step, -1, sequence.drumEvents[track][step]});
        sequence.editMelody().forMelodyNotes(step, [&](int note, const lab::StepEvent& event) {
            items.push_back({true, sequence.melodySourceTrack(), step, note, event});
        });
    }
    return items;
}

bool currentListEditItem(const lab::Snapshot& snapshot, ListEditItem& item) const {
    const auto items = listEditItems(snapshot);
    if (items.empty())
        return false;
    item = items[std::clamp(listEditRow, 0, int(items.size()) - 1)];
    return true;
}

void selectListEditEvent(bool melodic, int track, int step, int note = -1) {
    const auto items = listEditItems(engine.snapshot());
    for (int index = 0; index < int(items.size()); ++index)
        if (items[index].melodic == melodic && items[index].track == track && items[index].step == step &&
            (!melodic || note < 0 || items[index].note == note)) {
            listEditRow = index;
            return;
        }
    listEditRow = std::clamp(listEditRow, 0, std::max(0, int(items.size()) - 1));
}

void moveListEditSelection(int delta) {
    const auto items = listEditItems(engine.snapshot());
    if (items.empty())
        listEditRow = 0;
    else
        listEditRow = std::clamp(listEditRow + (delta > 0 ? 1 : -1), 0, int(items.size()) - 1);
}

void showSurfaceListEdit() {
    for (int display = 0; display < lab::SurfaceDisplays; ++display)
        surface.bindDisplay(display, lab::DisplayModule::ListEdit, 0, 0, display);
    const auto items = listEditItems(engine.snapshot());
    listEditRow = std::clamp(listEditRow, 0, std::max(0, int(items.size()) - 1));
    surface.focusDisplay(0);
    status = L"List Edit · percussions et notes de la piste mélodique en édition.";
}

void selectListEditTrack(int track) {
    const auto items = listEditItems(engine.snapshot());
    for (int index = 0; index < int(items.size()); ++index)
        if (!items[index].melodic && items[index].track == track) {
            listEditRow = index;
            selectTrack(track);
            status = L"List Edit — premier événement de la piste " + number(track + 1) + L" sélectionné.";
            return;
        }
    status = L"List Edit — aucun événement sur la piste " + number(track + 1) + L".";
}

void insertListEditEvent() {
    const auto snapshot = engine.snapshot();
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    ListEditItem current;
    const bool has = currentListEditItem(snapshot, current);
    const bool melodic = has ? current.melodic : sequence.mode != lab::PerformanceMode::Drum;
    const int trackOrNote = has ? (melodic ? current.note : current.track)
                                : (melodic ? lab::sequencerNote(sequence, stepTrack) : stepTrack);
    const int total = sequence.bars * lab::Steps,
              start = has ? (current.step + 1) % total : snapshot.viewBar * lab::Steps + eventStep;
    for (int offset = 0; offset < total; ++offset) {
        const int step = (start + offset) % total;
        if (engine.insertStepEvent(trackOrNote, step, melodic)) {
            markProjectDirty();
            selectListEditEvent(melodic, melodic ? sequence.melodySourceTrack() : trackOrNote, step,
                                melodic ? trackOrNote : -1);
            status = L"List Edit — événement inséré au step " + number(step + 1) + L".";
            return;
        }
    }
    status = L"List Edit — aucun emplacement libre pour cet événement.";
}

void deleteListEditEvent() {
    const auto snapshot = engine.snapshot();
    ListEditItem item;
    if (!currentListEditItem(snapshot, item)) {
        status = L"List Edit — aucun événement à supprimer.";
        return;
    }
    if (engine.deleteStepEvent(item.track, item.step, item.melodic, item.note)) {
        markProjectDirty();
        const auto remaining = listEditItems(engine.snapshot());
        listEditRow = std::clamp(listEditRow, 0, std::max(0, int(remaining.size()) - 1));
        status = L"List Edit — événement supprimé.";
    }
}

double listEditRatio(const lab::Snapshot& snapshot, int display, int knob) const {
    ListEditItem item;
    if (!currentListEditItem(snapshot, item))
        return 0.;
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    if (display == 0) {
        if (knob == 0)
            return item.step / double(std::max(1, sequence.bars * lab::Steps - 1));
        if (knob == 1)
            return (item.melodic ? item.note : item.track) / double(item.melodic ? 127 : lab::Pads - 1);
        if (knob == 2) {
            const auto count = listEditItems(snapshot).size();
            return count > 1 ? listEditRow / double(count - 1) : 0.;
        }
        return 0.;
    }
    if (knob == 0)
        return (item.event.length - 1) / 15.;
    if (knob == 1)
        return (item.event.velocity - 1) / 126.;
    if (knob == 2)
        return item.event.probability / 100.;
    return (item.event.ratchet - 1) / 7.;
}

void setListEditRatio(int display, int knob, double ratio) {
    auto snapshot = engine.snapshot();
    ListEditItem item;
    if (!currentListEditItem(snapshot, item))
        return;
    ratio = std::clamp(ratio, 0., 1.);
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    if (display == 0) {
        if (knob == 2) {
            const auto count = listEditItems(snapshot).size();
            listEditRow = count ? std::clamp(int(std::lround(ratio * (count - 1))), 0, int(count) - 1) : 0;
            return;
        }
        if (knob > 1)
            return;
        const int destinationStep =
            knob == 0 ? std::clamp(int(std::lround(ratio * (sequence.bars * lab::Steps - 1))), 0,
                                   sequence.bars * lab::Steps - 1)
                      : item.step;
        const int destination =
            knob == 1 ? std::clamp(int(std::lround(ratio * (item.melodic ? 127 : lab::Pads - 1))), 0,
                                   item.melodic ? 127 : lab::Pads - 1)
                      : (item.melodic ? item.note : item.track);
        if (engine.moveStepEvent(item.track, item.step, destination, destinationStep, item.melodic,
                                 item.note)) {
            markProjectDirty();
            selectListEditEvent(item.melodic, item.melodic ? item.track : destination, destinationStep,
                                item.melodic ? destination : -1);
        } else
            status = L"List Edit — destination déjà occupée.";
        return;
    }
    auto event = item.event;
    if (knob == 0)
        event.length = 1 + int(std::lround(ratio * 15));
    else if (knob == 1)
        event.velocity = 1 + int(std::lround(ratio * 126));
    else if (knob == 2)
        event.probability = int(std::lround(ratio * 100));
    else
        event.ratchet = 1 + int(std::lround(ratio * 7));
    engine.setStepEvent(item.track, item.step, event, item.melodic, item.note);
    markProjectDirty();
}

void toggleStepFollow() {
    stepFollow = !stepFollow;
    if (stepFollow)
        engine.setViewBar(engine.snapshot().playBar);
    status = stepFollow ? L"Follow actif · la mesure affichée suit le transport."
                        : L"Follow coupé · mesure d'édition fixe.";
}

void setVariationKnob(int knob, double ratio) {
    if (knob == 0)
        variationDestination = int(std::lround(ratio * (lab::Sequences - 1)));
    else if (knob == 1)
        selectStepTrack(int(std::lround(ratio * (lab::Pads - 1))));
    else if (knob == 2)
        variationFills = 1 + int(std::lround(ratio * 3));
    return;
}

void setSongKnob(int knob, double ratio) {
    auto snapshot = engine.snapshot();
    if (knob == 0)
        songChoice = std::clamp(int(std::lround(ratio * 15)), 0, 15);
    else if (knob == 1)
        songRepeats = 1 + std::clamp(int(std::lround(ratio * 127)), 0, 127);
    else if (knob == 2)
        songSelected = std::clamp(int(std::lround(ratio * std::max(0, snapshot.songLength - 1))), 0,
                                  std::max(0, snapshot.songLength - 1));
    return;
}

void setTempoKnob(int knob, double ratio, lab::DisplayBinding& binding) {
    if (binding.page == 1) {
        setBarTimingRatio(knob, ratio);
        return;
    }
    if (knob == 0)
        engine.setPlaybackTempo(40. + ratio * 200.);
    else if (knob == 1)
        engine.setPlaybackTempo(std::round((40. + ratio * 200.) * 10.) / 10.);
    else if (knob == 2)
        engine.setLocalTempoEnabled(ratio >= .5);
    if (knob < 3)
        markProjectDirty();
    return;
}

void setSequencerKnob(int display, int knob, double ratio) {
    auto snapshot = engine.snapshot();
    if (display == 0 && knob == 0)
        selectStepTrack(int(std::lround(ratio * 15)));
    else if (display == 0 && knob == 1)
        selectStepBar(int(std::lround(ratio * (snapshot.sequences[snapshot.sequence].bars - 1))));
    else if (display == 0 && knob == 2) {
        changeSequenceLength(1 + int(std::lround(ratio * (lab::MaxBars - 1))));
    } else if (display == 0 && knob == 3) {
        recordQuantize = ratio < .333 ? 4 : ratio < .666 ? 8 : 16;
    }
    return;
}

void setNextSequenceKnob(int knob, double ratio) {
    auto snapshot = engine.snapshot();
    if (knob == 0)
        engine.selectSequence(std::clamp(int(std::lround(ratio * 15)), 0, 15));
    else if (knob == 1)
        changeSequenceLength(1 + int(std::lround(ratio * (lab::MaxBars - 1))));
    else if (knob == 2)
        engine.setViewBar(
            std::clamp(int(std::lround(ratio * (snapshot.sequences[snapshot.sequence].bars - 1))), 0,
                       snapshot.sequences[snapshot.sequence].bars - 1));
    else
        engine.setPerformanceMode(lab::PerformanceMode(std::clamp(int(std::lround(ratio * 3)), 0, 3)));
    if (knob != 2)
        markProjectDirty();
    return;
}

void turnLoopPointsKnob(int knob, int delta) {
    const auto snapshot = engine.snapshot();
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    const int points[] = {sequence.firstPlaybackBar(), sequence.endPlaybackBar() - 1, snapshot.viewBar, 0};
    setLoopPoint(knob, points[knob] + delta);
    return;
}

void turnMetronomeKnob(int knob, int delta) {
    const auto snapshot = engine.snapshot();
    const double step = std::array<double, 4>{1. / 3., .25, .01, .5}[knob];
    setMetronomeRatio(knob, metronomeRatio(snapshot.metronome, knob) + delta * step);
    return;
}

void turnVariationKnob(int knob, int delta) {
    if (knob == 0)
        variationDestination = std::clamp(variationDestination + delta, 0, lab::Sequences - 1);
    else if (knob == 1)
        selectStepTrack(stepTrack + delta);
    else if (knob == 2)
        variationFills = std::clamp(variationFills + delta, 1, 4);
    return;
}

void turnSongKnob(int knob, int delta) {
    auto snapshot = engine.snapshot();
    if (knob == 0)
        songChoice = std::clamp(songChoice + (delta > 0 ? 1 : -1), 0, 15);
    else if (knob == 1)
        songRepeats = std::clamp(songRepeats + (delta > 0 ? 1 : -1), 1, 128);
    else if (knob == 2)
        songSelected =
            std::clamp(songSelected + (delta > 0 ? 1 : -1), 0, std::max(0, snapshot.songLength - 1));
    return;
}

void turnEventsKnob(int display, int knob, int delta, lab::DisplayBinding& binding) {
    const auto snapshot = engine.snapshot();
    const auto event = surfaceStepEvent(
        snapshot, binding.module == lab::DisplayModule::Events ? binding : stepEventBinding());
    const bool timing = binding.module == lab::DisplayModule::Events && binding.page == 1;
    const double step = knob == 0   ? 1. / 126.
                        : knob == 1 ? .01
                        : knob == 2 ? 1. / 7.
                        : timing    ? .01
                                    : 1. / 15.;
    setSurfaceEventRatio(display, knob, surfaceEventRatio(event, knob, timing) + delta * step);
    return;
}

void turnListEditKnob(int display, int knob, int delta) {
    auto snapshot = engine.snapshot();
    ListEditItem item;
    if (!currentListEditItem(snapshot, item))
        return;
    double step = 0.;
    if (display == 0) {
        if (knob == 0)
            step = 1. / std::max(1, snapshot.sequences[snapshot.sequence].bars * lab::Steps - 1);
        else if (knob == 1)
            step = 1. / (item.melodic ? 127. : double(lab::Pads - 1));
        else if (knob == 2)
            step = 1. / std::max(1, int(listEditItems(snapshot).size()) - 1);
    } else
        step = knob == 0 ? 1. / 15. : knob == 1 ? 1. / 126. : knob == 2 ? .01 : 1. / 7.;
    if (step > 0)
        setListEditRatio(display, knob, listEditRatio(snapshot, display, knob) + delta * step);
    return;
}

void turnTempoKnob(int knob, int delta, lab::DisplayBinding& binding) {
    if (binding.page == 1) {
        turnBarTiming(knob, delta);
        return;
    }
    if (knob == 2)
        engine.setLocalTempoEnabled(delta > 0);
    else if (knob < 2)
        engine.setPlaybackTempo(engine.snapshot().playbackTempo() + delta * (knob == 1 ? .1 : 1.));
    if (knob < 3)
        markProjectDirty();
    return;
}

void turnSequencerKnob(int display, int knob, int delta) {
    auto snapshot = engine.snapshot();
    if (display == 0 && knob == 0)
        selectStepTrack(stepTrack + (delta > 0 ? 1 : -1));
    else if (display == 0 && knob == 1)
        selectStepBar(snapshot.viewBar + delta);
    else if (display == 0 && knob == 2) {
        changeSequenceLength(snapshot.sequences[snapshot.sequence].bars + delta);
    } else if (display == 0 && knob == 3)
        cycleRecordQuantize();
    return;
}

void turnNextSequenceKnob(int knob, int delta) {
    auto snapshot = engine.snapshot();
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    if (knob == 0)
        engine.selectSequence(snapshot.sequence + (delta > 0 ? 1 : -1));
    else if (knob == 1)
        changeSequenceLength(sequence.bars + delta);
    else if (knob == 2)
        engine.setViewBar(snapshot.viewBar + (delta > 0 ? 1 : -1));
    else
        engine.setPerformanceMode(
            lab::PerformanceMode(std::clamp(int(sequence.mode) + (delta > 0 ? 1 : -1), 0, 3)));
    if (knob != 2)
        markProjectDirty();
    return;
}

void moveSequencerMenu(int dx, int dy) {
    if (dx)
        selectStepBar(workspaceSnapshot().viewBar + dx);
    if (dy)
        selectStepTrack(stepTrack + dy);
    return;
}

void moveNextSequenceMenu(int dx, int dy) {
    if (dx)
        turnSurfaceQLink(surface.focusedDisplay, 0, dx);
    if (dy)
        turnSurfaceQLink(surface.focusedDisplay, 2, dy);
    return;
}

void moveSongMenu(int dx, int dy) {
    if (dx)
        turnSurfaceQLink(surface.focusedDisplay, 1, dx);
    if (dy)
        turnSurfaceQLink(surface.focusedDisplay, 2, dy);
    return;
}

void moveTempoMenu(int dx, int dy) {
    if (dx)
        turnSurfaceQLink(surface.focusedDisplay, 0, dx);
    if (dy)
        turnSurfaceQLink(surface.focusedDisplay, 1, -dy);
    return;
}

void moveEventsMenu(int dx, int dy) {
    auto& binding = surface.displays[surface.focusedDisplay];
    if (dx) {
        eventStep = std::clamp(eventStep + (dx > 0 ? 1 : -1), 0, lab::Steps - 1);
        binding.slot = eventStep;
    }
    if (dy) {
        selectTrack(stepTrack + (dy > 0 ? 1 : -1));
        binding.pad = stepTrack;
    }
    return;
}

void turnEventsMenu(int delta) {
    auto& binding = surface.displays[surface.focusedDisplay];
    eventStep = std::clamp(eventStep + (delta > 0 ? 1 : -1), 0, lab::Steps - 1);
    binding.slot = eventStep;
    return;
}

void turnSequencerMenu(int delta) {
    if (surface.focusedDisplay == 0)
        selectStepBar(engine.snapshot().viewBar + delta);
    else
        eventStep = std::clamp(eventStep + delta, 0, lab::Steps - 1);
    return;
}

void activateSongMenu() {
    engine.addSongStep(songChoice, songRepeats);
    markProjectDirty();
    auto snapshot = engine.snapshot();
    songSelected = std::max(0, snapshot.songLength - 1);
    return;
}

void activateListEditMenu() {
    ListEditItem item;
    if (currentListEditItem(engine.snapshot(), item))
        status = L"List Edit — " + listEditTimeText(item.step) + L" · " +
                 (item.melodic ? L"Note " + noteName(item.note) : L"Pad " + padName(item.track));
    return;
}

bool clickSequencerDisplay(int x, int y, bool right, int& display) {
    for (int step = 0; step < lab::Steps; ++step)
        if (surfaceStepCell(display, step).contains(x, y)) {
            eventStep = step;
            if (right)
                dispatch({lab::SurfaceAction::StepToggle, stepTrack, step});
            return true;
        }
    return true;
}

bool clickTempoDisplay(bool right, lab::DisplayBinding& binding) {
    if (!right) {
        const auto snapshot = engine.snapshot();
        const auto& sequence = snapshot.sequences[snapshot.sequence];
        if (binding.page == 1)
            engine.setBarTempo(snapshot.viewBar,
                               sequence.barTempos[snapshot.viewBar] > 0
                                   ? 0.
                                   : snapshot.tempoAtBar(snapshot.sequence, snapshot.viewBar));
        else
            engine.setLocalTempoEnabled(sequence.localTempo == 0);
        markProjectDirty();
    }
    return true;
}

bool clickListEditDisplay(int x, int y, int& display) {
    if (display == 0) {
        const auto items = listEditItems(engine.snapshot());
        const int first = std::clamp(listEditRow - 2, 0, std::max(0, int(items.size()) - 5));
        for (int row = 0; row < 5; ++row)
            if (surfaceBrowserFileBox(display, row).contains(x, y) && first + row < int(items.size())) {
                listEditRow = first + row;
                return true;
            }
    }
    return true;
}

bool clickSongDisplay(int x, int y, int& display) {
    auto snapshot = engine.snapshot();
    if (surfaceSongActionBox(display, 0).contains(x, y)) {
        engine.addSongStep(songChoice, songRepeats);
        markProjectDirty();
        snapshot = engine.snapshot();
        songSelected = std::max(0, snapshot.songLength - 1);
        status = L"Song : séquence " + number(songChoice + 1) + L" ajoutée ×" + number(songRepeats) + L".";
        return true;
    }
    if (surfaceSongActionBox(display, 1).contains(x, y)) {
        engine.deleteSongStep(songSelected);
        markProjectDirty();
        snapshot = engine.snapshot();
        songSelected = std::clamp(songSelected, 0, std::max(0, snapshot.songLength - 1));
        return true;
    }
    if (surfaceSongActionBox(display, 2).contains(x, y)) {
        if (!allowTransport())
            return true;
        if (snapshot.songPlaying || snapshot.playing)
            engine.stop();
        else
            engine.playSong();
        return true;
    }
    if (surfaceSongActionBox(display, 3).contains(x, y)) {
        engine.clearSong();
        markProjectDirty();
        songSelected = 0;
        return true;
    }
    const int first = std::clamp(songSelected - 1, 0, std::max(0, snapshot.songLength - 4));
    for (int row = 0; row < 4; ++row)
        if (surfaceSongRowBox(display, row).contains(x, y)) {
            const int index = first + row;
            if (index < snapshot.songLength) {
                songSelected = index;
                songChoice = snapshot.song[index].sequence;
                songRepeats = snapshot.song[index].repeats;
            }
            return true;
        }
    return true;
}

bool sequencerGridClick(int x, int y, bool right) {
    if (!sequencerView || !sequencerPanelBox().contains(x, y))
        return false;
    const auto snapshot = workspaceSnapshot();
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    const int bar = snapshot.viewBar;
    if (sequencerPreviousBarBox().contains(x, y)) {
        selectStepBar(bar - 1);
        return true;
    }
    if (sequencerNextBarBox().contains(x, y)) {
        selectStepBar(bar + 1);
        return true;
    }
    if (sequencerBarLabelBox().contains(x, y)) {
        chooseSequenceBar(bar, sequence.bars);
        return true;
    }
    for (int count = 1; count <= lab::LegacyBars; ++count)
        if (sequencerLengthBox(count).contains(x, y)) {
            changeSequenceLength(count);
            return true;
        }
    if (sequencerCustomLengthBox().contains(x, y)) {
        chooseSequenceLength(sequence.bars);
        return true;
    }
    const bool melodic = sequence.mode != lab::PerformanceMode::Drum;
    for (int row = 0; row < lab::Pads; ++row) {
        const int pad = melodic ? lab::Pads - 1 - row : row;
        if (sequencerRowLabelBox(row).contains(x, y)) {
            selectTrack(pad);
            if (!melodic)
                selectPad(pad);
            status = melodic ? L"Ligne mélodique " + noteName(lab::sequencerNote(sequence, pad)) +
                                   L" sélectionnée."
                             : L"Piste " + number(pad + 1) + L" sélectionnée.";
            return true;
        }
        for (int step = 0; step < lab::Steps; ++step)
            if (sequencerCellBox(row, step).contains(x, y)) {
                const int absolute = bar * lab::Steps + step;
                if (!sequence.activeStep(absolute))
                    return true;
                if (melodic) {
                    const int note = lab::sequencerNote(sequence, pad);
                    if (sequence.editMelody().melodyEvent(absolute, note))
                        engine.deleteStepEvent(sequence.melodySourceTrack(), absolute, true, note);
                    else if (!engine.insertStepEvent(note, absolute, true)) {
                        status = L"Ce pas contient déjà huit notes.";
                        return true;
                    }
                    stepTrack = pad;
                } else {
                    engine.toggle(pad, step, snapshot.sequence, bar);
                    selectPad(pad);
                }
                stepEditScope = lab::EditScope::Note;
                eventStep = step;
                markProjectDirty();
                status = L"Pattern " + number(snapshot.sequence + 1) + L" · mesure " + number(bar + 1) +
                         L" · step " + number(step + 1) + (right ? L" (clic droit)" : L"");
                return true;
            }
    }
    return true;
}

void showSequencerView() {
    enterStepMode();
    sequencerView = true;
    const auto snapshot = workspaceSnapshot();
    status = L"Vue Séquenceur — pattern " + number(snapshot.sequence + 1) + L", mesure " +
             number(snapshot.viewBar + 1) + L".";
}

void activateStepCommand(int index, lab::Snapshot& snapshot) {
    if (index < 4)
        selectStepBar(index);
    else if (index == 4)
        selectStepBar(snapshot.viewBar - 1);
    else if (index == 5)
        selectStepBar(snapshot.viewBar + 1);
    else if (index == 6) {
        stepFollow = !stepFollow;
        if (stepFollow)
            engine.setViewBar(snapshot.playBar);
        status = stepFollow ? L"FOLLOW actif." : L"FOLLOW coupé : édition fixe.";
    } else if (index == 7)
        showSequencerView();
    else if (index == 8)
        dispatch({lab::SurfaceAction::Copy});
    else if (index == 9)
        dispatch({lab::SurfaceAction::Paste});
    else if (index == 10)
        duplicateCurrentBar();
    else if (index == 11)
        dispatch({lab::SurfaceAction::Erase});
    else if (index == 12)
        selectStepTrack(stepTrack - 1);
    else if (index == 13)
        selectStepTrack(stepTrack + 1);
    else if (index == 14)
        showSurfaceEvents(surface.focusedDisplay);
    else if (index == 15)
        cycleRecordQuantize();
    else if (index == 16)
        dispatch({lab::SurfaceAction::PlayPause});
    else
        showSurfaceHome();
    return;
}

void activatePatternCommand(int index, lab::Snapshot& snapshot) {
    if (index == 0)
        dispatch({lab::SurfaceAction::Copy});
    else if (index == 1)
        dispatch({lab::SurfaceAction::Paste});
    else if (index == 2)
        toggleDuplicate();
    else if (index == 3)
        dispatch({lab::SurfaceAction::Erase});
    else if (index == 4) {
        const int target = std::max(0, snapshot.sequence - 1);
        if (snapshot.playing)
            engine.queueSequence(target);
        else
            engine.selectSequence(target);
    } else if (index == 5) {
        const int target = std::min(lab::Sequences - 1, snapshot.sequence + 1);
        if (snapshot.playing)
            engine.queueSequence(target);
        else
            engine.selectSequence(target);
    } else if (index == 6) {
        engine.queueSequence((snapshot.sequence + 1) % lab::Sequences);
    } else if (index == 7) {
        if (snapshot.queuedSequence >= 0)
            engine.selectSequence(snapshot.queuedSequence);
        else
            status = L"Aucun pattern en attente à sélectionner.";
    } else if (index >= 8 && index <= 11) {
        engine.setSequenceBars(index - 7);
        markProjectDirty();
    } else if (index == 12)
        showSurfacePrograms(surface.focusedDisplay);
    else if (index == 13) {
        copiedKitProgram = snapshot.program;
        status = L"Kit / Program " + number(copiedKitProgram + 1) + L" copié.";
    } else if (index == 14) {
        engine.clearPattern();
        markProjectDirty();
        status = L"Nouveau pattern vide ; kit conservé.";
    } else if (index == 15)
        showSurfaceSong(surface.focusedDisplay);
    else if (index == 16)
        enterStepMode();
    else
        showSurfaceHome();
    return;
}

void paintSequencerDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box, bool& focused) {
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    const bool melodic = sequence.mode != lab::PerformanceMode::Drum;
    const std::wstring pattern = snapshot.sequence < 8 ? std::wstring(1, wchar_t(L'A' + snapshot.sequence))
                                                       : number(snapshot.sequence + 1);
    text(dc, {box.x + 14, box.y + 9, 330, 24},
         L"ÉCRAN " + std::wstring(display ? L"B" : L"A") + L"  ·  STEP  ·  " +
             (melodic && sequence.editMelodyTrack >= 0
                  ? L"NOTES PISTE " + number(sequence.editMelodyTrack + 1)
                  : L"PATTERN " + pattern),
         12, focused ? accent : muted, FW_SEMIBOLD);
    text(dc, {box.x + 350, box.y + 9, 176, 24},
         snapshot.playing ? L"PLAY " + number(snapshot.playBar + 1) + L" / " + number(sequence.bars)
                          : L"STOP",
         9, snapshot.playing ? RGB(241, 184, 88) : muted, FW_SEMIBOLD, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    fill(dc, {box.x + 14, box.y + 39, box.w - 28, 1}, RGB(34, 48, 57));
    if (display == 0) {
        const std::array<std::wstring, 4> names = {L"Piste", L"Mesure édition", L"Longueur pattern",
                                                   L"Grille REC"};
        const std::array<std::wstring, 4> values = {
            melodic ? noteName(lab::sequencerNote(sequence, stepTrack))
                    : number(stepTrack + 1) + L" · " + wide(snapshot.names[stepTrack]),
            number(snapshot.viewBar + 1) + L" / " + number(sequence.bars) +
                (stepFollow ? L" · FOLLOW" : L" · FIXE"),
            number(sequence.bars) + L" mesure(s)", recordQuantizeName()};
        for (int row = 0; row < 4; ++row) {
            const int y = box.y + 48 + row * 55;
            fill(dc, {box.x + 14, y, box.w - 28, 46}, row % 2 ? RGB(18, 31, 35) : RGB(17, 28, 33));
            text(dc, {box.x + 24, y, 42, 46}, L"P" + number(row + 1), 10, accent, FW_SEMIBOLD);
            text(dc, {box.x + 68, y, 160, 46}, names[row], 10, muted);
            text(dc, {box.x + 226, y, 200, 46}, values[row], 11, ink, FW_SEMIBOLD,
                 DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
    } else {
        const int first = snapshot.viewBar * lab::Steps;
        const int note = melodic ? lab::sequencerNote(sequence, stepTrack) : -1;
        for (int step = 0; step < lab::Steps; ++step) {
            const auto cell = surfaceStepCell(display, step);
            const int absolute = first + step;
            if (!sequence.activeStep(absolute)) {
                round(dc, cell, panel, line);
                continue;
            }
            const auto* event = melodic ? sequence.editMelody().melodyEvent(absolute, note)
                                : sequence.drum[stepTrack][absolute]
                                    ? &sequence.drumEvents[stepTrack][absolute]
                                    : nullptr;
            const bool play =
                snapshot.playing && snapshot.playBar == snapshot.viewBar && snapshot.step == step;
            round(dc, cell,
                  event  ? RGB(241, 184, 88)
                  : play ? RGB(55, 83, 92)
                         : panel,
                  step == eventStep ? accent
                  : play            ? ink
                                    : line);
            text(dc, {cell.x, cell.y + 5, cell.w, 22}, number(step + 1), 11, event ? bg : ink, FW_BOLD,
                 DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            text(dc, {cell.x, cell.y + 37, cell.w, 20}, event ? L"VEL " + number(event->velocity) : L"—", 8,
                 event ? bg : muted, FW_SEMIBOLD, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        const auto event = surfaceStepEvent(snapshot, stepEventBinding());
        const auto textLine = L"PAS " + number(eventStep + 1) + L" · P5 VEL " + number(event.velocity) +
                              L" · P6 PROB " + number(event.probability) + L"% · P7 RAT ×" +
                              number(event.ratchet) + L" · P8 DUR " + number(event.length);
        text(dc, {box.x + 14, box.y + 238, box.w - 28, 30}, textLine, 9, muted, FW_SEMIBOLD,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    return;
}

void paintNextSequenceDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box, bool& focused) {
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    text(dc, {box.x + 14, box.y + 9, 360, 24},
         L"ÉCRAN " + std::wstring(display ? L"B" : L"A") + L"  ·  NEXT SEQUENCE", 12,
         focused ? accent : muted, FW_SEMIBOLD);
    fill(dc, {box.x + 14, box.y + 39, box.w - 28, 1}, RGB(34, 48, 57));
    const std::array<std::wstring, 4> labels = {L"Séquence", L"Longueur", L"Mesure édition",
                                                L"Vue séquenceur"};
    const std::array<std::wstring, 4> values = {
        number(snapshot.sequence + 1) + L" · " + wide(sequence.name), number(sequence.bars) + L" mesure(s)",
        number(snapshot.viewBar + 1) + L" / " + number(sequence.bars), performanceModeName(sequence.mode)};
    for (int knob = 0; knob < 4; ++knob) {
        const int y = box.y + 48 + knob * 55;
        fill(dc, {box.x + 14, y, box.w - 28, 46}, knob % 2 ? RGB(18, 31, 35) : RGB(17, 28, 33));
        text(dc, {box.x + 24, y, 42, 46}, L"P" + number(display * 4 + knob + 1), 10, accent, FW_SEMIBOLD);
        text(dc, {box.x + 68, y, 144, 46}, labels[knob], 10, muted);
        text(dc, {box.x + 210, y, 216, 46}, values[knob], 11, ink, FW_SEMIBOLD,
             DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    text(dc, {box.x + 14, box.y + 268, box.w - 28, 18},
         snapshot.queuedSequence >= 0 ? L"En attente : Sequence " + number(snapshot.queuedSequence + 1)
                                      : L"Pads 1–16 : sélectionner / mettre en attente",
         9, snapshot.queuedSequence >= 0 ? RGB(241, 184, 88) : muted, FW_SEMIBOLD,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    return;
}

void paintSongDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box, bool& focused) {
    text(dc, {box.x + 14, box.y + 9, 360, 24},
         L"ÉCRAN " + std::wstring(display ? L"B" : L"A") + L"  ·  SONG EDITOR", 12, focused ? accent : muted,
         FW_SEMIBOLD);
    text(dc, {box.x + 330, box.y + 9, 96, 24}, number(snapshot.songLength) + L" étapes", 9, muted, FW_NORMAL,
         DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    fill(dc, {box.x + 14, box.y + 39, box.w - 28, 1}, RGB(34, 48, 57));
    button(dc, surfaceSongActionBox(display, 0), L"Ajouter");
    button(dc, surfaceSongActionBox(display, 1), L"Supprimer");
    button(dc, surfaceSongActionBox(display, 2), snapshot.songPlaying ? L"Stop" : L"Lire",
           snapshot.songPlaying);
    button(dc, surfaceSongActionBox(display, 3), L"Effacer");
    const int first = std::clamp(songSelected - 1, 0, std::max(0, snapshot.songLength - 4));
    for (int row = 0; row < 4; ++row) {
        const int index = first + row;
        auto b = surfaceSongRowBox(display, row);
        const bool selectedRow = index == songSelected && index < snapshot.songLength,
                   playing = index == snapshot.songPosition && snapshot.songPlaying;
        if (selectedRow)
            round(dc, b, accent, accent);
        else
            fill(dc, b, row % 2 ? RGB(18, 31, 35) : RGB(17, 28, 33));
        std::wstring value =
            index < snapshot.songLength
                ? number(index + 1) + L"   SEQ " + number(snapshot.song[index].sequence + 1) + L"   × " +
                      number(snapshot.song[index].repeats)
                : (row == 0 && snapshot.songLength == 0 ? L"Song vide — choisis un pad puis Ajouter" : L"");
        text(dc, {b.x + 10, b.y, b.w - 20, b.h}, value, 10, selectedRow ? bg : (playing ? accent : muted),
             selectedRow ? FW_SEMIBOLD : FW_NORMAL);
    }
    text(dc, {box.x + 14, box.y + 270, box.w - 28, 16},
         L"P1 Seq " + number(songChoice + 1) + L" · P2 Repeat ×" + number(songRepeats) + L" · P3 Étape " +
             number(snapshot.songLength ? songSelected + 1 : 0),
         9, muted, FW_SEMIBOLD, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    return;
}

void paintTempoDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box, bool& focused,
                       const lab::DisplayBinding& binding) {
    text(dc, {box.x + 14, box.y + 9, 360, 24},
         L"ÉCRAN " + std::wstring(display ? L"B" : L"A") + L"  ·  TEMPO", 12, focused ? accent : muted,
         FW_SEMIBOLD);
    fill(dc, {box.x + 14, box.y + 39, box.w - 28, 1}, RGB(34, 48, 57));
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    const int bar = snapshot.viewBar;
    if (binding.page == 1) {
        const auto meter = sequence.meter();
        const auto label =
            L"MESURE " + number(bar + 1) + L"/" + number(sequence.bars) + L"  ·  " + timeSignatureName(meter);
        text(dc, {box.x + 24, box.y + 54, box.w - 48, 35}, label, 17, ink, FW_SEMIBOLD,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        text(dc, {box.x + 20, box.y + 91, box.w - 40, 60},
             decimal(snapshot.tempoAtBar(snapshot.sequence, bar), 1) + L" BPM", 34, accent, FW_BOLD,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        const auto grid = L"Grille 1/" + number(meter.stepsPerBeat() * meter.denominator) +
                          L"  ·  P3 signature de la séquence";
        text(dc, {box.x + 24, box.y + 169, box.w - 48, 35}, grid, 12, ink, FW_SEMIBOLD,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        const bool marker = sequence.barTempos[bar] > 0;
        button(dc, surfaceTempoScopeBox(display),
               marker ? L"P4 · Retirer le repère" : L"P4 · Créer un repère", marker);
    } else {
        text(dc, {box.x + 20, box.y + 60, box.w - 40, 92}, decimal(snapshot.playbackTempo(), 1) + L" BPM", 42,
             accent, FW_BOLD, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        text(dc, {box.x + 24, box.y + 168, box.w - 48, 30}, L"P1 : ±1 BPM     P2 : ±0,1 BPM", 13, ink,
             FW_SEMIBOLD, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        const bool local = sequence.localTempo > 0;
        button(dc, surfaceTempoScopeBox(display), local ? L"P3 · Séquence" : L"P3 · Projet", local);
    }
    button(dc, surfaceTempoPageBox(display),
           binding.page == 1 ? L"Tempo principal" : L"Mesures et signature");
    return;
}

void paintListEditDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box, bool& focused) {
    const auto items = listEditItems(snapshot);
    const bool has = !items.empty();
    const int selectedRow = has ? std::clamp(listEditRow, 0, int(items.size()) - 1) : 0;
    if (display == 0) {
        text(dc, {box.x + 14, box.y + 9, 292, 24}, L"ÉCRAN A  ·  LIST EDIT", 12, focused ? accent : muted,
             FW_SEMIBOLD);
        text(dc, {box.x + 308, box.y + 9, 132, 24}, number(int(items.size())) + L" EVENT(S)", 9, muted,
             FW_NORMAL, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        fill(dc, {box.x + 14, box.y + 39, box.w - 28, 1}, RGB(34, 48, 57));
        const int first = std::clamp(selectedRow - 2, 0, std::max(0, int(items.size()) - 5));
        for (int row = 0; row < 5; ++row) {
            const int index = first + row;
            const auto b = surfaceBrowserFileBox(display, row);
            const bool chosen = has && index == selectedRow;
            if (chosen)
                round(dc, b, accent, accent);
            else
                fill(dc, b, row % 2 ? RGB(18, 31, 35) : RGB(17, 28, 33));
            std::wstring line;
            if (index < int(items.size())) {
                const auto& item = items[index];
                line = number(index + 1) + L"  " + listEditTimeText(item.step) + L"  " +
                       (item.melodic ? L"NOTE " + noteName(item.note) : L"PAD " + padName(item.track)) +
                       L"  LEN " + number(item.event.length) + L"  VEL " + number(item.event.velocity);
            } else if (row == 0 && !has)
                line = L"Pattern vide — INSERT ajoute un événement";
            text(dc, {b.x + 10, b.y, b.w - 20, b.h}, line, 9, chosen ? bg : (has ? ink : muted),
                 chosen ? FW_SEMIBOLD : FW_NORMAL, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
        if (has) {
            const auto& item = items[selectedRow];
            text(dc, {box.x + 14, box.y + 252, box.w - 28, 30},
                 L"P1 TIME " + listEditTimeText(item.step) + L" · P2 " +
                     (item.melodic ? L"NOTE " + noteName(item.note) : L"PAD " + padName(item.track)) +
                     L" · P3 EVENT " + number(selectedRow + 1),
                 9, muted, FW_SEMIBOLD, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        return;
    }
    text(dc, {box.x + 14, box.y + 9, 292, 24}, L"ÉCRAN B  ·  EVENT DATA", 12, focused ? accent : muted,
         FW_SEMIBOLD);
    text(dc, {box.x + 308, box.y + 9, 132, 24},
         has ? number(selectedRow + 1) + L" / " + number(int(items.size())) : L"AUCUN", 9, muted, FW_NORMAL,
         DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    fill(dc, {box.x + 14, box.y + 39, box.w - 28, 1}, RGB(34, 48, 57));
    if (!has) {
        text(dc, {box.x + 20, box.y + 80, box.w - 40, 100}, L"Aucun événement dans ce pattern", 18, muted,
             FW_SEMIBOLD, DT_CENTER | DT_VCENTER | DT_WORDBREAK);
        return;
    }
    const auto& item = items[selectedRow];
    const std::array<std::wstring, 4> names = {L"Length", L"Velocity", L"Probability", L"Ratchet"};
    const std::array<std::wstring, 4> values = {
        number(item.event.length) + L" step" + (item.event.length > 1 ? L"s" : L""),
        number(item.event.velocity), number(item.event.probability) + L" %",
        L"×" + number(item.event.ratchet)};
    for (int knob = 0; knob < 4; ++knob) {
        const int y = box.y + 52 + knob * 51;
        fill(dc, {box.x + 14, y, box.w - 28, 43}, knob % 2 ? RGB(18, 31, 35) : RGB(17, 28, 33));
        text(dc, {box.x + 24, y, 42, 43}, L"P" + number(5 + knob), 10, accent, FW_SEMIBOLD);
        text(dc, {box.x + 68, y, 220, 43}, names[knob], 11, ink);
        text(dc, {box.x + 300, y, 126, 43}, values[knob], 11, accent, FW_SEMIBOLD,
             DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }
    text(dc, {box.x + 14, box.y + 265, box.w - 28, 18},
         item.melodic ? L"NOTE · " + noteName(item.note) : L"DRUM · PAD " + padName(item.track), 9, muted,
         FW_SEMIBOLD, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    return;
}

void paintEventsDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box, bool& focused,
                        const lab::DisplayBinding& binding) {
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    const bool melodic = sequence.mode != lab::PerformanceMode::Drum;
    const int step = std::clamp(binding.slot, 0, lab::Steps - 1),
              absolute = snapshot.viewBar * lab::Steps + step;
    const auto event = surfaceStepEvent(snapshot, binding);
    const bool present = melodic ? sequence.editMelody().melody[absolute] >= 0
                                 : sequence.drum[std::clamp(binding.pad, 0, lab::Pads - 1)][absolute];
    text(dc, {box.x + 14, box.y + 9, 300, 24},
         L"ÉCRAN " + std::wstring(display ? L"B" : L"A") + L"  ·  EVENTS  ·  STEP " + number(step + 1), 12,
         focused ? accent : muted, FW_SEMIBOLD);
    fill(dc, {box.x + 14, box.y + 39, box.w - 28, 1}, RGB(34, 48, 57));
    std::wstring eventTitle = present ? L"EVENT ACTIF · " : L"EVENT VIDE · ";
    eventTitle += melodic ? L"PISTE " + number(sequence.melodySourceTrack() + 1) + L" · NOTE " +
                                noteName(surfaceEventPitch(snapshot, binding, absolute))
                          : L"TRACK " + padName(binding.pad);
    button(dc, surfaceProgramAuditionBox(display), eventTitle, present);
    const bool timing = binding.page == 1;
    const std::array<std::wstring, 4> names = {L"Velocity", L"Probability", L"Ratchet",
                                               timing ? L"Décalage" : L"Length"};
    const auto offset =
        (event.timingOffset > 0 ? L"+" : L"") + std::to_wstring(event.timingOffset) + L" % du pas";
    const std::array<std::wstring, 4> values = {
        number(event.velocity), number(event.probability) + L" %", L"×" + number(event.ratchet),
        timing ? offset : number(event.length) + L" step" + (event.length > 1 ? L"s" : L"")};
    for (int knob = 0; knob < 4; ++knob) {
        const int y = box.y + 94 + knob * 45;
        fill(dc, {box.x + 14, y, box.w - 28, 38}, knob % 2 ? RGB(18, 31, 35) : RGB(17, 28, 33));
        text(dc, {box.x + 24, y, 42, 38}, L"P" + number(display * 4 + knob + 1), 10, accent, FW_SEMIBOLD);
        text(dc, {box.x + 68, y, 220, 38}, names[knob], 11, ink);
        text(dc, {box.x + 300, y, 126, 38}, values[knob], 10, accent, FW_SEMIBOLD,
             DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }
    return;
}

void activateLoopPointsSoft(int soft) {
    if (soft < 2)
        setLoopPoint(soft, engine.snapshot().viewBar);
    else if (soft == 2) {
        engine.setSequenceLoop(0, 0);
        markProjectDirty();
    } else
        showSequencerView();
    return;
}

void activateVariationSoft(int soft) {
    if (soft == 0)
        closeSurfaceModule();
    else if (soft == 3)
        generateVariation();
    return;
}

void activateListEditSoft(int display, int soft) {
    if (display == 0) {
        if (soft == 0)
            moveListEditSelection(-1);
        else if (soft == 1)
            moveListEditSelection(1);
        else if (soft == 2)
            insertListEditEvent();
        else
            deleteListEditEvent();
    }
    return;
}

void activateTempoSoft(int display, int soft) {
    auto& binding = surface.displays[display];
    if (soft == 3) {
        binding.page = 1 - binding.page;
        return;
    }
    if (binding.page == 1) {
        if (soft < 2)
            turnBarTiming(0, soft == 0 ? -1 : 1);
        else
            turnBarTiming(3, -1);
    } else {
        const std::array<int, 3> changes{-10, -1, 1};
        engine.setPlaybackTempo(engine.snapshot().playbackTempo() + changes[soft]);
        markProjectDirty();
    }
    return;
}

void activateSequencerSoft(int display, int soft) {
    if (display == 0) {
        const auto snapshot = engine.snapshot();
        const int bars = snapshot.sequences[snapshot.sequence].bars;
        if (!surface.shift && bars <= lab::LegacyBars)
            selectStepBar(soft);
        else if (soft < 2)
            selectStepBar(snapshot.viewBar + (soft ? 1 : -1));
        else if (soft == 2)
            chooseSequenceBar(snapshot.viewBar, bars);
        else
            chooseSequenceLength(bars);
    } else if (soft == 0)
        selectStepTrack(stepTrack - 1);
    else if (soft == 1)
        selectStepTrack(stepTrack + 1);
    else if (soft == 2)
        showSurfaceEvents(display);
    else {
        stepFollow = !stepFollow;
        if (stepFollow)
            engine.setViewBar(engine.snapshot().playBar);
        status = stepFollow ? L"Step FOLLOW actif — la page suit maintenant le transport."
                            : L"Step FOLLOW coupé — la mesure d'édition reste fixe.";
    }
    return;
}

void paintSequencerGrid(HDC dc, const lab::Snapshot& snapshot) {
    const auto panelBox = sequencerPanelBox();
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    const int bar = snapshot.viewBar;
    const bool melodic = sequence.mode != lab::PerformanceMode::Drum;
    round(dc, panelBox, panel, RGB(42, 69, 88));
    const std::wstring pattern = snapshot.sequence < 8 ? std::wstring(1, wchar_t(L'A' + snapshot.sequence))
                                                       : number(snapshot.sequence + 1);
    std::wstring title = L"SEQ " + pattern + L" · " + (melodic ? L"KEYBOARD" : L"DRUM");
    if (recordArmed)
        title += L" · REC " + recordQuantizeName();
    text(dc, {788, 476, 144, 28}, title, 9, recordArmed ? RGB(255, 95, 90) : ink, FW_SEMIBOLD,
         DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    button(dc, sequencerPreviousBarBox(), L"<");
    button(dc, sequencerBarLabelBox(), number(bar + 1) + L"/" + number(sequence.bars));
    button(dc, sequencerNextBarBox(), L">");
    for (int bars = 1; bars <= lab::LegacyBars; ++bars)
        button(dc, sequencerLengthBox(bars), number(bars), sequence.bars == bars);
    button(dc, sequencerCustomLengthBox(), L"LONG.", sequence.bars > lab::LegacyBars);
    const bool playVisible = snapshot.playing && snapshot.playBar == bar;
    for (int row = 0; row < lab::Pads; ++row) {
        const int pad = melodic ? lab::Pads - 1 - row : row,
                  note = melodic ? lab::sequencerNote(sequence, pad) : -1;
        const auto labelBox = sequencerRowLabelBox(row);
        const bool selectedRow = pad == stepTrack;
        if (selectedRow)
            round(dc, {labelBox.x - 3, labelBox.y - 1, 438, labelBox.h + 2}, RGB(31, 50, 60),
                  RGB(45, 74, 88));
        const auto color = melodic ? accent : programPadColor(snapshot.edits[pad].color);
        text(dc, labelBox, melodic ? noteName(note) : number(pad + 1) + L" " + wide(snapshot.names[pad]), 8,
             color, FW_SEMIBOLD, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        for (int step = 0; step < sequence.meter().stepsPerBar(); ++step) {
            const int absolute = bar * lab::Steps + step;
            const bool active = melodic ? sequence.editMelody().melodyEvent(absolute, note) != nullptr
                                        : sequence.drum[pad][absolute];
            const auto cell = sequencerCellBox(row, step);
            COLORREF face =
                active ? color
                       : ((step / sequence.meter().stepsPerBeat()) % 2 ? RGB(38, 46, 59) : RGB(29, 36, 47));
            if (playVisible && snapshot.step == step && !active)
                face = RGB(58, 76, 84);
            round(dc, cell, face,
                  playVisible && snapshot.step == step ? ink : (active ? color : RGB(45, 54, 67)));
        }
    }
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
