// SPDX-License-Identifier: AGPL-3.0-or-later
// App member functions for the common KICK mouse/keyboard/MIDI surface.
const std::array<std::wstring, 16> surfaceMenuLabels = {
    L"Browser",   L"Track Mixer", L"Track Mutes",  L"Sequences",   L"List Edit",     L"Pad Mixer",
    L"Pad Mutes", L"Songs",       L"Color Editor", L"Sampler",     L"Sample Editor", L"Pad Edit",
    L"Pad Notes", L"Looper",      L"Q-Links",      L"MIDI Control"};
const std::array<std::wstring, lab::MidiCommandCount> midiCommandLabels = {L"Play / Pause",
                                                                           L"Stop",
                                                                           L"Shift",
                                                                           L"Enter",
                                                                           L"Haut",
                                                                           L"Bas",
                                                                           L"Gauche",
                                                                           L"Droite",
                                                                           L"Écran A",
                                                                           L"Écran B",
                                                                           L"Rotation 4D",
                                                                           L"Retour / Escape",
                                                                           L"Soft 1",
                                                                           L"Soft 2",
                                                                           L"Soft 3",
                                                                           L"Soft 4",
                                                                           L"Soft 5",
                                                                           L"Soft 6",
                                                                           L"Soft 7",
                                                                           L"Soft 8",
                                                                           L"Groupe A",
                                                                           L"Groupe B",
                                                                           L"Groupe C",
                                                                           L"Groupe D",
                                                                           L"Groupe E",
                                                                           L"Groupe F",
                                                                           L"Groupe G",
                                                                           L"Groupe H",
                                                                           L"Pad Mode",
                                                                           L"Keyboard",
                                                                           L"Chords",
                                                                           L"Step",
                                                                           L"Restart",
                                                                           L"Erase",
                                                                           L"Tap",
                                                                           L"Follow",
                                                                           L"Record",
                                                                           L"Fixed Velocity",
                                                                           L"Scene",
                                                                           L"Pattern",
                                                                           L"Events",
                                                                           L"Variation",
                                                                           L"Duplicate",
                                                                           L"Select",
                                                                           L"Solo",
                                                                           L"Mute",
                                                                           L"Volume",
                                                                           L"Swing",
                                                                           L"Tempo",
                                                                           L"Note Repeat",
                                                                           L"Lock",
                                                                           L"Pitch",
                                                                           L"Mod",
                                                                           L"Perform",
                                                                           L"Notes",
                                                                           L"Channel / MIDI",
                                                                           L"Plug-in / Instance",
                                                                           L"Ideas / Song",
                                                                           L"Mixer",
                                                                           L"Browser",
                                                                           L"Sampling",
                                                                           L"File / Save",
                                                                           L"Settings",
                                                                           L"Auto",
                                                                           L"Macro / Set",
                                                                           L"Soft 9",
                                                                           L"Soft 10",
                                                                           L"Soft 11",
                                                                           L"Soft 12",
                                                                           L"Soft 13",
                                                                           L"Soft 14",
                                                                           L"Soft 15",
                                                                           L"Soft 16",
                                                                           L"Slide",
                                                                           L"Copy",
                                                                           L"Paste"};

int routingBus = 0, routingSlot = 0, routingParameter = 0;

// The two KICK page displays use all the horizontal room up to the identity
// column. Four context knobs remain physically attached to each page.
static constexpr int SurfaceFirstX = 278, SurfaceGap = 566, SurfaceY = 38, SurfaceDisplayWidth = 552,
                     SurfaceContentWidth = 524;
int surfaceX(int display) const {
    return SurfaceFirstX + display * SurfaceGap;
}
Box surfaceModuleBox(int display) const {
    return {surfaceX(display) - 6, SurfaceY - 12, SurfaceDisplayWidth + 12, 374};
}
Box surfaceDisplayBox(int display) const {
    return {surfaceX(display), SurfaceY, SurfaceDisplayWidth, 294};
}
Box surfaceDisplayItemBox(int display, int local) const {
    return {surfaceX(display) + 14 + (local % 2) * 268, SurfaceY + 46 + (local / 2) * 56, 256, 46};
}
Box surfaceKnobBox(int display, int knob) const {
    return {surfaceX(display) + 25 + knob * 138, SurfaceY + 300, 88, 54};
}
Box surfaceSoftButtonBox(int display, int buttonIndex) const {
    return {surfaceX(display) + buttonIndex * 138, 4, 128, 27};
}
Box surfacePagePreviousBox(int display) const {
    return {surfaceX(display) + SurfaceDisplayWidth - 88, SurfaceY + 8, 28, 24};
}
Box surfacePageNextBox(int display) const {
    return {surfaceX(display) + SurfaceDisplayWidth - 54, SurfaceY + 8, 28, 24};
}

int surfaceDragDisplay = -1, surfaceDragKnob = -1, surfaceDragStartY = 0, surfaceDragLastStep = 0;

void showSurfaceMenu(int display) {
    display = std::clamp(display, 0, 1);
    surface.bindDisplay(display, lab::DisplayModule::Menu);
    const int other = 1 - display;
    if (surface.displays[other].module == lab::DisplayModule::Inserts)
        surface.setDisplayPage(other, 0);
    surface.focusDisplay(display);
}

void showSurfaceHome() {
    for (int display = 0; display < lab::SurfaceDisplays; ++display)
        surface.bindDisplay(display, lab::DisplayModule::Menu);
    surface.focusDisplay(0);
    status = L"Menu KICK — les deux écrans sont revenus à l'accueil.";
}

void selectTrack(int track) {
    stepTrack = std::clamp(track, 0, lab::Pads - 1);
    selected = stepTrack;
    surface.selectPad(selected);
    engine.selectTrack(stepTrack);
    for (auto& binding : surface.displays)
        if (binding.module == lab::DisplayModule::Events)
            binding.pad = stepTrack;
}

void selectGroupBlock(int group) {
    group = std::clamp(group, 0, lab::Groups - 1);
    const auto before = engine.snapshot();
    std::wstring prefix;
    if (duplicateSourceSequence >= 0) {
        engine.copySequence(duplicateSourceSequence, group);
        markProjectDirty();
        prefix = L"Pattern " + number(duplicateSourceSequence + 1) + L" copié vers " +
                 std::wstring(1, wchar_t(L'A' + group)) + L". ";
        duplicateSourceSequence = -1;
    }
    editBlock = group;
    editMeasure = 0;
    engine.setGroup(group);
    markProjectDirty();
    const auto after = engine.snapshot();
    padGroup = group;
    programSelected = after.sequences[group].program;
    if (before.playing && after.group != group)
        status = prefix + L"Bloc " + std::wstring(1, wchar_t(L'A' + group)) +
                 L" en attente — changement à la fin du pattern courant.";
    else
        status = prefix + L"Pattern " + std::wstring(1, wchar_t(L'A' + group)) + L" actif — Program : " +
                 wide(after.programs[after.program].name) + L".";
}

static constexpr std::array<int, 5> MetronomeDivisions{0, 2, 4, 8, 16};

struct ListEditItem {
    bool melodic = false;
    int track = 0, step = 0, note = -1;
    lab::StepEvent event{};
};

static constexpr std::array<double lab::EnvelopeSettings::*, 4> EnvelopePageControls{
    &lab::EnvelopeSettings::attack, &lab::EnvelopeSettings::hold, &lab::EnvelopeSettings::decay,
    &lab::EnvelopeSettings::sustain};
static constexpr int ProgramEditPages = 11;
static constexpr std::array<int, 4> ClipLaunchDivisions{0, 1, 4, 16};

void closeSurfaceModule() {
    const int display = surface.focusedDisplay;
    const auto module = surface.displays[display].module;
    if (module == lab::DisplayModule::MacroMotion) {
        showMacros(0);
        return;
    }
    if (module == lab::DisplayModule::InsertCatalog || module == lab::DisplayModule::Inserts) {
        showFxPads(true);
        return;
    }
    if (module == lab::DisplayModule::InsertPads && fxChoosingSlot) {
        showFxPads();
        return;
    }
    if (module == lab::DisplayModule::Browser) {
        stopBrowserPreview();
        if (hasBrowserReturn) {
            surface = beforeBrowser;
            surface.selectPad(selected);
            hasBrowserReturn = false;
            return;
        }
    }
    if (module != lab::DisplayModule::Menu)
        showSurfaceHome();
    else
        status = L"KICK / Retour — aucun écran enfant ouvert.";
}

void writeTrackAutomationPoint(int track) {
    if (!automationWrite)
        return;
    auto snapshot = workspaceSnapshot();
    track = std::clamp(track, 0, lab::Pads - 1);
    const int step = snapshot.playing && (editBlock < 0 || editBlock == snapshot.group)
                         ? snapshot.playBar * lab::Steps + std::max(0, snapshot.step)
                         : snapshot.viewBar * lab::Steps + std::clamp(eventStep, 0, lab::Steps - 1);
    const auto& value = snapshot.sequences[snapshot.sequence].tracks[track];
    const auto parameter =
        mixerParameter == 0 ? lab::TrackAutomationParameter::Level : lab::TrackAutomationParameter::Pan;
    engine.setTrackAutomationPoint(
        track, step, parameter, mixerParameter == 0 ? value.level : (value.pan + 1.) * .5, snapshot.sequence);
    markProjectDirty();
    status = L"AUTO WRITE · pattern " + number(snapshot.sequence + 1) + L" · piste " + number(track + 1) +
             L" · " + listEditTimeText(step) + L" · " + (mixerParameter == 0 ? L"LEVEL" : L"PAN");
}

