// SPDX-License-Identifier: AGPL-3.0-or-later
// PAD EDIT / SAMPLE / KIT : réglages du pad, enveloppes, Keygroups, couleurs, édition finale (copie/effacement de pads).
// Fichier inclus dans la classe App de windows.cpp (fonctions membres uniquement).

Box surfaceProgramAuditionBox(int display) const {
    return {surfaceX(display) + 14, SurfaceY + 46, SurfaceContentWidth, 34};
}

Box surfaceColorBox(int color) const {
    return {surfaceX(0) + 14 + (color % 6) * 87, SurfaceY + 60 + (color / 6) * 62, 79, 52};
}

Box surfaceColorPadBox(int pad) const {
    return {surfaceX(1) + 14 + (pad % 4) * 130, SurfaceY + 58 + (pad / 4) * 52, 122, 44};
}

Box surfaceEditPadBox(int pad) const {
    return {surfaceX(0) + 14 + (pad % 4) * 130, SurfaceY + 58 + (pad / 4) * 52, 122, 44};
}

void showSurfaceKeygroups() {
    const auto snapshot = engine.snapshot();
    if (!snapshot.programs[snapshot.program].keyZones)
        return;
    if (snapshot.sequences[snapshot.sequence].mode == lab::PerformanceMode::Drum) {
        engine.setPerformanceMode(lab::PerformanceMode::Chromatic);
        markProjectDirty();
    }
    padMode = 1;
    sequencerView = false;
    surface.bindDisplayToSelectedPad(0, lab::DisplayModule::Keygroups);
    surface.bindDisplayToSelectedPad(1, lab::DisplayModule::Sample);
    surface.displays[1].page = 4;
    surface.focusDisplay(0);
    status = L"Keygroup — A choisit la zone et ses notes. B règle ses couches. KEYBOARD joue l’instrument.";
}

void selectKeyZone(int zone) {
    surface.selectPad(std::clamp(zone, 0, lab::Pads - 1));
    selected = surface.selectedPad;
}

double keyZoneRatio(const lab::Snapshot& snapshot, int knob) const {
    const auto& zone = snapshot.keyZones[selected];
    if (knob == 0)
        return selected / double(lab::Pads - 1);
    return (knob == 1 ? zone.root : knob == 2 ? zone.low : zone.high) / 127.;
}

void setKeyZoneRatio(int knob, double ratio) {
    const auto snapshot = engine.snapshot();
    if (!snapshot.programs[snapshot.program].keyZones)
        return;
    ratio = std::clamp(ratio, 0., 1.);
    if (knob == 0) {
        selectKeyZone(int(std::lround(ratio * (lab::Pads - 1))));
        return;
    }
    auto zone = snapshot.keyZones[selected];
    const int note = int(std::lround(ratio * 127));
    if (knob == 1)
        zone.root = note;
    else if (knob == 2)
        zone.low = std::min(note, zone.high);
    else
        zone.high = std::max(note, zone.low);
    if (engine.setKeyZone(selected, zone))
        markProjectDirty();
}

void loadSurfaceLayer(int pad, int layer) {
    const auto source = choose(false, false, library);
    if (source.empty())
        return;
    std::string error;
    if (engine.loadLayer(pad, layer, utf8(source), error)) {
        markProjectDirty();
        status = L"Couche " + number(layer + 1) + L" chargée : " +
                 std::filesystem::path(source).filename().wstring();
    } else
        status = L"Couche non chargée : " + wide(error);
}

void showSurfaceProgram(int display, bool editPad = false) {
    const auto snapshot = engine.snapshot();
    if (!editPad && snapshot.programs[snapshot.program].keyZones) {
        showSurfaceKeygroups();
        return;
    }
    if (snapshot.programs[snapshot.program].type == lab::ProgramType::Midi) {
        surface.bindDisplay(display, lab::DisplayModule::MidiProgram);
        surface.focusDisplay(display);
        status = L"Program MIDI · choisis la sortie utilisée par les pads et le séquenceur.";
        return;
    }
    if (!editPad && snapshot.programs[snapshot.program].type == lab::ProgramType::Audio) {
        surface.bindDisplay(display, lab::DisplayModule::AudioTimeline);
        surface.focusDisplay(display);
        status = L"Régions audio · charge la source sur un pad, puis ajoute une région.";
        return;
    }
    display = std::clamp(display, 0, 1);
    surface.openSection(lab::DisplayModule::Sample, lab::DisplayModule::Sample, display);
    for (int screen = 0; screen < 2; ++screen) {
        surface.bindDisplayToSelectedPad(screen, lab::DisplayModule::Sample);
        surface.setDisplayPage(screen, screen);
    }
    padTargetSelected = true;
    status = L"Pad Edit — pitch, lecture et enveloppe d'amplitude du pad " + padName(selected) + L".";
}

void showSurfaceColorEditor() {
    const auto snapshot = engine.snapshot();
    colorSelection = snapshot.edits[std::clamp(selected, 0, lab::Pads - 1)].color;
    for (int display = 0; display < lab::SurfaceDisplays; ++display)
        surface.bindDisplay(display, lab::DisplayModule::ColorEditor, 0, 0, display);
    surface.focusDisplay(0);
    status =
        L"Color Editor KICK — choisis une couleur puis un pad ; les modes Empty, Pad Off et Pad On appartiennent au Program actif.";
}

void applySurfaceColor(int pad) {
    pad = std::clamp(pad, 0, lab::Pads - 1);
    selectPad(pad);
    engine.setProgramPadColor(pad, colorSelection, colorAllPads);
    markProjectDirty();
    status = colorAllPads ? L"Color Editor — couleur appliquée aux seize pads."
                          : L"Color Editor — couleur appliquée au pad " + padName(pad) + L".";
}

void showSurfaceEditOperations() {
    const auto snapshot = engine.snapshot();
    editSourcePad = std::clamp(selected, 0, lab::Pads - 1);
    editDestinationPad = editSourcePad < lab::Pads - 1 ? editSourcePad + 1 : 0;
    editPadRole = 0;
    eraseSequence = snapshot.sequence;
    eraseTrack = std::clamp(stepTrack, 0, lab::Pads - 1);
    eraseStartStep = snapshot.viewBar * lab::Steps;
    eraseEndStep =
        std::min(snapshot.sequences[eraseSequence].bars * lab::Steps - 1, eraseStartStep + lab::Steps - 1);
    for (int display = 0; display < lab::SurfaceDisplays; ++display)
        surface.bindDisplay(display, lab::DisplayModule::EditOperations, 0, 0, display);
    surface.focusDisplay(0);
    status =
        L"Édition KICK — écran A : Copy/Delete Pad · écran B : Erase Notes par séquence, piste et plage.";
}