void writeEffectAutomationPoint(int pad, int slot, int parameter, double ratio) {
    lastEffectPad = pad;
    lastEffectSlot = slot;
    lastEffectParameter = parameter;
    if (!automationWrite)
        return;
    const auto snapshot = workspaceSnapshot();
    const int step = snapshot.playing && (editBlock < 0 || editBlock == snapshot.group)
                         ? snapshot.playBar * lab::Steps + std::max(0, snapshot.step)
                         : snapshot.viewBar * lab::Steps + std::clamp(eventStep, 0, lab::Steps - 1);
    engine.setEffectAutomationPoint(pad, slot, parameter, step, ratio, snapshot.sequence);
    markProjectDirty();
    status = L"AUTO FX · pattern " + number(snapshot.sequence + 1) + L" · pad " + number(pad + 1) +
             L" · slot " + number(slot + 1) + L" · " +
             wide(lab::insertParameterName(snapshot.edits[pad].inserts[slot].effect, parameter));
}

void handleAutomationCommand(bool clear) {
    const auto module = surface.displays[surface.focusedDisplay].module;
    if (clear && (module == lab::DisplayModule::MacroMotion ||
                  (module == lab::DisplayModule::LpdPage && lpdPage >= 4 && lpdPage <= 5))) {
        engine.clearMacroAutomation(motionIndex(), workspaceSnapshot().sequence);
        markProjectDirty();
        return;
    }
    if (clear && module == lab::DisplayModule::LpdPage && lpdPage < 6) {
        const auto target = lpdPageTarget(engine.snapshot(), lpdPage, selectedMacro);
        using Parameter = lab::QLinkParameter;
        if (target.parameter == Parameter::Insert)
            engine.clearEffectAutomation(target.pad, target.slot, target.control);
        else if (target.parameter == Parameter::TrackLevel || target.parameter == Parameter::TrackPan)
            engine.clearTrackAutomation(target.pad, target.parameter == Parameter::TrackLevel
                                                        ? lab::TrackAutomationParameter::Level
                                                        : lab::TrackAutomationParameter::Pan);
        else
            return;
        markProjectDirty();
        status = L"Automation de M" + number(selectedMacro + 1) + L" effacée du pattern actif.";
        return;
    }
    if (clear && module == lab::DisplayModule::Inserts && lastEffectPad >= 0) {
        engine.clearEffectAutomation(lastEffectPad, lastEffectSlot, lastEffectParameter);
        markProjectDirty();
        status = L"Automation du dernier paramètre FX touché effacée.";
        return;
    }
    if (clear) {
        engine.clearTrackAutomation(stepTrack, mixerParameter == 0 ? lab::TrackAutomationParameter::Level
                                                                   : lab::TrackAutomationParameter::Pan);
        markProjectDirty();
        status = L"Automation " + std::wstring(mixerParameter == 0 ? L"LEVEL" : L"PAN") +
                 L" effacée pour la piste " + number(stepTrack + 1) + L".";
        return;
    }
    automationWrite = !automationWrite;
    status = automationWrite
                 ? L"AUTO WRITE actif — LEVEL, PAN, paramètres FX et macros sont enregistrés par step."
                 : L"AUTO WRITE arrêté — les automations restent lues.";
}

void setSurfaceQLink(int display, int knob, double ratio) {
    if (display < 0 || display >= lab::SurfaceDisplays || knob < 0 || knob >= lab::SurfaceQLinks)
        return;
    auto& binding = surface.displays[display];
    ratio = std::clamp(ratio, 0., 1.);
    if (binding.module == lab::DisplayModule::LpdPage) {
        setLpdPageControl(engine.snapshot(), display * 4 + knob, ratio);
        return;
    }
    if (binding.module == lab::DisplayModule::Routing) {
        setRoutingRatio(display, knob, ratio);
        return;
    }
    if (binding.module == lab::DisplayModule::Sample) {
        setSurfaceProgramRatio(display, knob, ratio);
        return;
    }
    if (binding.module == lab::DisplayModule::MacroMotion) {
        if (display == 0)
            setMacroMotionRatio(knob, ratio);
        return;
    }
    if (binding.module == lab::DisplayModule::Volume) {
        setVolumeKnob(knob, ratio);
        return;
    }
    if (binding.module == lab::DisplayModule::Keygroups) {
        setKeyZoneRatio(knob, ratio);
        return;
    }
    if (binding.module == lab::DisplayModule::Events ||
        (binding.module == lab::DisplayModule::Sequencer && display == 1)) {
        setSurfaceEventRatio(display, knob, ratio);
        return;
    }
    if (binding.module == lab::DisplayModule::Metronome) {
        setMetronomeRatio(knob, ratio);
        return;
    }
    if (binding.module == lab::DisplayModule::LoopPoints) {
        const auto snapshot = engine.snapshot();
        setLoopPoint(knob, int(std::lround(ratio * (snapshot.sequences[snapshot.sequence].bars - 1))));
        return;
    }
    if (binding.module == lab::DisplayModule::Looper) {
        if (knob == 0)
            looperBars = 1 + int(std::lround(ratio * (lab::MaxCaptureBars - 1)));
        return;
    }
    if (binding.module == lab::DisplayModule::Swing) {
        setSwingKnob(knob, ratio);
        return;
    }
    if (binding.module == lab::DisplayModule::FixedVelocity) {
        if (knob == 0)
            fixedVelocity = int(std::lround(ratio * 127));
        return;
    }
    if (binding.module == lab::DisplayModule::NoteRepeat) {
        if (knob == 0)
            engine.setRepeatDivision(4 << int(std::lround(ratio * 3)));
        return;
    }
    if (binding.module == lab::DisplayModule::Variation) {
        setVariationKnob(knob, ratio);
        return;
    }
    if (binding.module == lab::DisplayModule::ListEdit) {
        setListEditRatio(display, knob, ratio);
        return;
    }
    if (binding.module == lab::DisplayModule::ColorEditor) {
        setSurfaceColorRatio(display, knob, ratio);
        return;
    }
    if (binding.module == lab::DisplayModule::EditOperations) {
        setEditOperationRatio(display, knob, ratio);
        return;
    }
    if (binding.module == lab::DisplayModule::AudioTimeline) {
        editAudioRegion(binding.page, knob, ratio, false);
        return;
    }
    if (binding.module == lab::DisplayModule::MidiProgram && knob < 2) {
        setMidiProgramKnob(knob, ratio);
        return;
    }
    if (binding.module == lab::DisplayModule::Tempo) {
        setTempoKnob(knob, ratio, binding);
        return;
    }
    if (binding.module == lab::DisplayModule::Sequencer) {
        setSequencerKnob(display, knob, ratio);
        return;
    }
    if (binding.module == lab::DisplayModule::Mixer) {
        setMixerKnob(display, knob, ratio);
        return;
    }
    if (binding.module == lab::DisplayModule::PadMixer) {
        setPadMixerKnob(display, knob, ratio);
        return;
    }
    if (binding.module == lab::DisplayModule::Chords) {
        setChordRatio(knob, ratio);
        return;
    }
    if (binding.module == lab::DisplayModule::PadPerform) {
        setPadPerformKnob(knob, ratio);
        return;
    }
    if (binding.module == lab::DisplayModule::NextSequence) {
        setNextSequenceKnob(knob, ratio);
        return;
    }
    if (binding.module == lab::DisplayModule::Song) {
        setSongKnob(knob, ratio);
        return;
    }
    if (binding.module != lab::DisplayModule::Inserts)
        return;
    const int pad = std::clamp(binding.pad, 0, lab::Pads - 1),
              slot = std::clamp(binding.slot, 0, lab::InsertSlots - 1);
    const int parameter = binding.parameterForKnob(knob);
    const int program = workspaceProgram();
    auto edit = engine.padEdit(pad, program);
    auto& insert = edit.inserts[slot];
    if (parameter >= 0 && parameter < lab::insertParameterCount(insert.effect)) {
        insert.parameters[parameter] = ratio;
        engine.setEdit(pad, edit, program);
        markProjectDirty();
        writeEffectAutomationPoint(pad, slot, parameter, ratio);
    }
}

void turnSurfaceQLink(int display, int knob, int delta) {
    if (display < 0 || display >= lab::SurfaceDisplays || knob < 0 || knob >= lab::SurfaceQLinks || !delta)
        return;
    auto& binding = surface.displays[display];
    if (binding.module == lab::DisplayModule::MacroMotion) {
        turnMacroMotionKnob(display, knob, delta);
        return;
    }
    if (binding.module == lab::DisplayModule::LpdPage) {
        moveLpdPageControl(display * 4 + knob, delta * .01);
        return;
    }
    if (binding.module == lab::DisplayModule::Volume) {
        if (knob == 0)
            setSurfaceQLink(display, 0, (std::round(engine.snapshot().volume * 100.) + delta) / 100.);
        return;
    }
    if (binding.module == lab::DisplayModule::Keygroups) {
        turnKeygroupsKnob(knob, delta);
        return;
    }
    if (binding.module == lab::DisplayModule::Events ||
        (binding.module == lab::DisplayModule::Sequencer && display == 1)) {
        turnEventsKnob(display, knob, delta, binding);
        return;
    }
    if (binding.module == lab::DisplayModule::LoopPoints) {
        turnLoopPointsKnob(knob, delta);
        return;
    }
    if (binding.module == lab::DisplayModule::Metronome) {
        turnMetronomeKnob(knob, delta);
        return;
    }
    if (binding.module == lab::DisplayModule::Looper) {
        if (knob == 0)
            looperBars = std::clamp(looperBars + delta, 1, lab::MaxCaptureBars);
        return;
    }
    if (binding.module == lab::DisplayModule::Swing) {
        turnSwingKnob(knob, delta);
        return;
    }
    if (binding.module == lab::DisplayModule::FixedVelocity) {
        if (knob == 0)
            fixedVelocity = std::clamp(fixedVelocity + delta, 0, 127);
        return;
    }
    if (binding.module == lab::DisplayModule::NoteRepeat) {
        turnNoteRepeatKnob(knob, delta);
        return;
    }
    if (binding.module == lab::DisplayModule::Variation) {
        turnVariationKnob(knob, delta);
        return;
    }
    if (binding.module == lab::DisplayModule::ListEdit) {
        turnListEditKnob(display, knob, delta);
        return;
    }
    if (binding.module == lab::DisplayModule::ColorEditor) {
        turnColorEditorKnob(display, knob, delta);
        return;
    }
    if (binding.module == lab::DisplayModule::EditOperations) {
        turnEditOperationsKnob(display, knob, delta);
        return;
    }
    if (binding.module == lab::DisplayModule::Routing) {
        turnRoutingKnob(display, knob, delta);
        return;
    }
    if (binding.module == lab::DisplayModule::Mixer) {
        turnMixerKnob(display, knob, delta);
        return;
    }
    if (binding.module == lab::DisplayModule::PadMixer) {
        turnPadMixerKnob(display, knob, delta);
        return;
    }
    if (binding.module == lab::DisplayModule::Sample) {
        turnSampleKnob(display, knob, delta, binding);
        return;
    }
    if (binding.module == lab::DisplayModule::AudioTimeline) {
        editAudioRegion(binding.page, knob, delta, true);
        return;
    }
    if (binding.module == lab::DisplayModule::MidiProgram && knob < 2) {
        turnMidiProgramKnob(knob, delta);
        return;
    }
    if (binding.module == lab::DisplayModule::Tempo) {
        turnTempoKnob(knob, delta, binding);
        return;
    }
    if (binding.module == lab::DisplayModule::Sequencer) {
        turnSequencerKnob(display, knob, delta);
        return;
    }
    if (binding.module == lab::DisplayModule::Chords) {
        turnChordsKnob(knob, delta);
        return;
    }
    if (binding.module == lab::DisplayModule::PadPerform) {
        turnPadPerformKnob(knob, delta);
        return;
    }
    if (binding.module == lab::DisplayModule::NextSequence) {
        turnNextSequenceKnob(knob, delta);
        return;
    }
    if (binding.module == lab::DisplayModule::Song) {
        turnSongKnob(knob, delta);
        return;
    }
    if (binding.module != lab::DisplayModule::Inserts)
        return;
    const int pad = std::clamp(binding.pad, 0, lab::Pads - 1),
              slot = std::clamp(binding.slot, 0, lab::InsertSlots - 1);
    const auto insert = engine.padEdit(pad, workspaceProgram()).inserts[slot];
    const int parameter = binding.parameterForKnob(knob);
    if (parameter < 0 || parameter >= lab::insertParameterCount(insert.effect))
        return;
    const double units = insertUsesBipolarPercent(insert.effect, parameter) ? 200. : 100.;
    const double value =
        std::clamp((std::round(insert.parameters[parameter] * units) + delta) / units, 0., 1.);
    setSurfaceQLink(display, knob, value);
    markProjectDirty();
    writeEffectAutomationPoint(pad, slot, parameter, value);
}

void surfacePointer(int y) {
    if (surfaceDragDisplay < 0)
        return;
    const int step = (surfaceDragStartY - y) / 4;
    if (step != surfaceDragLastStep) {
        dispatch(
            {lab::SurfaceAction::QLinkTurn, surfaceDragKnob, step - surfaceDragLastStep, surfaceDragDisplay});
        surfaceDragLastStep = step;
    }
}

void selectSurfaceMenu(int item) {
    item = std::clamp(item, 0, 15);
    const int display = item / 8;
    surface.menuSelections[display] = item % 8;
    surface.focusDisplay(display);
}

void moveSurfaceMenu(int dx, int dy) {
    const auto module = surface.displays[surface.focusedDisplay].module;
    using Module = lab::DisplayModule;
    if (module == Module::InsertPads) {
        moveInsertPadsMenu(dx, dy);
        return;
    }
    if (module == Module::InsertCatalog) {
        moveInsertCatalogMenu(dx, dy);
        return;
    }
    if (module == Module::Inserts) {
        moveInsertsMenu(dx, dy);
        return;
    }
    if (module == Module::Settings) {
        moveSettingsMenu(dx, dy);
        return;
    }
    if (module == lab::DisplayModule::Sequencer && surface.focusedDisplay == 0) {
        moveSequencerMenu(dx, dy);
        return;
    }
    if (module == lab::DisplayModule::QLinks) {
        turnSurfaceMenu(dx + dy);
        return;
    }
    if (module == lab::DisplayModule::Keygroups) {
        selectKeyZone(selected + dx + dy * 2);
        return;
    }
    if (module == lab::DisplayModule::Programs) {
        moveProgramsMenu(dx, dy);
        return;
    }
    if (module == lab::DisplayModule::Browser) {
        moveBrowserMenu(dx, dy);
        return;
    }
    if (module == lab::DisplayModule::TrackMute) {
        moveTrackMuteMenu(dx, dy);
        return;
    }
    if (module == lab::DisplayModule::Routing) {
        if (dx || dy)
            routingSoft(surface.focusedDisplay, dx + dy > 0 ? 1 : 0);
        return;
    }
    if (module == lab::DisplayModule::Mixer) {
        moveMixerMenu(dx, dy);
        return;
    }
    if (module == lab::DisplayModule::PadMixer) {
        movePadMixerMenu(dx, dy);
        return;
    }
    if (module == lab::DisplayModule::PadMute) {
        selectPad(std::clamp(selected + dx + dy * 4, 0, lab::Pads - 1));
        surface.focusDisplay(selected / 8);
        return;
    }
    if (module == lab::DisplayModule::NextSequence) {
        moveNextSequenceMenu(dx, dy);
        return;
    }
    if (module == lab::DisplayModule::Chords) {
        moveChordsMenu(dx, dy);
        return;
    }
    if (module == lab::DisplayModule::PadPerform) {
        movePadPerformMenu(dx, dy);
        return;
    }
    if (module == lab::DisplayModule::Song) {
        moveSongMenu(dx, dy);
        return;
    }
    if (module == lab::DisplayModule::Events) {
        moveEventsMenu(dx, dy);
        return;
    }
    if (module == lab::DisplayModule::Sequencer && surface.focusedDisplay == 1) {
        eventStep = std::clamp(eventStep + dx + 8 * dy, 0, lab::Steps - 1);
        return;
    }
    if (isSurfacePerformancePage(module)) {
        turnSurfaceQLink(surface.focusedDisplay, 0, dx + dy);
        return;
    }
    if (module == lab::DisplayModule::ListEdit) {
        if (dx || dy)
            moveListEditSelection(dx ? dx : dy);
        return;
    }
    if (module == lab::DisplayModule::ColorEditor) {
        moveColorEditorMenu(dx, dy);
        return;
    }
    if (module == lab::DisplayModule::EditOperations) {
        moveEditOperationsMenu(dx, dy);
        return;
    }
    if (isMidiControl(module) && dx) {
        moveMidiControlMenu(dx, module);
        return;
    }
    if (module == lab::DisplayModule::Sample && dx) {
        auto& binding = surface.displays[surface.focusedDisplay];
        binding.page = std::clamp(binding.page + (dx > 0 ? 1 : -1), 0, ProgramEditPages - 1);
        return;
    }
    if (module == lab::DisplayModule::Tempo) {
        moveTempoMenu(dx, dy);
        return;
    }

    if (module != lab::DisplayModule::Menu)
        return;
    const int first = surface.focusedDisplay * 8;
    int local = surface.menuSelections[surface.focusedDisplay];
    int row = local / 2, col = local % 2;
    col = std::clamp(col + dx, 0, 1);
    row = std::clamp(row + dy, 0, 3);
    selectSurfaceMenu(first + row * 2 + col);
}