void toggleEditOperations() {
    if (surface.displays[surface.focusedDisplay].module == lab::DisplayModule::EditOperations) {
        if (padMode == 3)
            enterStepMode();
        else
            showSurfaceHome();
    } else {
        duplicateSourceSequence = -1;
        showSurfaceEditOperations();
    }
}

void toggleDuplicate() {
    if (duplicateSourceSequence >= 0) {
        duplicateSourceSequence = -1;
        status = L"Copie de pattern annulée.";
    } else {
        duplicateSourceSequence = engine.snapshot().sequence;
        status = L"Duplicate · choisis le bloc de destination A–H.";
    }
}

void selectEditOperationPad(int pad) {
    pad = std::clamp(pad, 0, lab::Pads - 1);
    if (editPadRole == 0)
        editSourcePad = pad;
    else
        editDestinationPad = pad;
    selectPad(pad);
    status = L"Édition pad — " + std::wstring(editPadRole ? L"destination " : L"source ") + padName(pad) +
             L" sélectionnée.";
}

double editOperationRatio(const lab::Snapshot& snapshot, int display, int knob) const {
    if (display == 0) {
        if (knob == 0)
            return editSourcePad / double(lab::Pads - 1);
        if (knob == 1)
            return editDestinationPad / double(lab::Pads - 1);
        if (knob == 2)
            return editPadRole ? 1. : 0.;
        return 0.;
    }
    const int sequence = std::clamp(eraseSequence, 0, lab::Sequences - 1),
              total = std::max(1, snapshot.sequences[sequence].bars * lab::Steps);
    if (knob == 0)
        return sequence / double(lab::Sequences - 1);
    if (knob == 1)
        return eraseTrack / double(lab::Pads - 1);
    if (knob == 2)
        return eraseStartStep / double(std::max(1, total - 1));
    return eraseEndStep / double(std::max(1, total - 1));
}

void setEditOperationRatio(int display, int knob, double ratio) {
    ratio = std::clamp(ratio, 0., 1.);
    const auto snapshot = engine.snapshot();
    if (display == 0) {
        if (knob == 0)
            editSourcePad = std::clamp(int(std::lround(ratio * (lab::Pads - 1))), 0, lab::Pads - 1);
        else if (knob == 1)
            editDestinationPad = std::clamp(int(std::lround(ratio * (lab::Pads - 1))), 0, lab::Pads - 1);
        else if (knob == 2)
            editPadRole = ratio >= .5 ? 1 : 0;
        selectPad(editPadRole ? editDestinationPad : editSourcePad);
        return;
    }
    if (knob == 0)
        eraseSequence = std::clamp(int(std::lround(ratio * (lab::Sequences - 1))), 0, lab::Sequences - 1);
    else if (knob == 1)
        eraseTrack = std::clamp(int(std::lround(ratio * (lab::Pads - 1))), 0, lab::Pads - 1);
    const int total = std::max(1, snapshot.sequences[eraseSequence].bars * lab::Steps);
    eraseStartStep = std::clamp(eraseStartStep, 0, total - 1);
    eraseEndStep = std::clamp(eraseEndStep, eraseStartStep, total - 1);
    if (knob == 2) {
        eraseStartStep = std::clamp(int(std::lround(ratio * (total - 1))), 0, total - 1);
        eraseEndStep = std::max(eraseEndStep, eraseStartStep);
    } else if (knob == 3)
        eraseEndStep = std::clamp(int(std::lround(ratio * (total - 1))), eraseStartStep, total - 1);
}

void copyEditPad() {
    if (editSourcePad == editDestinationPad) {
        status = L"Copy Pad — la source et la destination sont identiques.";
        return;
    }
    const auto snapshot = engine.snapshot();
    if (!snapshot.paths[editDestinationPad].empty()) {
        const auto question = L"Le pad " + padName(editDestinationPad) +
                              L" contient déjà un son.\n\nLe remplacer par une copie complète du pad " +
                              padName(editSourcePad) + L" ?";
        if (MessageBoxW(window, question.c_str(), L"Copy Pad KICK", MB_YESNO | MB_ICONWARNING) != IDYES)
            return;
    }
    std::string error;
    if (!engine.copyProgramPad(editSourcePad, editDestinationPad, error)) {
        MessageBoxW(window, wide(error).c_str(), L"Copy Pad KICK", MB_OK | MB_ICONINFORMATION);
        return;
    }
    markProjectDirty();
    selectPad(editDestinationPad);
    status = L"Copy Pad — " + padName(editSourcePad) + L" copié vers " + padName(editDestinationPad) +
             L" (samples, couches, Pad Edit et FX).";
}

void deleteEditPad() {
    const int pad = editPadRole ? editDestinationPad : editSourcePad;
    const auto question = L"Supprimer le contenu et les réglages du pad " + padName(pad) +
                          L" ?\n\nLes steps du pattern ne seront pas modifiés.";
    if (MessageBoxW(window, question.c_str(), L"Delete Pad KICK", MB_YESNO | MB_ICONWARNING) != IDYES)
        return;
    if (engine.deleteProgramPad(pad)) {
        markProjectDirty();
        status = L"Delete Pad — pad " + padName(pad) + L" vidé ; les patterns sont conservés.";
    } else
        status = L"Delete Pad — le pad " + padName(pad) + L" est déjà vide.";
    selectPad(pad);
}

void eraseEditNotes() {
    const auto snapshot = engine.snapshot();
    const auto& sequence = snapshot.sequences[eraseSequence];
    const bool melodic = sequence.mode != lab::PerformanceMode::Drum;
    std::wstring scope = L"Séquence " + number(eraseSequence + 1) + L" · " +
                         (melodic ? L"notes mélodiques" : L"piste " + number(eraseTrack + 1)) + L"\nPlage " +
                         listEditTimeText(eraseStartStep) + L" à " + listEditTimeText(eraseEndStep) +
                         L"\n\nEffacer ces notes ?";
    if (MessageBoxW(window, scope.c_str(), L"Erase Notes KICK", MB_YESNO | MB_ICONWARNING) != IDYES)
        return;
    const int erased = engine.eraseNotes(eraseSequence, eraseTrack, eraseStartStep, eraseEndStep);
    if (erased)
        markProjectDirty();
    status =
        L"Erase Notes — " + number(erased) + L" événement(s) effacé(s), sons et réglages de pads conservés.";
}