void turnSurfaceMenu(int delta) {
    if (!delta)
        return;
    const auto module = surface.displays[surface.focusedDisplay].module;
    if (module == lab::DisplayModule::InsertPads) {
        turnInsertPadsMenu(delta);
        return;
    }
    if (module == lab::DisplayModule::InsertCatalog) {
        moveFxCatalog(delta);
        return;
    }
    if (module == lab::DisplayModule::Settings) {
        turnSettingsMenu(delta);
        return;
    }
    if (module == lab::DisplayModule::QLinks) {
        const int first = surface.focusedDisplay * 4;
        selectedQLink = std::clamp(std::clamp(selectedQLink, first, first + 3) + delta, first, first + 3);
        return;
    }
    if (module == lab::DisplayModule::Keygroups) {
        selectKeyZone(selected + delta);
        return;
    }
    if (module == lab::DisplayModule::Programs) {
        const int first = surface.focusedDisplay * 8;
        programSelected = std::clamp(programSelected + (delta > 0 ? 1 : -1), first, first + 7);
        return;
    }
    if (module == lab::DisplayModule::Browser) {
        moveSurfaceBrowserSelection(surface.focusedDisplay, delta);
        return;
    }
    if (module == lab::DisplayModule::TrackMute) {
        const int first = surface.focusedDisplay * 8;
        selectTrack(std::clamp(stepTrack + (delta > 0 ? 1 : -1), first, first + 7));
        return;
    }
    if (module == lab::DisplayModule::Routing) {
        if (delta)
            routingSoft(surface.focusedDisplay, delta > 0 ? 1 : 0);
        return;
    }
    if (module == lab::DisplayModule::Mixer) {
        mixerBank = std::clamp(mixerBank + (delta > 0 ? 1 : -1), 0, 1);
        showSurfaceMixer();
        return;
    }
    if (module == lab::DisplayModule::PadMixer) {
        padMixerBank = std::clamp(padMixerBank + (delta > 0 ? 1 : -1), 0, 1);
        showSurfacePadMixer();
        return;
    }
    if (module == lab::DisplayModule::PadMute) {
        selectPad(std::clamp(selected + (delta > 0 ? 1 : -1), 0, lab::Pads - 1));
        surface.focusDisplay(selected / 8);
        return;
    }
    if (module == lab::DisplayModule::NextSequence) {
        turnSurfaceQLink(surface.focusedDisplay, 0, delta);
        return;
    }
    if (module == lab::DisplayModule::Chords) {
        turnSurfaceQLink(surface.focusedDisplay, 0, delta);
        return;
    }
    if (module == lab::DisplayModule::PadPerform) {
        turnSurfaceQLink(surface.focusedDisplay, 2, delta);
        return;
    }
    if (module == lab::DisplayModule::Song) {
        turnSurfaceQLink(surface.focusedDisplay, 2, delta);
        return;
    }
    if (module == lab::DisplayModule::Events) {
        turnEventsMenu(delta);
        return;
    }
    if (module == lab::DisplayModule::Sequencer) {
        turnSequencerMenu(delta);
        return;
    }
    if (isSurfacePerformancePage(module)) {
        turnSurfaceQLink(surface.focusedDisplay, 0, delta);
        return;
    }
    if (module == lab::DisplayModule::ListEdit) {
        moveListEditSelection(delta);
        return;
    }
    if (module == lab::DisplayModule::ColorEditor) {
        turnSurfaceQLink(0, 0, delta);
        return;
    }
    if (module == lab::DisplayModule::EditOperations) {
        turnSurfaceQLink(surface.focusedDisplay, surface.focusedDisplay ? 2 : editPadRole, delta);
        return;
    }
    if (module == lab::DisplayModule::Tempo) {
        turnSurfaceQLink(surface.focusedDisplay, 0, delta);
        return;
    }
    if (module == lab::DisplayModule::Inserts) {
        turnInsertsMenu(delta);
        return;
    }
    if (module != lab::DisplayModule::Menu)
        return;
    int item = surface.focusedDisplay * 8 + surface.menuSelections[surface.focusedDisplay];
    selectSurfaceMenu(std::clamp(item + (delta > 0 ? 1 : -1), 0, 15));
}

void activateSurfaceMenu() {
    const auto module = surface.displays[surface.focusedDisplay].module;
    if (module == lab::DisplayModule::InsertPads) {
        activateInsertPadsMenu();
        return;
    }
    if (module == lab::DisplayModule::InsertCatalog) {
        confirmFxCatalog();
        return;
    }
    if (module == lab::DisplayModule::Inserts) {
        openFxCatalog();
        return;
    }
    if (module == lab::DisplayModule::Settings) {
        activateSettingsMenu();
        return;
    }
    if (surface.displays[surface.focusedDisplay].module == lab::DisplayModule::QLinks) {
        const int first = surface.focusedDisplay * 4;
        chooseQLinkTarget(std::clamp(selectedQLink, first, first + 3));
        return;
    }
    if (surface.displays[1].module == lab::DisplayModule::Sequencer && surface.focusedDisplay == 1) {
        dispatch({lab::SurfaceAction::StepToggle, stepTrack, eventStep});
        return;
    }
    if (surface.displays[surface.focusedDisplay].module == lab::DisplayModule::Keygroups) {
        activateKeygroupsMenu();
        return;
    }
    if (surface.displays[surface.focusedDisplay].module == lab::DisplayModule::Programs) {
        assignSelectedProgram();
        return;
    }
    if (module == lab::DisplayModule::Browser) {
        activateBrowserMenu();
        return;
    }
    if (surface.displays[surface.focusedDisplay].module == lab::DisplayModule::TrackMute) {
        toggleTrackMute(stepTrack);
        return;
    }
    if (surface.displays[surface.focusedDisplay].module == lab::DisplayModule::Routing) {
        routingSoft(surface.focusedDisplay, 2);
        return;
    }
    if (surface.displays[surface.focusedDisplay].module == lab::DisplayModule::Mixer) {
        selectTrack(mixerTrackFor(surface.focusedDisplay, 0));
        return;
    }
    if (surface.displays[surface.focusedDisplay].module == lab::DisplayModule::PadMixer) {
        selectPad(padMixerPadFor(surface.focusedDisplay, 0));
        return;
    }
    if (surface.displays[surface.focusedDisplay].module == lab::DisplayModule::PadMute) {
        toggleProgramPadMute(selected);
        return;
    }
    if (surface.displays[surface.focusedDisplay].module == lab::DisplayModule::Song) {
        activateSongMenu();
        return;
    }
    if (surface.displays[surface.focusedDisplay].module == lab::DisplayModule::Events) {
        dispatch({lab::SurfaceAction::StepToggle, stepTrack, eventStep});
        return;
    }
    if (surface.displays[surface.focusedDisplay].module == lab::DisplayModule::ListEdit) {
        activateListEditMenu();
        return;
    }
    if (surface.displays[surface.focusedDisplay].module == lab::DisplayModule::ColorEditor) {
        applySurfaceColor(selected);
        return;
    }
    if (surface.displays[surface.focusedDisplay].module == lab::DisplayModule::EditOperations) {
        activateEditOperationsMenu();
        return;
    }

    if (surface.displays[surface.focusedDisplay].module != lab::DisplayModule::Menu)
        return;
    const int item = surface.focusedDisplay * 8 + surface.menuSelections[surface.focusedDisplay];
    if (item == 0) {
        showSurfaceBrowser(surface.focusedDisplay);
        return;
    }
    if (item == 1) {
        showSurfaceMixer(0);
        return;
    }
    if (item == 2) {
        showSurfaceTrackMute();
        return;
    }
    if (item == 3) {
        showSurfaceNextSequence(surface.focusedDisplay);
        return;
    }
    if (item == 4) {
        showSurfaceListEdit();
        return;
    }
    if (item == 5) {
        showSurfacePadMixer(0);
        return;
    }
    if (item == 6) {
        showSurfacePadMute();
        return;
    }
    if (item == 7) {
        showSurfaceSong(surface.focusedDisplay);
        return;
    }
    if (item == 8) {
        showSurfaceColorEditor();
        return;
    }
    if (item == 11) {
        showSurfaceProgram(surface.focusedDisplay);
        return;
    }
    if (item == 12) {
        showSurfacePadPerform(surface.focusedDisplay);
        return;
    }
    if (item == 13) {
        showLooper();
        return;
    }
    if (item == 14) {
        showQLinks();
        return;
    }
    if (item == 15) {
        showSurfaceMidiControl(surface.focusedDisplay);
        return;
    }
    if (item == 9) {
        showSampler();
        return;
    }
    if (item == 10) {
        openSampleEditor();
        return;
    }
    status = L"KICK / " + surfaceMenuLabels[item] +
             L" sélectionné — module original pas encore relié à cette base Windows.";
}

bool surfaceWheel(int x, int y, int delta) {
    if (tab != 0)
        return false;
    if (sequencerView && sequencerPanelBox().contains(x, y)) {
        const auto snapshot = engine.snapshot();
        selectStepBar(snapshot.viewBar + (delta < 0 ? 1 : -1));
        return true;
    }
    for (int display = 0; display < 2; ++display)
        for (int knob = 0; knob < 4; ++knob)
            if (surfaceKnobBox(display, knob).contains(x, y)) {
                surface.focusDisplay(display);
                dispatch({lab::SurfaceAction::QLinkTurn, knob, delta > 0 ? 1 : -1, display});
                return true;
            }
    for (int macro = 0; macro < 8; ++macro)
        if (brandMacroBox(macro).contains(x, y)) {
            const double change = delta > 0 ? .01 : -.01;
            moveLpdPageControl(macro, change);
            return true;
        }
    for (int display = 0; display < 2; ++display)
        if (surfaceDisplayBox(display).contains(x, y)) {
            surface.focusDisplay(display);
            if (surface.displays[display].module == lab::DisplayModule::Menu)
                turnSurfaceMenu(delta);
            else if (surface.displays[display].module == lab::DisplayModule::Browser)
                moveSurfaceBrowserSelection(display, -delta);
            else if (surface.displays[display].module == lab::DisplayModule::Chords)
                turnSurfaceMenu(-delta);
            else if (surface.displays[display].module == lab::DisplayModule::ListEdit)
                moveListEditSelection(-delta);
            else if (surface.displays[display].module == lab::DisplayModule::ColorEditor)
                turnSurfaceQLink(0, 0, -delta);
            else if (surface.displays[display].module == lab::DisplayModule::EditOperations)
                turnSurfaceQLink(display, display ? 2 : editPadRole, -delta);
            else if (surface.displays[display].module == lab::DisplayModule::Keygroups)
                turnSurfaceMenu(-delta);
            else if (surface.displays[display].module == lab::DisplayModule::Programs)
                turnSurfaceMenu(delta);
            else if (surface.displays[display].module == lab::DisplayModule::PadMixer) {
                padMixerBank = std::clamp(padMixerBank + (delta < 0 ? 1 : -1), 0, 1);
                showSurfacePadMixer();
            } else if (surface.displays[display].module == lab::DisplayModule::PadMute) {
                selectPad(std::clamp(selected + (delta < 0 ? 1 : -1), 0, lab::Pads - 1));
                surface.focusDisplay(selected / 8);
            }
            return true;
        }
    return false;
}

bool surfaceClick(int x, int y, bool right) {
    for (int display = 0; display < 2; ++display) {
        for (int knob = 0; knob < 4; ++knob)
            if (surfaceKnobBox(display, knob).contains(x, y)) {
                surface.focusDisplay(display);
                const auto module = surface.displays[display].module;
                const bool custom = useCustomQLinks(display);
                if (custom) {
                    selectedQLink = display * 4 + knob;
                    if (right) {
                        chooseQLinkTarget(selectedQLink);
                        return true;
                    }
                }
                if (!right &&
                    (custom || module == lab::DisplayModule::LpdPage ||
                     module == lab::DisplayModule::Routing || module == lab::DisplayModule::AudioTimeline ||
                     module == lab::DisplayModule::MidiProgram || module == lab::DisplayModule::Chords ||
                     module == lab::DisplayModule::Keygroups || module == lab::DisplayModule::Inserts ||
                     module == lab::DisplayModule::Sample || module == lab::DisplayModule::PadPerform ||
                     module == lab::DisplayModule::NextSequence || module == lab::DisplayModule::Song ||
                     module == lab::DisplayModule::Mixer || module == lab::DisplayModule::PadMixer ||
                     module == lab::DisplayModule::Tempo || module == lab::DisplayModule::EditOperations ||
                     module == lab::DisplayModule::Events || module == lab::DisplayModule::Sequencer ||
                     isSurfacePerformancePage(module))) {
                    surfaceDragDisplay = display;
                    surfaceDragKnob = knob;
                    surfaceDragStartY = y;
                    surfaceDragLastStep = 0;
                    SetCapture(window);
                }
                return true;
            }
        if (!surfaceDisplayBox(display).contains(x, y))
            continue;
        surface.focusDisplay(display);
        auto& binding = surface.displays[display];
        if (binding.module == lab::DisplayModule::LpdPage) {
            return clickLpdPageDisplay(x, y, right, display);
        }
        if (binding.module == lab::DisplayModule::QLinks) {
            return clickQLinksDisplay(x, y, right, display);
        }
        if (binding.module == lab::DisplayModule::AudioTimeline) {
            return clickAudioTimelineDisplay(x, y, display);
        }
        if (binding.module == lab::DisplayModule::MidiProgram) {
            return clickMidiProgramDisplay(x, y, right, display);
        }
        if (binding.module == lab::DisplayModule::Tempo && surfaceTempoPageBox(display).contains(x, y)) {
            if (!right)
                binding.page = 1 - binding.page;
            return true;
        }
        if (binding.module == lab::DisplayModule::Tempo && surfaceTempoScopeBox(display).contains(x, y)) {
            return clickTempoDisplay(right, binding);
        }
        if (binding.module == lab::DisplayModule::Sequencer && display == 1) {
            return clickSequencerDisplay(x, y, right, display);
        }
        if (isSurfacePerformancePage(binding.module))
            return true;
        if (binding.module == lab::DisplayModule::Keygroups) {
            return clickKeygroupsDisplay(x, y, right, display);
        }
        if (binding.module == lab::DisplayModule::Programs) {
            return clickProgramsDisplay(x, y, right, display);
        }
        if (binding.module == lab::DisplayModule::TrackMute) {
            return clickTrackMuteDisplay(x, y, right, display);
        }
        if (binding.module == lab::DisplayModule::Routing) {
            return clickRoutingDisplay(x, y, right, display);
        }
        if (binding.module == lab::DisplayModule::Mixer) {
            return clickMixerDisplay(x, y, right, display);
        }
        if (binding.module == lab::DisplayModule::PadMixer) {
            return clickPadMixerDisplay(x, y, right, display);
        }
        if (binding.module == lab::DisplayModule::PadMute) {
            return clickPadMuteDisplay(x, y, display);
        }
        if (binding.module == lab::DisplayModule::ListEdit) {
            return clickListEditDisplay(x, y, display);
        }
        if (binding.module == lab::DisplayModule::ColorEditor) {
            return clickColorEditorDisplay(x, y, display);
        }
        if (binding.module == lab::DisplayModule::EditOperations) {
            return clickEditOperationsDisplay(x, y, display);
        }
        if (binding.module == lab::DisplayModule::Browser) {
            return clickBrowserDisplay(x, y, right, display);
        }
        if (binding.module == lab::DisplayModule::InsertPads) {
            return clickInsertPadsDisplay(x, y, right, display);
        }
        if (binding.module == lab::DisplayModule::InsertCatalog) {
            return clickInsertCatalogDisplay(x, y, display);
        }
        if (binding.module == lab::DisplayModule::Settings) {
            return clickSettingsDisplay(x, y, display);
        }
        if (binding.module == lab::DisplayModule::PadOverview) {
            return clickPadOverviewDisplay(x, y, display);
        }
        if (binding.module == lab::DisplayModule::Inserts) {
            return clickInsertsDisplay(x, y, display, binding);
        }
        if (binding.module == lab::DisplayModule::Sample) {
            return clickSampleDisplay(x, y, right, display, binding);
        }
        if (binding.module == lab::DisplayModule::Song) {
            return clickSongDisplay(x, y, display);
        }
        if (binding.module == lab::DisplayModule::Chords ||
            binding.module == lab::DisplayModule::PadPerform ||
            binding.module == lab::DisplayModule::NextSequence)
            return true;
        if (isMidiControl(binding.module)) {
            return clickMidiControlDisplay(x, y, right, display, binding);
        }
        for (int local = 0; local < 8; ++local)
            if (surfaceDisplayItemBox(display, local).contains(x, y)) {
                selectSurfaceMenu(display * 8 + local);
                activateSurfaceMenu();
                return true;
            }
        return true;
    }
    return false;
}

enum class FutureContext {
    Pad,
    Step,
    Pattern,
    Mixer
};

void paintRotary(HDC dc, int x, int y, int radius, double value, bool active) {
    const COLORREF indicator = active ? accent : muted;
    const auto point = [&](double position, int distance) {
        const double angle = (135. + 270. * position) * 3.141592653589793 / 180.;
        return POINT{x + LONG(std::lround(std::cos(angle) * distance)),
                     y + LONG(std::lround(std::sin(angle) * distance))};
    };
    constexpr int segments = 24;
    std::array<POINT, segments + 1> arc{};
    for (int segment = 0; segment <= segments; ++segment)
        arc[segment] = point(double(segment) / segments, radius + 4);
    HBRUSH face = CreateSolidBrush(themeButtons);
    HPEN outline = CreatePen(PS_SOLID, 1, RGB(56, 74, 89));
    auto oldBrush = SelectObject(dc, face), oldPen = SelectObject(dc, outline);
    Ellipse(dc, x - radius, y - radius, x + radius + 1, y + radius + 1);
    Polyline(dc, arc.data(), segments + 1);
    HPEN marker = CreatePen(PS_SOLID, 2, indicator);
    SelectObject(dc, marker);
    value = std::clamp(value, 0., 1.);
    const auto inner = point(value, radius - 6), outer = point(value, radius + 5);
    MoveToEx(dc, inner.x, inner.y, nullptr);
    LineTo(dc, outer.x, outer.y);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
    DeleteObject(marker);
    DeleteObject(outline);
    DeleteObject(face);
}