double surfaceColorRatio(const lab::Snapshot& snapshot, int display, int knob) const {
    const auto& info = snapshot.programs[snapshot.program];
    if (display == 0) {
        if (knob == 0)
            return colorSelection / double(lab::PadColors - 1);
        if (knob == 1)
            return colorAllPads ? 1. : 0.;
        if (knob == 2)
            return int(info.emptyPadColor);
        return int(info.padOffColor);
    }
    if (knob == 0)
        return int(info.padOnColor) / 2.;
    if (knob == 1)
        return selected / double(lab::Pads - 1);
    if (knob == 2)
        return snapshot.edits[selected].color / double(lab::PadColors - 1);
    return 0.;
}

void setSurfaceColorRatio(int display, int knob, double ratio) {
    ratio = std::clamp(ratio, 0., 1.);
    auto snapshot = engine.snapshot();
    auto info = snapshot.programs[snapshot.program];
    if (display == 0) {
        if (knob == 0) {
            colorSelection =
                std::clamp(int(std::lround(ratio * (lab::PadColors - 1))), 0, lab::PadColors - 1);
            return;
        }
        if (knob == 1) {
            colorAllPads = ratio >= .5;
            return;
        }
        if (knob == 2)
            info.emptyPadColor = ratio >= .5 ? lab::EmptyPadColorMode::Dim : lab::EmptyPadColorMode::Off;
        else
            info.padOffColor = ratio >= .5 ? lab::PadOffColorMode::Dim : lab::PadOffColorMode::Off;
    } else {
        if (knob == 0)
            info.padOnColor = lab::PadOnColorMode(std::clamp(int(std::lround(ratio * 2)), 0, 2));
        else if (knob == 1) {
            selectPad(std::clamp(int(std::lround(ratio * (lab::Pads - 1))), 0, lab::Pads - 1));
            return;
        } else if (knob == 2) {
            colorSelection =
                std::clamp(int(std::lround(ratio * (lab::PadColors - 1))), 0, lab::PadColors - 1);
            applySurfaceColor(selected);
            return;
        } else
            return;
    }
    engine.setProgramColorModes(info.emptyPadColor, info.padOffColor, info.padOnColor);
    markProjectDirty();
}

void showSurfaceEnvelopes() {
    const int display = surface.focusedDisplay;
    surface.bindDisplayToSelectedPad(display, lab::DisplayModule::Sample);
    surface.displays[display].page = 7;
    surface.focusDisplay(display);
    status = L"Enveloppes · amplitude, pitch et filtre du pad " + padName(selected) + L".";
}

double surfaceProgramRatio(const lab::PadEdit& edit, int page, int knob,
                           const lab::ProgramInfo& program) const {
    if (page == 0) {
        if (knob == 0)
            return edit.gain / 2.;
        if (knob == 1)
            return (edit.semitones + 24.) / 48.;
        if (knob == 2)
            return edit.start;
        if (knob == 3)
            return edit.end;
    }
    if (page == 1) {
        if (knob == 0)
            return edit.attack;
        if (knob == 1)
            return edit.decay;
        if (knob == 2)
            return edit.sustain;
        if (knob == 3)
            return edit.release;
    }
    if (page == 2) {
        if (knob == 0)
            return edit.loopSync ? 1. : 0.;
        if (knob == 1)
            return (edit.sourceBpm - 40.) / 200.;
        if (knob == 3)
            return edit.warp ? 1. : 0.;
        if (knob == 2 && program.type == lab::ProgramType::Clip)
            return (std::find(ClipLaunchDivisions.begin(), ClipLaunchDivisions.end(),
                              program.clipLaunchDivision) -
                    ClipLaunchDivisions.begin()) /
                   3.;
    }
    if (page == 3) {
        if (knob == 0)
            return program.type == lab::ProgramType::Clip
                       ? (edit.samplePlay == lab::SamplePlayType::NoteOn ? 1. : 0.)
                       : int(edit.samplePlay) / 2.;
        if (knob == 1)
            return int(edit.layerPlay) / 2.;
        if (knob == 2)
            return (edit.chokeGroup + 1) / 16.;
        if (knob == 3)
            return edit.color / double(lab::PadColors - 1);
    }
    if (page == 5)
        return std::array<double, 4>{edit.lfoShape / 4., (edit.lfoRate - .1) / 19.9, edit.lfoPitch / 12.,
                                     edit.lfoFilter}[knob];
    if (page == 6)
        return std::array<double, 4>{edit.lfoLevel, edit.lfoPan, 0., 0.}[knob];
    if (page == 7)
        return std::array<double, 4>{edit.hold, int(edit.voiceFilter) / 3.,
                                     std::log(edit.cutoffHz / 20.) / std::log(1000.), edit.resonance}[knob];
    if (page == 8 || page == 9)
        return (page == 8 ? edit.pitchEnvelope : edit.filterEnvelope).*EnvelopePageControls[knob];
    if (page == 10)
        return std::array<double, 4>{edit.pitchEnvelope.release, edit.filterEnvelope.release,
                                     (edit.pitchDepth + 48.) / 96., (edit.filterDepth + 1.) * .5}[knob];
    return 0;
}

void setSurfaceProgramRatio(int display, int knob, double ratio) {
    if (display < 0 || display >= lab::SurfaceDisplays || knob < 0 || knob >= lab::SurfaceQLinks)
        return;
    auto& binding = surface.displays[display];
    if (binding.module != lab::DisplayModule::Sample)
        return;
    auto snapshot = workspaceSnapshot();
    const int pad = std::clamp(binding.pad, 0, lab::Pads - 1);
    auto edit = snapshot.edits[pad];
    ratio = std::clamp(ratio, 0., 1.);
    const bool clips = snapshot.programs[snapshot.program].type == lab::ProgramType::Clip;
    if (binding.page == 0) {
        if (knob == 0)
            edit.gain = ratio * 2.;
        else if (knob == 1)
            edit.semitones = std::round(ratio * 48.) - 24.;
        else if (knob == 2)
            edit.start = std::min(ratio, edit.end - .001);
        else if (knob == 3)
            edit.end = std::max(ratio, edit.start + .001);
    } else if (binding.page == 1) {
        if (knob == 0)
            edit.attack = ratio;
        else if (knob == 1)
            edit.decay = ratio;
        else if (knob == 2)
            edit.sustain = ratio;
        else if (knob == 3)
            edit.release = ratio;
    } else if (binding.page == 2) {
        if (knob == 0)
            edit.loopSync = ratio >= .5;
        else if (knob == 1)
            edit.sourceBpm = 40. + std::round(ratio * 200.);
        else if (knob == 3)
            edit.warp = ratio >= .5;
        else {
            if (knob == 2 && clips) {
                engine.setClipLaunchDivision(ClipLaunchDivisions[int(std::lround(ratio * 3))]);
                markProjectDirty();
            }
            return;
        }
    } else if (binding.page == 3) {
        if (knob == 0)
            edit.samplePlay = clips
                                  ? (ratio >= .5 ? lab::SamplePlayType::NoteOn : lab::SamplePlayType::OneShot)
                                  : lab::SamplePlayType(std::clamp(int(std::lround(ratio * 2)), 0, 2));
        else if (knob == 1)
            edit.layerPlay = lab::LayerPlayType(std::clamp(int(std::lround(ratio * 2)), 0, 2));
        else if (knob == 2)
            edit.chokeGroup = std::clamp(int(std::lround(ratio * 16)) - 1, -1, 15);
        else
            edit.color = std::clamp(int(std::lround(ratio * (lab::PadColors - 1))), 0, lab::PadColors - 1);
    } else if (binding.page == 4) {
        const int layer = std::clamp(binding.slot, 0, lab::PadLayers - 1);
        const auto& item = snapshot.layers[pad][layer];
        if (knob == 0)
            binding.slot = std::clamp(int(std::lround(ratio * (lab::PadLayers - 1))), 0, lab::PadLayers - 1);
        else if (knob == 1)
            engine.setLayerVelocityRange(pad, layer, 1 + int(std::lround(ratio * 126)), item.velocityEnd);
        else if (knob == 2)
            engine.setLayerVelocityRange(pad, layer, item.velocityStart, 1 + int(std::lround(ratio * 126)));
        else
            engine.setLayerReverse(pad, layer, ratio >= .5);
        markProjectDirty();
        return;
    } else if (binding.page == 5) {
        if (knob == 0)
            edit.lfoShape = int(std::lround(ratio * 4));
        else if (knob == 1)
            edit.lfoRate = .1 + ratio * 19.9;
        else if (knob == 2)
            edit.lfoPitch = ratio * 12.;
        else
            edit.lfoFilter = ratio;
    } else if (binding.page == 6) {
        if (knob == 0)
            edit.lfoLevel = ratio;
        else if (knob == 1)
            edit.lfoPan = ratio;
        else
            return;
    } else if (binding.page == 7) {
        if (knob == 0)
            edit.hold = ratio;
        else if (knob == 1)
            edit.voiceFilter = lab::VoiceFilter(std::lround(ratio * 3));
        else if (knob == 2)
            edit.cutoffHz = std::clamp(20. * std::pow(1000., ratio), 20., 20000.);
        else
            edit.resonance = ratio;
    } else if (binding.page == 8 || binding.page == 9) {
        auto& envelope = binding.page == 8 ? edit.pitchEnvelope : edit.filterEnvelope;
        envelope.*EnvelopePageControls[knob] = ratio;
    } else if (binding.page == 10) {
        if (knob == 0)
            edit.pitchEnvelope.release = ratio;
        else if (knob == 1)
            edit.filterEnvelope.release = ratio;
        else if (knob == 2)
            edit.pitchDepth = std::round(ratio * 96.) - 48.;
        else
            edit.filterDepth = ratio * 2. - 1.;
    }
    engine.setEdit(pad, edit, workspaceProgram());
    markProjectDirty();
}

std::wstring surfaceProgramParameterName(int page, int knob) const {
    static const std::array<std::wstring, 44> names = {L"Volume",
                                                       L"Pitch",
                                                       L"Début",
                                                       L"Fin",
                                                       L"Attack",
                                                       L"Decay",
                                                       L"Sustain",
                                                       L"Release",
                                                       L"Loop Sync",
                                                       L"BPM source",
                                                       L"—",
                                                       L"Warp",
                                                       L"Lecture",
                                                       L"Sélection couche",
                                                       L"Choke groupe",
                                                       L"Couleur pad",
                                                       L"Couche",
                                                       L"Vélocité min",
                                                       L"Vélocité max",
                                                       L"Reverse",
                                                       L"Forme LFO",
                                                       L"Fréquence",
                                                       L"Vers pitch",
                                                       L"Vers filtre",
                                                       L"Vers niveau",
                                                       L"Vers pan",
                                                       L"—",
                                                       L"—",
                                                       L"Hold amplitude",
                                                       L"Type filtre",
                                                       L"Fréquence",
                                                       L"Résonance",
                                                       L"Pitch Attack",
                                                       L"Pitch Hold",
                                                       L"Pitch Decay",
                                                       L"Pitch Sustain",
                                                       L"Filtre Attack",
                                                       L"Filtre Hold",
                                                       L"Filtre Decay",
                                                       L"Filtre Sustain",
                                                       L"Pitch Release",
                                                       L"Filtre Release",
                                                       L"Profondeur pitch",
                                                       L"Profondeur filtre"};
    return names[std::clamp(page * 4 + knob, 0, 43)];
}