void paintSurfaceKnob(HDC dc, int display, int knob, const lab::Snapshot& snapshot) {
    const auto knobBox = surfaceKnobBox(display, knob);
    const int cx = knobBox.x + knobBox.w / 2, cy = knobBox.y + 22;
    double ratio = .5;
    bool assigned = false;
    const auto& binding = surface.displays[display];
    const bool custom =
        binding.module == lab::DisplayModule::QLinks ||
        (binding.module != lab::DisplayModule::LpdPage && binding.module != lab::DisplayModule::Volume &&
         snapshot.programs[snapshot.program].customQLinks);
    const int link = qLinkBank * 8 + display * 4 + knob;
    if (custom) {
        ratio = lab::customQLinkValue(snapshot, link);
        assigned = ratio >= 0;
    } else if (binding.module == lab::DisplayModule::Volume) {
        ratio = knob == 0 ? snapshot.volume : .5;
        assigned = knob == 0;
    } else if (binding.module == lab::DisplayModule::LpdPage) {
        ratio = lpdPageValue(snapshot, lpdPage, display * 4 + knob);
        assigned = ratio >= 0.;
    } else if (binding.module == lab::DisplayModule::Routing) {
        ratio = routingRatio(snapshot, display, knob);
        assigned = true;
    } else if (binding.module == lab::DisplayModule::Mixer) {
        const auto& track = snapshot.sequences[snapshot.sequence].tracks[mixerTrackFor(display, knob)];
        ratio = mixerParameter == 0 ? track.level : (track.pan + 1.) * .5;
        assigned = true;
    } else if (binding.module == lab::DisplayModule::PadMixer) {
        const auto& edit = snapshot.edits[padMixerPadFor(display, knob)];
        ratio = padMixerParameter == 0 ? edit.gain * .5 : (edit.pan + 1.) * .5;
        assigned = true;
    } else if (binding.module == lab::DisplayModule::Sample) {
        const int pad = std::clamp(binding.pad, 0, lab::Pads - 1);
        const auto& program = snapshot.programs[snapshot.program];
        if (binding.page == 4) {
            const auto& item = snapshot.layers[pad][std::clamp(binding.slot, 0, lab::PadLayers - 1)];
            ratio = knob == 0      ? binding.slot / double(lab::PadLayers - 1)
                    : knob == 1    ? (item.velocityStart - 1) / 126.
                    : knob == 2    ? (item.velocityEnd - 1) / 126.
                    : item.reverse ? 1.
                                   : 0.;
        } else
            ratio = surfaceProgramRatio(snapshot.edits[pad], binding.page, knob, program);
        assigned = binding.page == 2 ? (knob != 2 || program.type == lab::ProgramType::Clip)
                                     : (binding.page != 6 || knob < 2);
    } else if (binding.module == lab::DisplayModule::Keygroups) {
        ratio = keyZoneRatio(snapshot, knob);
        assigned = snapshot.programs[snapshot.program].keyZones;
    } else if (binding.module == lab::DisplayModule::Events ||
               (binding.module == lab::DisplayModule::Sequencer && display == 1)) {
        ratio = surfaceEventRatio(surfaceStepEvent(snapshot, binding.module == lab::DisplayModule::Events
                                                                 ? binding
                                                                 : stepEventBinding()),
                                  knob, binding.module == lab::DisplayModule::Events && binding.page == 1);
        assigned = true;
    } else if (binding.module == lab::DisplayModule::LoopPoints) {
        ratio = loopPointRatio(snapshot, knob);
        assigned = knob < 3;
    } else if (binding.module == lab::DisplayModule::Metronome) {
        ratio = metronomeRatio(snapshot.metronome, knob);
        assigned = true;
    } else if (binding.module == lab::DisplayModule::Looper) {
        ratio = (looperBars - 1) / double(lab::MaxCaptureBars - 1);
        assigned = knob == 0;
    } else if (binding.module == lab::DisplayModule::Swing) {
        ratio = (snapshot.sequences[snapshot.sequence].swing - 50) / 25.;
        assigned = knob == 0;
    } else if (binding.module == lab::DisplayModule::FixedVelocity) {
        ratio = fixedVelocity / 127.;
        assigned = knob == 0;
    } else if (binding.module == lab::DisplayModule::NoteRepeat) {
        ratio = std::log2(snapshot.repeatDivision / 4.) / 3.;
        assigned = knob == 0;
    } else if (binding.module == lab::DisplayModule::Variation) {
        ratio = knob == 0   ? variationDestination / double(lab::Sequences - 1)
                : knob == 1 ? stepTrack / double(lab::Pads - 1)
                            : (variationFills - 1) / 3.;
        assigned = knob < 3;
    } else if (binding.module == lab::DisplayModule::ListEdit) {
        ratio = listEditRatio(snapshot, display, knob);
        assigned = display == 1 || knob < 3;
    } else if (binding.module == lab::DisplayModule::ColorEditor) {
        ratio = surfaceColorRatio(snapshot, display, knob);
        assigned = display == 0 || knob < 3;
    } else if (binding.module == lab::DisplayModule::EditOperations) {
        ratio = editOperationRatio(snapshot, display, knob);
        assigned = display == 1 || knob < 3;
    } else if (binding.module == lab::DisplayModule::AudioTimeline) {
        const auto& sequence = snapshot.sequences[snapshot.sequence];
        const auto& regions = sequence.audioRegions;
        if (!regions.empty()) {
            const int index = std::clamp(audioRegionSelected, 0, int(regions.size()) - 1);
            const auto& region = regions[index];
            const int steps = sequence.meter().stepsPerBar();
            const int position =
                region.step / lab::Steps * steps + std::min(region.step % lab::Steps, steps - 1);
            ratio = std::array<double, 4>{index / double(std::max<size_t>(1, regions.size() - 1)),
                                          position / double(std::max(1, sequence.bars * steps - 1)),
                                          (region.length - 1) / double(lab::MaxSequenceSteps - 1),
                                          binding.page == 0 ? region.level : region.offset / .99}[knob];
            assigned = true;
        }
    } else if (binding.module == lab::DisplayModule::MidiProgram) {
        const auto& program = snapshot.programs[snapshot.program];
        ratio = knob == 0 ? (program.midiChannel - 1) / 15. : program.midiFirstNote / double(128 - lab::Pads);
        assigned = knob < 2;
    } else if (binding.module == lab::DisplayModule::Tempo) {
        const auto& sequence = snapshot.sequences[snapshot.sequence];
        if (binding.page == 1) {
            const int bar = snapshot.viewBar;
            const std::array<double, 4> positions{bar / double(std::max(1, sequence.bars - 1)),
                                                  (snapshot.tempoAtBar(snapshot.sequence, bar) - 40.) / 200.,
                                                  sequence.signature / double(lab::TimeSignatures.size() - 1),
                                                  sequence.barTempos[bar] > 0 ? 1. : 0.};
            ratio = positions[knob];
            assigned = true;
        } else {
            ratio = knob == 2 ? (sequence.localTempo > 0 ? 1. : 0.) : (snapshot.playbackTempo() - 40.) / 200.;
            assigned = knob < 3;
        }
    } else if (binding.module == lab::DisplayModule::Sequencer) {
        const auto& sequence = snapshot.sequences[snapshot.sequence];
        if (display == 0 && knob == 0)
            ratio = stepTrack / 15.;
        else if (display == 0 && knob == 1)
            ratio = sequence.bars > 1 ? double(snapshot.viewBar) / (sequence.bars - 1) : 0.;
        else if (display == 0 && knob == 2)
            ratio = (sequence.bars - 1) / double(lab::MaxBars - 1);
        else if (display == 0 && knob == 3)
            ratio = recordQuantize == 4 ? 0. : recordQuantize == 8 ? .5 : 1.;
        else
            ratio = 0.;
        assigned = display == 0;
    } else if (binding.module == lab::DisplayModule::Chords) {
        const auto& sequence = snapshot.sequences[snapshot.sequence];
        ratio = chordRatio(sequence, knob);
        assigned = knob < 3 || !freeChordBank(sequence);
    } else if (binding.module == lab::DisplayModule::PadPerform) {
        const auto& sequence = snapshot.sequences[snapshot.sequence];
        if (knob == 0)
            ratio = int(sequence.mode) / 3.;
        else if (knob == 1)
            ratio = sequence.melodySourceTrack() / 15.;
        else if (knob == 2)
            ratio = (sequence.rootNote - 24) / 60.;
        else
            ratio = sequence.bars > 1 ? double(snapshot.viewBar) / (sequence.bars - 1) : 0;
        assigned = true;
    } else if (binding.module == lab::DisplayModule::NextSequence) {
        const auto& sequence = snapshot.sequences[snapshot.sequence];
        if (knob == 0)
            ratio = snapshot.sequence / 15.;
        else if (knob == 1)
            ratio = (sequence.bars - 1) / double(lab::MaxBars - 1);
        else if (knob == 2)
            ratio = sequence.bars > 1 ? double(snapshot.viewBar) / (sequence.bars - 1) : 0;
        else
            ratio = int(sequence.mode) / 3.;
        assigned = true;
    } else if (binding.module == lab::DisplayModule::Song) {
        if (knob == 0)
            ratio = songChoice / 15.;
        else if (knob == 1)
            ratio = (songRepeats - 1) / 127.;
        else if (knob == 2)
            ratio = snapshot.songLength > 1 ? double(songSelected) / (snapshot.songLength - 1) : 0;
        else
            ratio = 0;
        assigned = knob < 3;
    } else if (binding.module == lab::DisplayModule::Inserts) {
        const auto& insert = snapshot.edits[binding.pad].inserts[binding.slot];
        const int parameter = binding.parameterForKnob(knob);
        if (parameter >= 0 && parameter < lab::insertParameterCount(insert.effect)) {
            ratio = insert.parameters[parameter];
            assigned = true;
        }
    }
    paintRotary(dc, cx, cy, 14, ratio, assigned);
    text(dc, {knobBox.x, knobBox.y + 41, knobBox.w, 13},
         custom ? L"Q" + number(link + 1) : L"P" + number(display * 4 + knob + 1), 8,
         assigned ? accent : muted, FW_SEMIBOLD, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

void paintSurfaceDisplay(HDC dc, int display, const lab::Snapshot& snapshot) {
    auto module = surfaceModuleBox(display), box = surfaceDisplayBox(display);
    bool focused = surface.focusedDisplay == display;
    round(dc, module, panel, focused ? accent : line);
    round(dc, box, RGB(9, 18, 22), focused ? accent : RGB(34, 48, 57));
    const auto& binding = surface.displays[display];
    if (binding.module == lab::DisplayModule::LpdPage) {
        paintLpdPage(dc, display, snapshot);
        return;
    }
    if (binding.module == lab::DisplayModule::Volume) {
        paintVolumeDisplay(dc, snapshot, box);
        return;
    }
    if (binding.module == lab::DisplayModule::QLinks) {
        paintQLinksDisplay(dc, display, snapshot, box, focused);
        return;
    }
    if (isSurfacePerformancePage(binding.module)) {
        paintPerformancePageDisplay(dc, snapshot, box, binding);
        return;
    }
    if (binding.module == lab::DisplayModule::Sequencer) {
        paintSequencerDisplay(dc, display, snapshot, box, focused);
        return;
    }
    if (binding.module == lab::DisplayModule::Keygroups) {
        paintKeygroupsDisplay(dc, display, snapshot, box, focused);
        return;
    }
    if (binding.module == lab::DisplayModule::Programs) {
        paintProgramsDisplay(dc, display, snapshot, box, focused);
        return;
    }
    if (binding.module == lab::DisplayModule::TrackMute) {
        paintTrackMuteDisplay(dc, display, snapshot, box, focused);
        return;
    }
    if (binding.module == lab::DisplayModule::Routing) {
        paintRoutingDisplay(dc, display, snapshot, box, focused);
        return;
    }
    if (binding.module == lab::DisplayModule::Mixer) {
        paintMixerDisplay(dc, display, snapshot, box, focused);
        return;
    }
    if (binding.module == lab::DisplayModule::PadMixer) {
        paintPadMixerDisplay(dc, display, snapshot, box, focused);
        return;
    }
    if (binding.module == lab::DisplayModule::PadMute) {
        paintPadMuteDisplay(dc, display, snapshot, box, focused);
        return;
    }
    if (binding.module == lab::DisplayModule::Browser) {
        paintBrowserDisplay(dc, display, box, focused, binding);
        return;
    }
    if (binding.module == lab::DisplayModule::Chords) {
        paintChordsDisplay(dc, display, snapshot, box, focused);
        return;
    }
    if (binding.module == lab::DisplayModule::PadPerform) {
        paintPadPerformDisplay(dc, display, snapshot, box, focused);
        return;
    }
    if (binding.module == lab::DisplayModule::NextSequence) {
        paintNextSequenceDisplay(dc, display, snapshot, box, focused);
        return;
    }
    if (binding.module == lab::DisplayModule::Song) {
        paintSongDisplay(dc, display, snapshot, box, focused);
        return;
    }
    if (binding.module == lab::DisplayModule::AudioTimeline) {
        paintAudioTimelineDisplay(dc, display, snapshot, box, focused, binding);
        return;
    }
    if (binding.module == lab::DisplayModule::MidiProgram) {
        paintMidiProgramDisplay(dc, display, snapshot, box, focused);
        return;
    }
    if (binding.module == lab::DisplayModule::Tempo) {
        paintTempoDisplay(dc, display, snapshot, box, focused, binding);
        return;
    }
    if (isMidiControl(binding.module)) {
        paintMidiControlDisplay(dc, display, snapshot, box, focused, binding);
        return;
    }
    if (binding.module == lab::DisplayModule::MacroMotion) {
        paintMacroMotionDisplay(dc, display, snapshot, box);
        return;
    }
    if (binding.module == lab::DisplayModule::PadOverview) {
        paintPadOverviewDisplay(dc, display, snapshot, box);
        return;
    }
    if (binding.module == lab::DisplayModule::Settings) {
        paintSettingsDisplay(dc, display, box, focused);
        return;
    }
    if (binding.module == lab::DisplayModule::InsertPads) {
        paintInsertPadsDisplay(dc, display, snapshot, box);
        return;
    }
    if (binding.module == lab::DisplayModule::InsertCatalog) {
        paintInsertCatalogDisplay(dc, display, snapshot, box);
        return;
    }
    if (binding.module == lab::DisplayModule::Inserts) {
        paintInsertsDisplay(dc, display, snapshot, box, focused, binding);
        return;
    }
    if (binding.module == lab::DisplayModule::Sample) {
        paintSampleDisplay(dc, display, snapshot, box, focused, binding);
        return;
    }
    if (binding.module == lab::DisplayModule::ColorEditor) {
        paintColorEditorDisplay(dc, display, snapshot, box, focused);
        return;
    }
    if (binding.module == lab::DisplayModule::EditOperations) {
        paintEditOperationsDisplay(dc, display, snapshot, box, focused);
        return;
    }
    if (binding.module == lab::DisplayModule::ListEdit) {
        paintListEditDisplay(dc, display, snapshot, box, focused);
        return;
    }
    if (binding.module == lab::DisplayModule::Events) {
        paintEventsDisplay(dc, display, snapshot, box, focused, binding);
        return;
    }
    text(dc, {box.x + 14, box.y + 9, 250, 24},
         L"ÉCRAN " + std::wstring(display ? L"B" : L"A") + L"  ·  MENU KICK", 12, focused ? accent : muted,
         FW_SEMIBOLD);
    text(dc, {box.x + 316, box.y + 9, 124, 24}, L"PAGE " + number(display + 1) + L" / 2", 9, muted, FW_NORMAL,
         DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    fill(dc, {box.x + 14, box.y + 39, box.w - 28, 1}, RGB(34, 48, 57));
    for (int local = 0; local < 8; ++local) {
        int item = display * 8 + local;
        auto b = surfaceDisplayItemBox(display, local);
        bool selected = local == surface.menuSelections[display];
        if (selected)
            round(dc, b, accent, accent);
        else
            fill(dc, b, local % 2 ? RGB(18, 31, 35) : RGB(17, 28, 33));
        text(dc, {b.x + 10, b.y, b.w - 20, b.h}, number(item + 1) + L"  " + surfaceMenuLabels[item], 11,
             selected ? bg : ink, selected ? FW_SEMIBOLD : FW_NORMAL);
    }
}

std::wstring surfaceSoftLabel(int display, int soft, const lab::Snapshot& snapshot) const {
    const auto module = surface.displays[display].module;
    if (module == lab::DisplayModule::LpdPage)
        return lpdPageNames[display * 4 + soft];
    if (module == lab::DisplayModule::Routing)
        return (
            display == 0
                ? (surface.shift
                       ? std::array<std::wstring, 4>{L"PISTE −", L"PISTE +", L"NOTES PATTERN", L"NOTES PISTE"}
                       : std::array<std::wstring, 4>{L"PISTE −", L"PISTE +", L"PROGRAM", L"PAD SOURCE"})
            : surface.shift
                ? std::array<std::wstring, 4>{L"INSERT −", L"INSERT +", L"BYPASS", L"RÉGIONS AUDIO"}
                : std::array<std::wstring, 4>{L"RETOUR −", L"RETOUR +", L"CHOISIR FX", L"MIXER"})[soft];
    if (module == lab::DisplayModule::QLinks)
        return std::array<std::wstring, 4>{L"ÉCRAN", L"CUSTOM", L"BANQUE", L"CIBLE"}[soft];
    if (module == lab::DisplayModule::TrackMute) {
        const int track = display * 8 + soft;
        const auto& data = snapshot.sequences[snapshot.sequence].tracks[track];
        return (data.mute ? L"M " : data.solo ? L"S " : L"") + number(track + 1);
    }
    if (module == lab::DisplayModule::Mixer) {
        const int track = mixerTrackFor(display, soft);
        const auto& data = snapshot.sequences[snapshot.sequence].tracks[track];
        return (data.mute ? L"M " : data.solo ? L"S " : data.armed ? L"R " : L"") + number(track + 1);
    }
    if (module == lab::DisplayModule::PadMixer) {
        const int pad = padMixerPadFor(display, soft);
        return (snapshot.edits[pad].mute ? L"M " : L"") + padName(pad);
    }
    if (module == lab::DisplayModule::PadMute) {
        const int pad = display * 8 + soft;
        return (snapshot.edits[pad].mute ? L"M " : L"") + padName(pad);
    }
    if (module == lab::DisplayModule::Browser)
        return display == 0 ? std::wstring(libraryNames[soft])
                            : std::array<std::wstring, 4>{L"DOSSIER", L"ÉCOUTER", L"CHARGER",
                                                          libraryPage == 2 ? L"CHARGER KIT" : L"GÉRER"}[soft];
    if (module == lab::DisplayModule::Keygroups)
        return std::array<std::wstring, 4>{L"CHARGER WAV", L"BROWSER", L"ÉCOUTER", L"PROGRAMS"}[soft];
    if (module == lab::DisplayModule::Programs)
        return display == 0
                   ? std::array<std::wstring, 4>{L"ASSIGNER", L"NOUVEAU", L"DUPLIQUER", L"SUPPRIMER"}[soft]
                   : std::array<std::wstring, 4>{L"CHARGER KIT", L"SAUVER KIT", L"PAD EDIT",
                                                 L"NOUV. KEYGROUP"}[soft];
    if (module == lab::DisplayModule::MidiProgram)
        return std::array<std::wstring, 4>{L"SORTIE MIDI", L"CANAL −", L"CANAL +", L"PROGRAMS"}[soft];
    if (module == lab::DisplayModule::AudioTimeline)
        return std::array<std::wstring, 4>{L"AJOUTER", L"RETIRER", L"BROWSER", L"NIV. / DÉBUT"}[soft];
    if (module == lab::DisplayModule::InsertPads || module == lab::DisplayModule::Inserts)
        return L"FX " + std::wstring(1, wchar_t(L'A' + soft));
    if (module == lab::DisplayModule::InsertCatalog)
        return display == 0 && soft == 0 ? L"RETOUR" : display == 1 && soft == 3 ? L"CHARGER" : L"";
    if (module == lab::DisplayModule::Settings)
        return display == 0
                   ? std::array<std::wstring, 4>{L"AUDIO", L"MIDI", L"APPARENCE", L"BIBLIOTHÈQUE"}[soft]
                   : L"";
    if (module == lab::DisplayModule::Sample && display == 1 &&
        surface.displays[0].module == lab::DisplayModule::Keygroups && surface.displays[1].page == 4 &&
        soft == 3)
        return L"WAV COUCHE";
    if (module == lab::DisplayModule::Sample && surface.displays[display].page >= 7)
        return std::array<std::wstring, 4>{L"AMP / FILTRE", L"PITCH ENV", L"FILTRE ENV",
                                           L"DEPTH / REL"}[soft];
    if (module == lab::DisplayModule::Sample)
        return (surface.shift ? std::array<std::wstring, 4>{L"WARP / TEMPO", L"LFO 1", L"LFO 2", L"LAYERS"}
                              : std::array<std::wstring, 4>{L"SAMPLE", L"ADSR", L"DRUM", L"LAYERS"})[soft];
    if (module == lab::DisplayModule::Events)
        return std::array<std::wstring, 4>{L"VELOCITY", L"PROBABILITY", L"RATCHET",
                                           surface.displays[display].page == 1 ? L"DURÉE"
                                                                               : L"DÉCALAGE"}[soft];
    if (module == lab::DisplayModule::Chords)
        return std::array<std::wstring, 4>{L"LIBRE", L"DEGRÉS", L"PROGRESSIONS", L"LIST EDIT"}[soft];
    if (module == lab::DisplayModule::PadPerform)
        return std::array<std::wstring, 4>{L"CHORDS", L"SÉQ", L"LIST EDIT", L"MENU"}[soft];
    if (module == lab::DisplayModule::ListEdit)
        return display == 0 ? std::array<std::wstring, 4>{L"PRÉC.", L"SUIV.", L"INSÉRER", L"SUPPRIMER"}[soft]
                            : std::array<std::wstring, 4>{L"LENGTH", L"VELOCITY", L"PROB.", L"RATCHET"}[soft];
    if (module == lab::DisplayModule::ColorEditor)
        return display == 0 ? std::array<std::wstring, 4>{L"COLOR", colorAllPads ? L"ALL PADS" : L"SINGLE",
                                                          L"EMPTY", L"PAD OFF"}[soft]
                            : std::array<std::wstring, 4>{L"PAD ON", L"NEXT PAD", L"APPLY", L"DEFAULT"}[soft];
    if (module == lab::DisplayModule::EditOperations)
        return display == 0 ? std::array<std::wstring, 4>{L"SOURCE", L"DEST.", L"COPY", L"DELETE"}[soft]
                            : std::array<std::wstring, 4>{L"CURRENT", L"FULL TRACK", L"BAR", L"ERASE"}[soft];
    if (module == lab::DisplayModule::Sampler)
        return std::array<std::wstring, 4>{L"ENTRÉE", L"REC / STOP", L"SAUVER WAV", L"CHARGER PAD"}[soft];
    if (module == lab::DisplayModule::LoopPoints)
        return std::array<std::wstring, 4>{L"DÉBUT ICI", L"FIN ICI", L"TOUT", L"SÉQ"}[soft];
    if (module == lab::DisplayModule::Metronome)
        return std::array<std::wstring, 4>{L"OFF", L"PLAY", L"REC", L"PLAY + REC"}[soft];
    if (module == lab::DisplayModule::Looper)
        return (surface.shift ? std::array<std::wstring, 4>{L"UNDO", L"REDO", L"REVERSE", L"SAUVER WAV"}
                              : std::array<std::wstring, 4>{L"REC / ANNULER", L"OVERDUB", L"REVERSE",
                                                            L"SAUVER WAV"})[soft];
    if (module == lab::DisplayModule::NoteRepeat)
        return std::array<std::wstring, 4>{L"1/4", L"1/8", L"1/16", L"1/32"}[soft];
    if (module == lab::DisplayModule::FixedVelocity)
        return std::array<std::wstring, 4>{L"OFF", L"64", L"96", L"127"}[soft];
    if (module == lab::DisplayModule::Swing)
        return std::array<std::wstring, 4>{L"50 %", L"55 %", L"60 %", L"67 %"}[soft];
    if (module == lab::DisplayModule::Variation)
        return std::array<std::wstring, 4>{L"RETOUR", L"", L"", L"GÉNÉRER"}[soft];
    if (module == lab::DisplayModule::Tempo)
        return (surface.displays[display].page == 1
                    ? std::array<std::wstring, 4>{L"MESURE −", L"MESURE +", L"EFFACER", L"PRINCIPAL"}
                    : std::array<std::wstring, 4>{L"−10", L"−1", L"+1", L"MESURES"})[soft];
    if (module == lab::DisplayModule::Sequencer) {
        if (display == 1)
            return std::array<std::wstring, 4>{L"TRACK −", L"TRACK +", L"EVENTS",
                                               stepFollow ? L"FOLLOW ON" : L"FOLLOW OFF"}[soft];
        if (surface.shift || snapshot.sequences[snapshot.sequence].bars > lab::LegacyBars)
            return std::array<std::wstring, 4>{L"BAR −", L"BAR +", L"ALLER À", L"LONGUEUR"}[soft];
        return L"BAR " + number(soft + 1);
    }
    if (isMidiControl(module))
        return std::array<std::wstring, 4>{L"SAVE MIDI", L"DOSSIER", L"< PAGE", L"PAGE >"}[soft];
    if (module == lab::DisplayModule::Menu) {
        static const std::array<int, 8> items = {0, 1, 2, 3, 4, 11, 12, 15};
        return surfaceMenuLabels[items[display * 4 + soft]];
    }
    return L"SOFT " + number(mixerBank * 8 + display * 4 + soft + 1);
}

void activateSurfaceSoft(int display, int soft, int bank = -1) {
    display = std::clamp(display, 0, 1);
    soft = std::clamp(soft, 0, 3);
    surface.focusDisplay(display);
    auto module = surface.displays[display].module;
    if (bank >= 0) {
        if (module == lab::DisplayModule::PadMixer)
            padMixerBank = std::clamp(bank, 0, 1);
        else
            mixerBank = std::clamp(bank, 0, 1);
    }
    if (module == lab::DisplayModule::LpdPage) {
        openLpdPage(display * 4 + soft);
        return;
    }
    if (module == lab::DisplayModule::Routing) {
        routingSoft(display, soft);
        return;
    }
    if (module == lab::DisplayModule::QLinks) {
        activateQLinksSoft(display, soft);
        return;
    }
    if (module == lab::DisplayModule::Mixer) {
        activateMixerSoft(display, soft);
        return;
    }
    if (module == lab::DisplayModule::PadMixer) {
        activatePadMixerSoft(display, soft);
        return;
    }
    if (module == lab::DisplayModule::PadMute) {
        activatePadMuteSoft(display, soft);
        return;
    }
    if (module == lab::DisplayModule::TrackMute) {
        activateTrackMuteSoft(display, soft);
        return;
    }
    if (module == lab::DisplayModule::Browser) {
        activateBrowserSoft(display, soft);
        return;
    }
    if (module == lab::DisplayModule::Keygroups) {
        activateKeygroupsSoft(soft);
        return;
    }
    if (module == lab::DisplayModule::Programs) {
        activateProgramsSoft(display, soft);
        return;
    }
    if (module == lab::DisplayModule::Events) {
        if (soft == 3)
            surface.displays[display].page ^= 1;
        return;
    }
    if (module == lab::DisplayModule::Inserts) {
        selectedInsert = soft;
        arrangeSurfaceInsertPages(surface.displays[display].pad, soft, display);
        return;
    }
    if (module == lab::DisplayModule::Sample) {
        activateSampleSoft(display, soft);
        return;
    }
    if (module == lab::DisplayModule::Chords) {
        activateChordsSoft(soft);
        return;
    }
    if (module == lab::DisplayModule::PadPerform) {
        activatePadPerformSoft(display, soft);
        return;
    }
    if (module == lab::DisplayModule::ListEdit) {
        activateListEditSoft(display, soft);
        return;
    }
    if (module == lab::DisplayModule::ColorEditor) {
        activateColorEditorSoft(display, soft);
        return;
    }
    if (module == lab::DisplayModule::EditOperations) {
        activateEditOperationsSoft(display, soft);
        return;
    }
    if (module == lab::DisplayModule::Sampler) {
        runSamplerAction(soft);
        return;
    }
    if (module == lab::DisplayModule::LoopPoints) {
        activateLoopPointsSoft(soft);
        return;
    }
    if (module == lab::DisplayModule::Metronome) {
        setMetronomeRatio(0, soft / 3.);
        return;
    }
    if (module == lab::DisplayModule::Looper) {
        activateLooperSoft(soft);
        return;
    }
    if (module == lab::DisplayModule::NoteRepeat) {
        engine.setRepeatDivision(4 << soft);
        return;
    }
    if (module == lab::DisplayModule::FixedVelocity) {
        fixedVelocity = std::array<int, 4>{0, 64, 96, 127}[soft];
        return;
    }
    if (module == lab::DisplayModule::Swing) {
        engine.setSequenceSwing(std::array<int, 4>{50, 55, 60, 67}[soft]);
        markProjectDirty();
        return;
    }
    if (module == lab::DisplayModule::Variation) {
        activateVariationSoft(soft);
        return;
    }
    if (module == lab::DisplayModule::Tempo) {
        activateTempoSoft(display, soft);
        return;
    }
    if (module == lab::DisplayModule::MidiProgram) {
        activateMidiProgramSoft(display, soft);
        return;
    }
    if (module == lab::DisplayModule::AudioTimeline) {
        activateAudioTimelineSoft(display, soft);
        return;
    }
    if (module == lab::DisplayModule::Sequencer) {
        activateSequencerSoft(display, soft);
        return;
    }
    if (isMidiControl(module)) {
        activateMidiControlSoft(display, soft, module);
        return;
    }
    if (module == lab::DisplayModule::InsertPads) {
        activateInsertPadsSoft(display, soft);
        return;
    }
    if (module == lab::DisplayModule::InsertCatalog) {
        activateInsertCatalogSoft(display, soft);
        return;
    }
    if (module == lab::DisplayModule::Settings) {
        activateSettingsSoft(display, soft);
        return;
    }
    if (module == lab::DisplayModule::Menu) {
        activateMenuSoft(display, soft);
        return;
    }
    status = L"Soft contextuel " + number(mixerBank * 8 + display * 4 + soft + 1) + L" reçu.";
}

void activateMenuSoft(int display, int soft) {
    static const std::array<int, 8> items = {0, 1, 2, 3, 4, 11, 12, 15};
    selectSurfaceMenu(items[display * 4 + soft]);
    activateSurfaceMenu();
    return;
}

void paintSurface(HDC dc, const lab::Snapshot& snapshot) {
    for (int display = 0; display < 2; ++display)
        for (int soft = 0; soft < 4; ++soft)
            button(dc, surfaceSoftButtonBox(display, soft), surfaceSoftLabel(display, soft, snapshot),
                   display == 0 && surface.displays[0].module == lab::DisplayModule::Browser &&
                       soft == libraryPage);
    paintSurfaceDisplay(dc, 0, snapshot);
    paintSurfaceDisplay(dc, 1, snapshot);
    for (int display = 0; display < 2; ++display)
        for (int knob = 0; knob < 4; ++knob)
            paintSurfaceKnob(dc, display, knob, snapshot);
}