std::wstring surfaceProgramParameterValue(const lab::PadEdit& edit, int page, int knob,
                                          const lab::ProgramInfo& program,
                                          const lab::PadLayerInfo* layer = nullptr,
                                          int layerIndex = 0) const {
    const bool clips = program.type == lab::ProgramType::Clip;
    if (page == 0) {
        if (knob == 0)
            return decimal(edit.gain * 100, 0) + L" %";
        if (knob == 1)
            return (edit.semitones >= 0 ? L"+" : L"") + decimal(edit.semitones, 0) + L" st";
        if (knob == 2)
            return decimal(edit.start * 100, 1) + L" %";
        return decimal(edit.end * 100, 1) + L" %";
    }
    if (page == 1) {
        if (knob == 0)
            return decimal(edit.attack * edit.attack * 2000, 0) + L" ms";
        if (knob == 1)
            return decimal(edit.decay * edit.decay * 2000, 0) + L" ms";
        if (knob == 2)
            return decimal(edit.sustain * 100, 0) + L" %";
        return decimal(edit.release * edit.release * 4000, 0) + L" ms";
    }
    if (page == 2) {
        if (knob == 0)
            return edit.loopSync ? L"ACTIF" : L"INACTIF";
        if (knob == 1)
            return decimal(edit.sourceBpm, 0) + L" BPM";
        if (knob == 3)
            return edit.warp ? L"ACTIF" : L"INACTIF";
        if (knob == 2 && clips) {
            const int division = program.clipLaunchDivision;
            if (division == 0)
                return L"IMMÉDIAT";
            if (division == 1)
                return L"MESURE";
            return L"1/" + number(division);
        }
        return L"Non assigné";
    }
    if (page == 3) {
        if (knob == 0)
            return clips ? (edit.samplePlay == lab::SamplePlayType::NoteOn ? L"BOUCLE / TOGGLE" : L"ONE SHOT")
                         : std::array<std::wstring, 3>{L"ONE SHOT", L"NOTE OFF",
                                                       L"NOTE ON"}[int(edit.samplePlay)];
        if (knob == 1)
            return std::array<std::wstring, 3>{L"CYCLE", L"VÉLOCITÉ", L"ALÉATOIRE"}[int(edit.layerPlay)];
        if (knob == 2)
            return edit.chokeGroup < 0 ? L"AUCUN" : number(edit.chokeGroup + 1);
        return number(edit.color + 1);
    }
    if (page == 4 && layer) {
        if (knob == 0)
            return L"L" + number(layerIndex + 1) + L" · " + wide(layer->name);
        if (knob == 1)
            return number(layer->velocityStart);
        if (knob == 2)
            return number(layer->velocityEnd);
        return layer->reverse ? L"ACTIF" : L"NORMAL";
    }
    if (page == 5) {
        if (knob == 0)
            return std::array<const wchar_t*, 5>{L"OFF", L"SINUS", L"TRIANGLE", L"CARRÉ",
                                                 L"SCIE"}[edit.lfoShape];
        if (knob == 1)
            return decimal(edit.lfoRate, 1) + L" Hz";
        if (knob == 2)
            return decimal(edit.lfoPitch, 1) + L" st";
        return decimal(edit.lfoFilter * 100, 0) + L" %";
    }
    if (page == 6 && knob < 2)
        return decimal((knob == 0 ? edit.lfoLevel : edit.lfoPan) * 100, 0) + L" %";
    if (page == 7) {
        if (knob == 0)
            return decimal(edit.hold * edit.hold * 2000, 0) + L" ms";
        if (knob == 1)
            return std::array<const wchar_t*, 4>{L"OFF", L"PASSE-BAS", L"PASSE-HAUT",
                                                 L"PASSE-BANDE"}[int(edit.voiceFilter)];
        if (knob == 2)
            return decimal(edit.cutoffHz, 0) + L" Hz";
        return decimal(edit.resonance * 100, 0) + L" %";
    }
    if (page == 8 || page == 9) {
        const double value =
            (page == 8 ? edit.pitchEnvelope : edit.filterEnvelope).*EnvelopePageControls[knob];
        return knob == 3 ? decimal(value * 100, 0) + L" %" : decimal(value * value * 2000, 0) + L" ms";
    }
    if (page == 10) {
        if (knob < 2) {
            const double value = knob == 0 ? edit.pitchEnvelope.release : edit.filterEnvelope.release;
            return decimal(value * value * 4000, 0) + L" ms";
        }
        if (knob == 2)
            return decimal(edit.pitchDepth, 0) + L" st";
        return decimal(edit.filterDepth * 100, 0) + L" %";
    }
    return L"Non assigné";
}

void turnKeygroupsKnob(int knob, int delta) {
    const auto snapshot = engine.snapshot();
    const double step = knob == 0 ? 1. / (lab::Pads - 1) : 1. / 127.;
    setKeyZoneRatio(knob, keyZoneRatio(snapshot, knob) + delta * step);
    return;
}

void turnColorEditorKnob(int display, int knob, int delta) {
    auto snapshot = engine.snapshot();
    double step = 1.;
    if (display == 0 && knob == 0)
        step = 1. / (lab::PadColors - 1);
    else if (display == 1 && knob == 0)
        step = .5;
    else if (display == 1 && knob == 1)
        step = 1. / (lab::Pads - 1);
    else if (display == 1 && knob == 2)
        step = 1. / (lab::PadColors - 1);
    setSurfaceColorRatio(display, knob, surfaceColorRatio(snapshot, display, knob) + delta * step);
    return;
}

void turnEditOperationsKnob(int display, int knob, int delta) {
    const auto snapshot = engine.snapshot();
    double step = 1.;
    if (display == 0 && (knob == 0 || knob == 1))
        step = 1. / (lab::Pads - 1);
    else if (display == 1 && knob == 0)
        step = 1. / (lab::Sequences - 1);
    else if (display == 1 && knob == 1)
        step = 1. / (lab::Pads - 1);
    else if (display == 1) {
        const int total = std::max(1, snapshot.sequences[eraseSequence].bars * lab::Steps);
        step = 1. / std::max(1, total - 1);
    }
    setEditOperationRatio(display, knob, editOperationRatio(snapshot, display, knob) + delta * step);
    return;
}

void turnSampleKnob(int display, int knob, int delta, lab::DisplayBinding& binding) {
    const auto snapshot = engine.snapshot();
    const int pad = std::clamp(binding.pad, 0, lab::Pads - 1);
    const auto& program = snapshot.programs[snapshot.program];
    double ratio = surfaceProgramRatio(snapshot.edits[pad], binding.page, knob, program), step = .01;
    if ((binding.page == 0 && knob == 0) || (binding.page == 10 && knob == 3)) {
        ratio = std::round(ratio * 200.) / 200.;
        step = .005;
    } else if (binding.page == 0 && knob == 1)
        step = 1. / 48.;
    else if (binding.page == 2)
        step = std::array<double, 4>{1., 1. / 200., 1. / 3., 1.}[knob];
    else if (binding.page == 3) {
        step = std::array<double, 4>{.5, .5, 1. / 16., 1. / 17.}[knob];
        if (knob == 0 && program.type == lab::ProgramType::Clip)
            step = 1.;
    } else if (binding.page == 4) {
        const auto& item = snapshot.layers[pad][std::clamp(binding.slot, 0, lab::PadLayers - 1)];
        ratio = knob == 0      ? binding.slot / double(lab::PadLayers - 1)
                : knob == 1    ? (item.velocityStart - 1) / 126.
                : knob == 2    ? (item.velocityEnd - 1) / 126.
                : item.reverse ? 1.
                               : 0.;
        step = knob == 0 ? 1. / 3. : knob == 3 ? 1. : 1. / 126.;
    }
    if (binding.page == 5 && knob == 0)
        step = .25;
    if (binding.page == 7 && knob == 1)
        step = 1. / 3.;
    if (binding.page == 10 && knob == 2)
        step = 1. / 96.;
    setSurfaceProgramRatio(display, knob, ratio + delta * step);
    return;
}

void moveColorEditorMenu(int dx, int dy) {
    if (dx)
        turnSurfaceQLink(0, 0, dx);
    if (dy)
        turnSurfaceQLink(1, 1, dy);
    return;
}

void moveEditOperationsMenu(int dx, int dy) {
    if (surface.focusedDisplay == 0) {
        if (dx)
            turnSurfaceQLink(0, editPadRole, dx);
        if (dy)
            setEditOperationRatio(0, 2, dy > 0 ? 1. : 0.);
    } else {
        if (dx)
            turnSurfaceQLink(1, 2, dx);
        if (dy)
            turnSurfaceQLink(1, 1, dy);
    }
    return;
}

void activateKeygroupsMenu() {
    const auto snapshot = engine.snapshot();
    if (snapshot.programs[snapshot.program].keyZones)
        engine.trigger(selected);
    return;
}

void activateEditOperationsMenu() {
    if (surface.focusedDisplay == 0)
        copyEditPad();
    else
        eraseEditNotes();
    return;
}

bool clickEditOperationsDisplay(int x, int y, int& display) {
    if (display == 0)
        for (int pad = 0; pad < lab::Pads; ++pad)
            if (surfaceEditPadBox(pad).contains(x, y)) {
                selectEditOperationPad(pad);
                return true;
            }
    return true;
}

bool clickPadOverviewDisplay(int x, int y, int& display) {
    for (int pad = 0; pad < 8; ++pad)
        if (surfaceTrackMuteBox(display, pad).contains(x, y)) {
            selectPad(display * 8 + pad);
            return true;
        }
    return true;
}

bool clickKeygroupsDisplay(int x, int y, bool right, int& display) {
    const auto snapshot = engine.snapshot();
    if (!snapshot.programs[snapshot.program].keyZones)
        return true;
    if (surfacePagePreviousBox(display).contains(x, y)) {
        selectKeyZone(selected % 8);
        return true;
    }
    if (surfacePageNextBox(display).contains(x, y)) {
        selectKeyZone(8 + selected % 8);
        return true;
    }
    const int first = selected / 8 * 8;
    for (int local = 0; local < 8; ++local)
        if (surfaceDisplayItemBox(display, local).contains(x, y)) {
            selectKeyZone(first + local);
            if (right)
                engine.trigger(selected);
            break;
        }
    return true;
}

bool clickColorEditorDisplay(int x, int y, int& display) {
    if (display == 0)
        for (int color = 0; color < lab::PadColors; ++color)
            if (surfaceColorBox(color).contains(x, y)) {
                colorSelection = color;
                return true;
            }
    if (display == 1)
        for (int pad = 0; pad < lab::Pads; ++pad)
            if (surfaceColorPadBox(pad).contains(x, y)) {
                applySurfaceColor(pad);
                return true;
            }
    return true;
}

bool clickSampleDisplay(int x, int y, bool right, int& display, lab::DisplayBinding& binding) {
    if (surfacePagePreviousBox(display).contains(x, y)) {
        binding.page = std::max(0, binding.page - 1);
        return true;
    }
    if (surfacePageNextBox(display).contains(x, y)) {
        binding.page = std::min(ProgramEditPages - 1, binding.page + 1);
        return true;
    }
    if (surfaceProgramAuditionBox(display).contains(x, y)) {
        if (right && binding.page == 4)
            loadSurfaceLayer(binding.pad, std::clamp(binding.slot, 0, lab::PadLayers - 1));
        else
            engine.trigger(binding.pad);
        return true;
    }
    return true;
}

void paintPadOverviewDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box) {
    text(dc, {box.x + 14, box.y + 9, 500, 24},
         L"KIT · BLOC " + std::wstring(1, wchar_t(L'A' + snapshot.sequence)), 12, accent, FW_SEMIBOLD);
    for (int item = 0; item < 8; ++item) {
        const int pad = display * 8 + item;
        auto cell = surfaceTrackMuteBox(display, item);
        button(dc, cell, padName(pad) + L"  " + wide(snapshot.names[pad]),
               padTargetSelected && selected == pad);
    }
    return;
}

void paintKeygroupsDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box, bool& focused) {
    const auto& program = snapshot.programs[snapshot.program];
    const int first = selected / 8 * 8;
    text(dc, {box.x + 14, box.y + 9, 188, 24}, L"PROGRAM EDIT  ·  KEYGROUP", 12, focused ? accent : muted,
         FW_SEMIBOLD);
    if (!program.keyZones) {
        text(dc, {box.x + 14, box.y + 46, box.w - 28, 32}, L"Ouvre un Program Keygroup.", 11, muted);
        return;
    }
    const auto title = wide(program.name) + L"  ·  " + number(first + 1) + L"–" + number(first + 8);
    text(dc, {box.x + 204, box.y + 9, box.w - 306, 24}, title, 9, muted, FW_NORMAL,
         DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    button(dc, surfacePagePreviousBox(display), L"<");
    button(dc, surfacePageNextBox(display), L">");
    fill(dc, {box.x + 14, box.y + 39, box.w - 28, 1}, line);
    for (int local = 0; local < 8; ++local) {
        const int index = first + local;
        const auto& zone = snapshot.keyZones[index];
        const auto& layers = snapshot.layers[index];
        const auto sample =
            std::find_if(layers.begin(), layers.end(), [](const auto& layer) { return layer.loaded; });
        const auto b = surfaceDisplayItemBox(display, local);
        const bool current = index == selected;
        if (current)
            round(dc, b, accent, accent);
        else
            fill(dc, b, local % 2 ? RGB(18, 31, 35) : RGB(17, 28, 33));
        text(dc, {b.x + 9, b.y + 3, b.w - 18, 18},
             number(index + 1) + L"  " + (sample == layers.end() ? L"Vide" : wide(sample->name)), 10,
             current ? bg : ink, FW_SEMIBOLD, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        const auto notes =
            L"RACINE " + noteName(zone.root) + L"   ·   " + noteName(zone.low) + L" à " + noteName(zone.high);
        text(dc, {b.x + 9, b.y + 22, b.w - 18, 17}, notes, 9, current ? bg : muted);
    }
    text(dc, {box.x + 14, box.y + 270, box.w - 28, 16},
         L"P1 ZONE     P2 RACINE     P3 NOTE BASSE     P4 NOTE HAUTE", 9, muted, FW_SEMIBOLD,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    return;
}

void paintSampleDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box, bool& focused,
                        const lab::DisplayBinding& binding) {
    const int pad = std::clamp(binding.pad, 0, lab::Pads - 1);
    const auto& edit = snapshot.edits[pad];
    text(dc, {box.x + 14, box.y + 9, 300, 24},
         L"ÉCRAN " + std::wstring(display ? L"B" : L"A") + L"  ·  PROGRAM EDIT  ·  PAD " + padName(pad), 12,
         focused ? accent : muted, FW_SEMIBOLD);
    text(dc, {box.x + 318, box.y + 9, 48, 24}, number(binding.page + 1) + L"/" + number(ProgramEditPages), 9,
         muted, FW_NORMAL, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    button(dc, surfacePagePreviousBox(display), L"<");
    button(dc, surfacePageNextBox(display), L">");
    fill(dc, {box.x + 14, box.y + 39, box.w - 28, 1}, RGB(34, 48, 57));
    const int layerIndex = std::clamp(binding.slot, 0, lab::PadLayers - 1);
    const auto& layer = snapshot.layers[pad][layerIndex];
    button(dc, surfaceProgramAuditionBox(display),
           binding.page == 4
               ? L"Écouter · clic droit charge L" + number(layerIndex + 1) + L" · " + wide(layer.name)
               : L"Écouter  ·  " + wide(snapshot.names[pad]));
    const auto& program = snapshot.programs[snapshot.program];
    for (int knob = 0; knob < 4; ++knob) {
        const int y = box.y + 94 + knob * 45;
        fill(dc, {box.x + 14, y, box.w - 28, 38}, knob % 2 ? RGB(18, 31, 35) : RGB(17, 28, 33));
        text(dc, {box.x + 24, y, 42, 38}, L"P" + number(display * 4 + knob + 1), 10, accent, FW_SEMIBOLD);
        const auto name = binding.page == 2 && knob == 2 && program.type == lab::ProgramType::Clip
                              ? L"Quantification lancement"
                              : surfaceProgramParameterName(binding.page, knob);
        text(dc, {box.x + 68, y, 220, 38}, name, 11, ink);
        text(dc, {box.x + 300, y, 126, 38},
             surfaceProgramParameterValue(edit, binding.page, knob, program,
                                          binding.page == 4 ? &layer : nullptr, layerIndex),
             10, accent, FW_SEMIBOLD, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }
    return;
}

void paintColorEditorDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box, bool& focused) {
    const auto& info = snapshot.programs[snapshot.program];
    if (display == 0) {
        text(dc, {box.x + 14, box.y + 9, 292, 24}, L"ÉCRAN A  ·  COLOR EDITOR", 12, focused ? accent : muted,
             FW_SEMIBOLD);
        text(dc, {box.x + 304, box.y + 9, 136, 24}, L"PROGRAM " + number(snapshot.program + 1), 9, muted,
             FW_NORMAL, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        fill(dc, {box.x + 14, box.y + 39, box.w - 28, 1}, RGB(34, 48, 57));
        for (int color = 0; color < lab::PadColors; ++color) {
            const auto b = surfaceColorBox(color);
            round(dc, b, programPadColor(color),
                  color == colorSelection ? RGB(255, 255, 255) : programPadColor(color));
            text(dc, b, number(color + 1), 10, color < 12 || color >= 15 ? RGB(20, 25, 32) : RGB(25, 31, 40),
                 FW_SEMIBOLD, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        const std::wstring empty = info.emptyPadColor == lab::EmptyPadColorMode::Dim ? L"DIM" : L"OFF",
                           off = info.padOffColor == lab::PadOffColorMode::Dim ? L"DIM" : L"OFF";
        text(dc, {box.x + 14, box.y + 252, box.w - 28, 30},
             L"P1 COLOR  ·  P2 " + std::wstring(colorAllPads ? L"ALL PADS" : L"SINGLE PAD") +
                 L"  ·  P3 EMPTY " + empty + L"  ·  P4 OFF " + off,
             8, muted, FW_SEMIBOLD, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        return;
    }
    text(dc, {box.x + 14, box.y + 9, 292, 24}, L"ÉCRAN B  ·  ASSIGNED PADS", 12, focused ? accent : muted,
         FW_SEMIBOLD);
    text(dc, {box.x + 304, box.y + 9, 136, 24}, L"PAD " + padName(selected), 9, muted, FW_NORMAL,
         DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    fill(dc, {box.x + 14, box.y + 39, box.w - 28, 1}, RGB(34, 48, 57));
    for (int pad = 0; pad < lab::Pads; ++pad) {
        const auto b = surfaceColorPadBox(pad);
        const auto color = programPadColor(snapshot.edits[pad].color);
        round(dc, b, color, pad == selected ? RGB(255, 255, 255) : color);
        text(dc, {b.x + 6, b.y + 3, b.w - 12, 18},
             padName(pad) + L"  C" + number(snapshot.edits[pad].color + 1), 9, RGB(20, 25, 32), FW_SEMIBOLD,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        text(dc, {b.x + 6, b.y + 22, b.w - 12, 16},
             snapshot.paths[pad].empty() ? L"EMPTY" : wide(snapshot.names[pad]), 7, RGB(35, 42, 50),
             FW_NORMAL, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    const std::wstring on = info.padOnColor == lab::PadOnColorMode::Off        ? L"OFF"
                            : info.padOnColor == lab::PadOnColorMode::Velocity ? L"VELOCITY"
                                                                               : L"FULL";
    text(dc, {box.x + 14, box.y + 270, box.w - 28, 16}, L"P5 PAD ON " + on + L"  ·  P6 PAD  ·  P7 COLOR", 8,
         muted, FW_SEMIBOLD, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    return;
}

void paintEditOperationsDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box, bool& focused) {
    if (display == 0) {
        text(dc, {box.x + 14, box.y + 9, 292, 24}, L"ÉCRAN A  ·  COPY / DELETE PAD", 12,
             focused ? accent : muted, FW_SEMIBOLD);
        text(dc, {box.x + 304, box.y + 9, 136, 24}, L"PROGRAM " + number(snapshot.program + 1), 9, muted,
             FW_NORMAL, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        fill(dc, {box.x + 14, box.y + 39, box.w - 28, 1}, RGB(34, 48, 57));
        for (int pad = 0; pad < lab::Pads; ++pad) {
            const auto b = surfaceEditPadBox(pad);
            const bool source = pad == editSourcePad, destination = pad == editDestinationPad,
                       active = pad == (editPadRole ? editDestinationPad : editSourcePad);
            auto fillColor = active ? accent
                                    : (source        ? RGB(38, 76, 85)
                                       : destination ? RGB(89, 54, 34)
                                                     : RGB(18, 31, 35));
            round(dc, b, fillColor,
                  active ? RGB(255, 255, 255)
                         : (source        ? accent
                            : destination ? RGB(241, 148, 88)
                                          : line));
            text(dc, {b.x + 5, b.y + 2, b.w - 10, 18},
                 padName(pad) + (source ? L"  SRC" : L"") + (destination ? L"  DST" : L""), 8,
                 active ? bg : ink, FW_SEMIBOLD, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            text(dc, {b.x + 5, b.y + 21, b.w - 10, 17},
                 snapshot.paths[pad].empty() ? L"EMPTY" : wide(snapshot.names[pad]), 7, active ? bg : muted,
                 FW_NORMAL, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
        text(dc, {box.x + 14, box.y + 270, box.w - 28, 16},
             L"P1 SOURCE " + padName(editSourcePad) + L" · P2 DEST " + padName(editDestinationPad) +
                 L" · P3 " + (editPadRole ? L"DEST" : L"SOURCE"),
             8, muted, FW_SEMIBOLD, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        return;
    }
    const auto& sequence = snapshot.sequences[eraseSequence];
    const bool melodic = sequence.mode != lab::PerformanceMode::Drum;
    const std::array<std::wstring, 4> names = {L"Séquence", L"Piste", L"Début", L"Fin"};
    const std::array<std::wstring, 4> values = {
        number(eraseSequence + 1) + L" · " + wide(sequence.name),
        melodic ? L"MÉLODIQUE" : L"TRACK " + number(eraseTrack + 1) + L" · " + padName(eraseTrack),
        listEditTimeText(eraseStartStep), listEditTimeText(eraseEndStep)};
    text(dc, {box.x + 14, box.y + 9, 292, 24}, L"ÉCRAN B  ·  ERASE NOTES", 12, focused ? accent : muted,
         FW_SEMIBOLD);
    text(dc, {box.x + 304, box.y + 9, 136, 24}, performanceModeName(sequence.mode), 9, muted, FW_NORMAL,
         DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    fill(dc, {box.x + 14, box.y + 39, box.w - 28, 1}, RGB(34, 48, 57));
    for (int knob = 0; knob < 4; ++knob) {
        const int y = box.y + 52 + knob * 51;
        fill(dc, {box.x + 14, y, box.w - 28, 43}, knob % 2 ? RGB(18, 31, 35) : RGB(17, 28, 33));
        text(dc, {box.x + 24, y, 42, 43}, L"P" + number(5 + knob), 10, accent, FW_SEMIBOLD);
        text(dc, {box.x + 68, y, 180, 43}, names[knob], 11, ink);
        text(dc, {box.x + 248, y, 178, 43}, values[knob], 10, accent, FW_SEMIBOLD,
             DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    text(dc, {box.x + 14, box.y + 265, box.w - 28, 18},
         L"ENTER / ERASE : confirmer l'effacement de cette plage", 8, muted, FW_SEMIBOLD,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    return;
}

void activateKeygroupsSoft(int soft) {
    if (soft == 3) {
        showSurfacePrograms();
        return;
    }
    const auto snapshot = engine.snapshot();
    if (!snapshot.programs[snapshot.program].keyZones) {
        status = L"Ouvre un Program Keygroup.";
        return;
    }
    if (soft == 0)
        loadSurfaceLayer(selected, 0);
    else if (soft == 1)
        showSurfaceBrowser(1);
    else
        engine.trigger(selected);
    return;
}

void activateSampleSoft(int display, int soft) {
    auto& binding = surface.displays[display];
    if (display == 1 && surface.displays[0].module == lab::DisplayModule::Keygroups && binding.page == 4 &&
        soft == 3)
        loadSurfaceLayer(binding.pad, std::clamp(binding.slot, 0, lab::PadLayers - 1));
    else if (binding.page >= 7)
        binding.page = 7 + soft;
    else if (surface.shift)
        binding.page = std::array<int, 4>{2, 5, 6, 4}[soft];
    else
        binding.page = soft < 2 ? soft : soft == 2 ? 3 : 4;
    return;
}

void activateColorEditorSoft(int display, int soft) {
    auto snapshot = engine.snapshot();
    if (display == 0) {
        if (soft == 0)
            turnSurfaceQLink(0, 0, 1);
        else if (soft == 1) {
            colorAllPads = !colorAllPads;
        } else if (soft == 2)
            setSurfaceColorRatio(
                0, 2,
                snapshot.programs[snapshot.program].emptyPadColor == lab::EmptyPadColorMode::Dim ? 0. : 1.);
        else
            setSurfaceColorRatio(
                0, 3, snapshot.programs[snapshot.program].padOffColor == lab::PadOffColorMode::Dim ? 0. : 1.);
    } else {
        if (soft == 0)
            turnSurfaceQLink(1, 0, 1);
        else if (soft == 1) {
            selectPad((selected + 1) % lab::Pads);
        } else if (soft == 2)
            applySurfaceColor(selected);
        else {
            engine.resetProgramPadColors();
            colorSelection = 3;
            markProjectDirty();
            status = L"Color Editor — couleur KICK par défaut appliquée aux seize pads.";
        }
    }
    return;
}

void activateEditOperationsSoft(int display, int soft) {
    if (display == 0) {
        if (soft == 0) {
            editPadRole = 0;
            selectPad(editSourcePad);
        } else if (soft == 1) {
            editPadRole = 1;
            selectPad(editDestinationPad);
        } else if (soft == 2)
            copyEditPad();
        else
            deleteEditPad();
    } else {
        auto snapshot = engine.snapshot();
        if (soft == 0) {
            eraseSequence = snapshot.sequence;
            eraseTrack = stepTrack;
            const int total = snapshot.sequences[eraseSequence].bars * lab::Steps;
            eraseStartStep = std::clamp(eraseStartStep, 0, total - 1);
            eraseEndStep = std::clamp(eraseEndStep, eraseStartStep, total - 1);
        } else if (soft == 1) {
            eraseStartStep = 0;
            eraseEndStep = snapshot.sequences[eraseSequence].bars * lab::Steps - 1;
        } else if (soft == 2) {
            eraseSequence = snapshot.sequence;
            eraseStartStep = snapshot.viewBar * lab::Steps;
            eraseEndStep = std::min(snapshot.sequences[eraseSequence].bars * lab::Steps - 1,
                                    eraseStartStep + lab::Steps - 1);
        } else
            eraseEditNotes();
    }
    return;
}
