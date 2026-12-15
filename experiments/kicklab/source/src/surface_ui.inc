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

bool useCustomQLinks(int display) {
    const auto module = surface.displays[display].module;
    if (module == lab::DisplayModule::LpdPage || module == lab::DisplayModule::Volume)
        return false;
    return module == lab::DisplayModule::QLinks || engine.customQLinksEnabled();
}
int routingBus = 0, routingSlot = 0, routingParameter = 0;
void showSurfaceRouting() {
    const int focused = surface.focusedDisplay;
    for (int display = 0; display < 2; ++display)
        surface.bindDisplay(display, lab::DisplayModule::Routing);
    surface.focusDisplay(focused);
    status = L"Routage · écran A pour le Program et les envois de piste, écran B pour les retours FX.";
}
int routingPopup(HMENU menu) {
    POINT point;
    GetCursorPos(&point);
    const int choice =
        TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, point.x, point.y, 0, window, nullptr);
    DestroyMenu(menu);
    return choice;
}
void chooseRoutingProgram() {
    const auto snapshot = engine.snapshot();
    const int track = snapshot.selectedTrack;
    const auto& route = snapshot.sequences[snapshot.sequence].tracks[track];
    HMENU menu = CreatePopupMenu();
    if (!menu)
        return;
    AppendMenuW(menu, MF_STRING, 1, L"Hériter du pattern");
    for (int program = 0; program < lab::Programs; ++program)
        if (snapshot.programs[program].used)
            AppendMenuW(menu, MF_STRING, program + 2,
                        (number(program + 1) + L" · " + wide(snapshot.programs[program].name)).c_str());
    const int choice = routingPopup(menu);
    if (!choice)
        return;
    auto current = std::make_unique<lab::Snapshot>();
    engine.snapshotInto(*current);
    if (current->sequence != snapshot.sequence)
        return;
    if (engine.assignTrackProgram(track, choice - 2, route.sourcePad))
        markProjectDirty();
}
void chooseRoutingPad() {
    const auto snapshot = engine.snapshot();
    const int track = snapshot.selectedTrack;
    const auto& route = snapshot.sequences[snapshot.sequence].tracks[track];
    if (route.programOverride < 0) {
        status = L"Choisis d’abord un Program pour cette piste.";
        return;
    }
    HMENU menu = CreatePopupMenu();
    if (!menu)
        return;
    for (int pad = 0; pad < lab::Pads; ++pad)
        AppendMenuW(menu, MF_STRING, pad + 1, (L"Pad " + number(pad + 1)).c_str());
    const int choice = routingPopup(menu);
    if (!choice)
        return;
    auto current = std::make_unique<lab::Snapshot>();
    engine.snapshotInto(*current);
    if (current->sequence != snapshot.sequence)
        return;
    if (engine.assignTrackProgram(track, route.programOverride, choice - 1))
        markProjectDirty();
}
int currentRoutingParameter(const lab::Snapshot& snapshot) const {
    const int count = lab::insertParameterCount(snapshot.returns[routingBus].inserts[routingSlot].effect);
    return std::clamp(routingParameter, 0, std::max(0, count - 1));
}
double routingRatio(const lab::Snapshot& snapshot, int display, int knob) const {
    if (display == 0)
        return snapshot.sequences[snapshot.sequence].tracks[snapshot.selectedTrack].sends[knob];
    const auto& send = snapshot.returns[routingBus];
    const int parameter = currentRoutingParameter(snapshot);
    const int count = lab::insertParameterCount(send.inserts[routingSlot].effect);
    return std::array<double, 4>{routingBus / double(lab::SendBuses - 1), send.level,
                                 parameter / double(std::max(1, count - 1)),
                                 send.inserts[routingSlot].parameters[parameter]}[knob];
}
void setRoutingRatio(int display, int knob, double ratio) {
    ratio = std::clamp(ratio, 0., 1.);
    const auto snapshot = engine.snapshot();
    if (display == 0)
        engine.setTrackSend(snapshot.selectedTrack, knob, ratio);
    else if (knob == 0) {
        routingBus = int(std::lround(ratio * (lab::SendBuses - 1)));
        routingParameter = 0;
        return;
    } else if (knob == 1)
        engine.setReturnLevel(routingBus, ratio);
    else if (knob == 2) {
        const int count = lab::insertParameterCount(snapshot.returns[routingBus].inserts[routingSlot].effect);
        routingParameter = int(std::lround(ratio * std::max(0, count - 1)));
        return;
    } else
        engine.setReturnParameter(routingBus, currentRoutingParameter(snapshot), ratio, routingSlot);
    markProjectDirty();
}
void chooseRoutingNotesTrack(bool legacy = false) {
    const auto snapshot = engine.snapshot();
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    const int track =
        legacy || sequence.editMelodyTrack == snapshot.selectedTrack ? -1 : snapshot.selectedTrack;
    if (!engine.selectMelodyTrack(track))
        return;
    if (sequence.mode == lab::PerformanceMode::Drum)
        engine.setPerformanceMode(lab::PerformanceMode::Chromatic);
    padMode = 1;
    markProjectDirty();
    status = track < 0 ? L"Keyboard · mélodie du pattern."
                       : L"Keyboard · enregistrement et édition sur la piste " + number(track + 1) + L".";
}
void enterKeyboardMode() {
    if (surface.shift) {
        chooseRoutingNotesTrack();
        return;
    }
    const auto snapshot = engine.snapshot();
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    padMode = 1;
    if (sequence.editMelodyTrack < 0) {
        selectTrack(selected);
        engine.setTrackProgram(stepTrack, lab::ProgramType::Keygroup);
        engine.setMelodicSourcePad(selected);
    }
    engine.setPerformanceMode(lab::PerformanceMode::Chromatic);
    markProjectDirty();
    status = sequence.editMelodyTrack < 0
                 ? L"Keyboard · joue une hauteur, puis ouvre STEP pour la placer."
                 : L"Keyboard · piste " + number(sequence.editMelodyTrack + 1) + L".";
}
void selectReturnInsert(int slot) {
    routingSlot = std::clamp(slot, 0, lab::InsertSlots - 1);
    routingParameter = 0;
}
void toggleReturnBypass() {
    const auto snapshot = engine.snapshot();
    const auto& insert = snapshot.returns[routingBus].inserts[routingSlot];
    if (insert.effect == lab::InsertEffect::None)
        return;
    engine.setReturnBypass(routingBus, routingSlot, !insert.bypass);
    markProjectDirty();
}
void routingSoft(int display, int soft) {
    if (display == 0) {
        if (soft < 2) {
            const auto snapshot = engine.snapshot();
            selectTrack(std::clamp(snapshot.selectedTrack + (soft ? 1 : -1), 0, lab::Pads - 1));
        } else if (surface.shift)
            chooseRoutingNotesTrack(soft == 2);
        else if (soft == 2)
            chooseRoutingProgram();
        else
            chooseRoutingPad();
    } else if (surface.shift && soft < 3) {
        if (soft < 2)
            selectReturnInsert(routingSlot + (soft ? 1 : -1));
        else
            toggleReturnBypass();
    } else if (soft < 2) {
        routingBus = std::clamp(routingBus + (soft ? 1 : -1), 0, lab::SendBuses - 1);
        routingParameter = 0;
    } else if (soft == 2) {
        const int choice = chooseInsertEffect();
        if (choice < 0)
            return;
        engine.setReturnEffect(routingBus, lab::InsertEffect(choice), routingSlot);
        routingParameter = 0;
        markProjectDirty();
    } else if (surface.shift) {
        surface.bindDisplay(display, lab::DisplayModule::AudioTimeline);
        surface.focusDisplay(display);
    } else
        showSurfaceMixer();
}
void showQLinks() {
    const int display = surface.focusedDisplay;
    for (int screen = 0; screen < lab::SurfaceDisplays; ++screen)
        surface.bindDisplay(screen, lab::DisplayModule::QLinks);
    surface.focusDisplay(display);
    status = L"Q-Links · choisis une ligne puis CIBLE. Custom active les assignations sur tous les écrans.";
}
std::wstring qLinkName(const lab::QLinkTarget& target) const {
    using Parameter = lab::QLinkParameter;
    constexpr std::array<const wchar_t*, 12> labels{
        L"Sans cible", L"Volume Master", L"Niveau", L"Pan",     L"Gain",        L"Pan",
        L"Accordage",  L"Attaque",       L"Decay",  L"Sustain", L"Relâchement", L"Insert"};
    const std::wstring name = labels[int(target.parameter)];
    if (target.parameter == Parameter::None || target.parameter == Parameter::Master)
        return name;
    const bool track = target.parameter == Parameter::TrackLevel || target.parameter == Parameter::TrackPan;
    const auto prefix = (track ? L"Piste " : L"Pad ") + number(target.pad + 1) + L" · ";
    if (target.parameter == Parameter::Insert)
        return prefix + L"FX " + number(target.slot + 1) + L" · " +
               wide(lab::insertParameterName(target.effect, target.control));
    return prefix + name;
}
void chooseQLinkTarget(int logical, bool lpd = false) {
    const auto snapshot = engine.snapshot();
    const int slot = (lpd ? lpdPage - 4 : qLinkBank) * 8 + logical;
    using Parameter = lab::QLinkParameter;
    HMENU menu = CreatePopupMenu();
    if (!menu)
        return;
    std::vector<lab::QLinkTarget> targets;
    auto add = [&](HMENU destination, lab::QLinkTarget target) {
        targets.push_back(target);
        AppendMenuW(destination, MF_STRING, targets.size(), qLinkName(target).c_str());
    };
    add(menu, {});
    add(menu, {Parameter::Master});
    if (lpd) {
        const auto recent = effectMacroTarget(snapshot, lastEffectPad, lastEffectSlot, lastEffectParameter);
        if (recent.parameter == Parameter::Insert) {
            targets.push_back(recent);
            const auto label = L"Lier le dernier FX touché · " + qLinkName(recent);
            AppendMenuW(menu, MF_STRING, targets.size(), label.c_str());
        }
    }
    const int track = snapshot.selectedTrack;
    add(menu, {Parameter::TrackLevel, track});
    add(menu, {Parameter::TrackPan, track});
    const int pad = selected;
    HMENU padMenu = CreatePopupMenu();
    if (padMenu) {
        for (auto kind : {Parameter::PadGain, Parameter::PadPan, Parameter::Pitch, Parameter::Attack,
                          Parameter::Decay, Parameter::Sustain, Parameter::Release})
            add(padMenu, {kind, pad});
        for (int insert = 0; insert < lab::InsertSlots; ++insert) {
            const auto effect = snapshot.edits[pad].inserts[insert].effect;
            const int count = lab::insertParameterCount(effect);
            if (!count)
                continue;
            HMENU effectMenu = CreatePopupMenu();
            if (!effectMenu)
                continue;
            for (int control = 0; control < count; ++control)
                add(effectMenu, {Parameter::Insert, pad, insert, control, effect});
            const auto name = L"FX " + number(insert + 1) + L" · " + wide(lab::insertEffectName(effect));
            AppendMenuW(padMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(effectMenu), name.c_str());
        }
        AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(padMenu), (L"Pad " + number(pad + 1)).c_str());
    }
    POINT point;
    GetCursorPos(&point);
    const UINT choice =
        TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, point.x, point.y, 0, window, nullptr);
    DestroyMenu(menu);
    if (!choice || choice > targets.size())
        return;
    if (lpd) {
        if (!setLpdMacroTarget(snapshot, logical, targets[choice - 1]))
            status = L"La cible a changé. Sélectionne à nouveau le paramètre.";
        return;
    }
    if (engine.setQLinkTarget(slot, targets[choice - 1], snapshot.program)) {
        markProjectDirty();
        paintSnapshotDirty = true;
        status = L"Q" + number(slot + 1) + L" · " + qLinkName(targets[choice - 1]);
    } else
        status = L"La cible a changé. Sélectionne à nouveau le paramètre.";
}
void applyCustomQLink(int display, int knob, double value, bool relative) {
    selectedQLink = display * 4 + knob;
    const int index = qLinkBank * 8 + selectedQLink;
    if (engine.setCustomQLink(index, value, relative,
                              automationWrite ? std::clamp(eventStep, 0, lab::Steps - 1) : -1)) {
        markProjectDirty();
        paintSnapshotDirty = true;
    } else
        status = L"Q" + number(index + 1) + L" · cible indisponible.";
}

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
Box routingNotesBox() const {
    return {surfaceX(0) + 14, SurfaceY + 267, SurfaceContentWidth, 22};
}
Box returnInsertBox(int slot) const {
    return {surfaceX(1) + 14 + slot * 132, SurfaceY + 40, 128, 26};
}
Box surfaceSoftButtonBox(int display, int buttonIndex) const {
    return {surfaceX(display) + buttonIndex * 138, 4, 128, 27};
}
Box surfaceInsertSlotBox(int display, int slot) const {
    return {surfaceX(display) + 14 + slot * 134, SurfaceY + 47, 124, 34};
}
Box surfaceInsertEffectBox(int display) const {
    return {surfaceX(display) + 14, SurfaceY + 94, 326, 36};
}
Box surfaceInsertBypassBox(int display) const {
    return {surfaceX(display) + 350, SurfaceY + 94, 188, 36};
}
Box surfacePagePreviousBox(int display) const {
    return {surfaceX(display) + SurfaceDisplayWidth - 88, SurfaceY + 8, 28, 24};
}
Box surfacePageNextBox(int display) const {
    return {surfaceX(display) + SurfaceDisplayWidth - 54, SurfaceY + 8, 28, 24};
}
Box surfaceProgramAuditionBox(int display) const {
    return {surfaceX(display) + 14, SurfaceY + 46, SurfaceContentWidth, 34};
}
Box surfaceMidiDeviceBox(int display) const {
    return {surfaceX(display) + 14, SurfaceY + 46, 342, 34};
}
Box surfaceMidiPreviousBox(int display) const {
    return {surfaceX(display) + 406, SurfaceY + 46, 58, 34};
}
Box surfaceMidiNextBox(int display) const {
    return {surfaceX(display) + 472, SurfaceY + 46, 66, 34};
}
Box surfaceMidiBindingBox(int display, int row) const {
    return {surfaceX(display) + 14, SurfaceY + 146 + row * 34, SurfaceContentWidth, 28};
}
Box surfaceMidiControllerBox(int display, int controller) const {
    return {surfaceX(display) + 166 + controller * 126, SurfaceY + 8, 118, 26};
}
Box surfaceBrowserSourceBox(int display) const {
    return {surfaceX(display) + 390, SurfaceY + 7, 148, 27};
}
Box surfaceBrowserPreviousBox(int display) const {
    return {surfaceX(display) + 14, SurfaceY + 46, 42, 34};
}
Box surfaceBrowserCategoryBox(int display) const {
    return {surfaceX(display) + 62, SurfaceY + 46, 422, 34};
}
Box surfaceBrowserNextBox(int display) const {
    return {surfaceX(display) + 496, SurfaceY + 46, 42, 34};
}
Box surfaceBrowserFileBox(int display, int row) const {
    return {surfaceX(display) + 14, SurfaceY + 90 + row * 31, SurfaceContentWidth, 27};
}
Box surfaceBrowserModeBox(int display) const {
    return {surfaceX(display) + 14, SurfaceY + 252, 105, 30};
}
Box surfaceBrowserAuditionBox(int display) const {
    return {surfaceX(display) + 127, SurfaceY + 252, 105, 30};
}
Box surfaceBrowserLoadBox(int display) const {
    return {surfaceX(display) + 240, SurfaceY + 252, 134, 30};
}
Box surfaceBrowserManageBox(int display) const {
    return {surfaceX(display) + 382, SurfaceY + 252, 156, 30};
}
Box surfaceSongActionBox(int display, int action) const {
    return {surfaceX(display) + 14 + action * 132, SurfaceY + 46, 124, 32};
}
Box surfaceSongRowBox(int display, int row) const {
    return {surfaceX(display) + 14, SurfaceY + 94 + row * 43, SurfaceContentWidth, 36};
}
Box surfaceMixerTrackBox(int display, int row) const {
    return {surfaceX(display) + 14, SurfaceY + 54 + row * 52, SurfaceContentWidth, 44};
}
Box trackMixerChannelBox(int display, int channel) const {
    return {surfaceX(display) + channel * 138, SurfaceY + 47, 138, 230};
}
Box surfaceTrackMuteBox(int display, int local) const {
    return {surfaceX(display) + 14 + (local % 2) * 268, SurfaceY + 48 + (local / 2) * 56, 256, 46};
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

Box shortcutBox(int index) const {
    return {20 + (index % 2) * 120, 38 + (index / 2) * 48, 112, 38};
}
Box utilityButtonBox(int column) const {
    return {20 + column * 80, 326, 72, 38};
}
Box groupBox(int group) const {
    return {20 + (group % 4) * 108, 604 + (group / 4) * 54, 100, 46};
}
Box modeBox(int mode) const {
    return {778 + mode * 116, 420, 108, 32};
}
Box sideCommandBox(int command) const {
    return {650, 466 + command * 41, 112, 34};
}
Box futureCommandBox(int command) const {
    return {1246 + (command % 2) * 76, 466 + (command / 2) * 41, 70, 34};
}
Box smallControlBox(int column, int row) const {
    return {20 + column * 120, 374 + row * 48, 112, 38};
}
Box performanceButtonBox(int column) const {
    return {20 + column * 108, 526, 100, 38};
}
Box transportBox(int index) const {
    return {20 + (index % 4) * 108, 768 + (index / 4) * 44, 100, 36};
}
Box brandPanelBox() const {
    return {1412, 8, 176, 884};
}
Box brandHomeBox() const {
    return {1418, 16, 164, 108};
}
Box brandControlBox() const {
    return {1418, 138, 164, 494};
}
Box brandPushBox(int pad) const {
    return {1427 + (pad % 2) * 76, 154 + (pad / 2) * 43, 66, 38};
}
Box brandMacroBox(int macro) const {
    return {1427 + (macro % 2) * 76, 340 + (macro / 2) * 67, 66, 58};
}
Box brandMasterBox() const {
    return {1418, 650, 164, 234};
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

int mixerTrackFor(int display, int control) const {
    return std::clamp(mixerBank * 8 + display * 4 + control, 0, lab::Pads - 1);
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

void showSurfaceMixer(int bank = -1) {
    if (bank >= 0)
        mixerBank = std::clamp(bank, 0, 1);
    for (int display = 0; display < lab::SurfaceDisplays; ++display)
        surface.bindDisplay(display, lab::DisplayModule::Mixer, 0, 0, mixerBank);
    surface.focusDisplay(stepTrack % 8 / 4);
    status = L"Track Mixer KICK — page " + number(mixerBank + 1) + L" : pistes " + number(mixerBank * 8 + 1) +
             L" à " + number(mixerBank * 8 + 8) + L".";
}

void toggleTrackMute(int track) {
    auto snapshot = engine.snapshot();
    const auto& t = snapshot.sequences[snapshot.sequence].tracks[std::clamp(track, 0, lab::Pads - 1)];
    engine.setTrackMute(track, !t.mute);
    markProjectDirty();
}
void toggleTrackSolo(int track) {
    auto snapshot = engine.snapshot();
    const auto& t = snapshot.sequences[snapshot.sequence].tracks[std::clamp(track, 0, lab::Pads - 1)];
    engine.setTrackSolo(track, !t.solo);
    markProjectDirty();
}
void toggleTrackArm(int track) {
    auto snapshot = engine.snapshot();
    const auto& t = snapshot.sequences[snapshot.sequence].tracks[std::clamp(track, 0, lab::Pads - 1)];
    engine.setTrackArmed(track, !t.armed);
    markProjectDirty();
}

void showSurfaceTrackMute() {
    for (int display = 0; display < lab::SurfaceDisplays; ++display)
        surface.bindDisplay(display, lab::DisplayModule::TrackMute, 0, 0, display);
    surface.focusDisplay(stepTrack / 8);
    status =
        L"Track Mute KICK — pads/clic : mute · Shift + pad : solo · encodeur : sélectionner · Enter : mute.";
}

int padMixerPadFor(int display, int control) const {
    return std::clamp(padMixerBank * 8 + display * 4 + control, 0, lab::Pads - 1);
}

void showSurfacePadMixer(int bank = -1) {
    if (bank >= 0)
        padMixerBank = std::clamp(bank, 0, 1);
    for (int display = 0; display < lab::SurfaceDisplays; ++display)
        surface.bindDisplay(display, lab::DisplayModule::PadMixer, 0, 0, padMixerBank);
    surface.focusDisplay((selected % 8) / 4);
    status = L"Pad Mixer KICK — Program actif, page " + number(padMixerBank + 1) +
             L" : P1–P4 règlent Level ou Pan ; clic droit mute le pad.";
}

void showSurfacePadMute() {
    for (int display = 0; display < lab::SurfaceDisplays; ++display)
        surface.bindDisplay(display, lab::DisplayModule::PadMute, 0, 0, display);
    surface.focusDisplay(selected / 8);
    status =
        L"Pad Mutes KICK — pads/clic : mute du son dans le Program actif ; les pads d'un même Choke Group suivent ensemble.";
}

void toggleProgramPadMute(int pad) {
    engine.togglePadMute(std::clamp(pad, 0, lab::Pads - 1));
    markProjectDirty();
}

void arrangeSurfaceInsertPages(int pad, int slot, int preferredDisplay) {
    fxPad = std::clamp(pad, 0, lab::Pads - 1);
    selectedInsert = std::clamp(slot, 0, lab::InsertSlots - 1);
    fxFirstPad = std::clamp(fxFirstPad, std::max(0, fxPad - 1), std::min(fxPad, lab::Pads - 2));
    surface.openSection(lab::DisplayModule::Inserts, lab::DisplayModule::Inserts, preferredDisplay);
    for (int display = 0; display < 2; ++display)
        surface.bindDisplay(display, lab::DisplayModule::Inserts, fxPad, selectedInsert, display);
    paintSnapshotDirty = true;
}

void showSurfaceInserts(int) {
    tab = 0;
    fxPad = fxFirstPad = selectedInsert = 0;
    showFxPads();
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

void showSurfacePadPerform(int display) {
    display = std::clamp(display, 0, 1);
    padMode = 1;
    auto snapshot = engine.snapshot();
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    const bool changed = sequence.sourcePad != selected || sequence.mode == lab::PerformanceMode::Drum;
    engine.setMelodicSourcePad(selected);
    if (sequence.mode == lab::PerformanceMode::Drum)
        engine.setPerformanceMode(lab::PerformanceMode::Chromatic);
    surface.bindDisplay(display, lab::DisplayModule::PadPerform, selected);
    surface.focusDisplay(display);
    if (changed)
        markProjectDirty();
    status = L"Pad Notes — les 16 pads jouent le sample source à des hauteurs différentes.";
}

void showSurfaceChords(int display) {
    const auto snapshot = engine.snapshot();
    if (snapshot.sequences[snapshot.sequence].mode == lab::PerformanceMode::Drum) {
        engine.setMelodicSourcePad(selected);
        engine.setPerformanceMode(lab::PerformanceMode::Major);
        markProjectDirty();
    }
    if (padMode != 2)
        engine.setNoteRepeat(false);
    padMode = 2;
    sequencerView = false;
    surface.bindDisplay(display, lab::DisplayModule::Chords);
    surface.focusDisplay(display);
    status = L"Chords — joue les pads. REC enregistre les accords avec NOTE REPEAT coupé.";
}

bool freeChordBank(const lab::SequenceData& sequence) const {
    return sequence.chords.bank == lab::ChordBank::Free;
}

double chordRatio(const lab::SequenceData& sequence, int knob) const {
    const auto& settings = sequence.chords;
    if (knob == 0)
        return int(settings.bank) / 2.;
    const bool free = freeChordBank(sequence);
    if (knob == 1)
        return free ? sequence.rootNote / 101. : (std::clamp(settings.tonic, 12, 84) - 12) / 72.;
    if (knob == 2)
        return (free ? sequence.mode == lab::PerformanceMode::Minor : settings.minor) ? 1. : 0.;
    return !free && settings.sevenths ? 1. : 0.;
}

void setChordRatio(int knob, double ratio) {
    const auto snapshot = engine.snapshot();
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    auto settings = sequence.chords;
    ratio = std::clamp(ratio, 0., 1.);
    if (knob == 0) {
        const auto bank = lab::ChordBank(int(std::lround(ratio * 2)));
        if (bank == settings.bank)
            return;
        if (settings.isDefault()) {
            settings.tonic = std::clamp(sequence.rootNote, 12, 84);
            settings.minor = sequence.mode == lab::PerformanceMode::Minor;
        }
        settings.bank = bank;
    } else if (freeChordBank(sequence)) {
        if (knob == 1)
            engine.setRootNote(int(std::lround(ratio * 101)));
        else if (knob == 2)
            engine.setPerformanceMode(ratio >= .5 ? lab::PerformanceMode::Minor
                                                  : lab::PerformanceMode::Major);
        else
            return;
    } else if (knob == 1)
        settings.tonic = 12 + int(std::lround(ratio * 72));
    else if (knob == 2)
        settings.minor = ratio >= .5;
    else
        settings.sevenths = ratio >= .5;
    engine.setChordSettings(settings);
    markProjectDirty();
}

std::wstring chordName(const lab::MelodyNotes& notes) const {
    if (notes[0] < 0)
        return L"—";
    std::wstring name = pitchName(notes[0]);
    if (notes[2] < 0)
        return name;
    const int third = notes[1] - notes[0], fifth = notes[2] - notes[0];
    if (fifth == 6)
        return name + (notes[3] >= 0 ? L"m7♭5" : L"dim");
    if (third == 3)
        name += L"m";
    if (notes[3] >= 0)
        name += notes[3] - notes[0] == 11 ? L"maj7" : L"7";
    return name;
}

std::wstring chordPitches(const lab::MelodyNotes& notes) const {
    std::wstring label;
    for (int note : notes)
        if (note >= 0) {
            if (!label.empty())
                label += L" ";
            label += noteName(note);
        }
    return label;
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

void showSurfacePrograms(int display = 0) {
    const auto snapshot = engine.snapshot();
    programSelected = std::clamp(snapshot.sequences[snapshot.sequence].program, 0, lab::Programs - 1);
    for (int screen = 0; screen < lab::SurfaceDisplays; ++screen)
        surface.bindDisplay(screen, lab::DisplayModule::Programs, 0, 0, screen);
    surface.focusDisplay(programSelected / 8);
    status =
        L"Program Manager — un Program contient les 16 samples et leurs réglages ; le Pattern ne contient plus que les événements.";
}

void assignSelectedProgram() {
    const auto snapshot = engine.snapshot();
    if (programSelected < 0 || programSelected >= lab::Programs || !snapshot.programs[programSelected].used) {
        status = L"Program vide — crée ou duplique d'abord un Program.";
        return;
    }
    if (engine.assignProgramToSequence(snapshot.sequence, programSelected)) {
        markProjectDirty();
        status = L"Pattern " + number(snapshot.sequence + 1) + L" relié à " +
                 wide(snapshot.programs[programSelected].name) + L".";
    }
}

void createSurfaceProgram(bool duplicate, lab::ProgramType type = lab::ProgramType::Drum) {
    const auto snapshot = engine.snapshot();
    int created = duplicate ? engine.duplicateProgram(programSelected)
                            : engine.createProgram(type == lab::ProgramType::Drum
                                                       ? "Drum Program " + std::to_string(programSelected + 1)
                                                       : "",
                                                   type);
    if (created < 0) {
        status = duplicate ? L"Duplication impossible : aucun slot libre ou sample source introuvable."
                           : L"Les 16 slots de Programs sont occupés.";
        return;
    }
    programSelected = created;
    engine.assignProgramToSequence(snapshot.sequence, created);
    markProjectDirty();
    surface.focusDisplay(created / 8);
    const auto updated = engine.snapshot();
    if (!duplicate && type == lab::ProgramType::Keygroup && updated.program == created) {
        engine.setRootNote(60);
        selectKeyZone(0);
        showSurfaceKeygroups();
        return;
    }
    status = (duplicate ? L"Program dupliqué et assigné : " : L"Nouveau Program assigné : ") +
             wide(updated.programs[created].name) + L".";
    if (updated.program != created)
        status += L" Activation à la fin de la boucle.";
}
void chooseSurfaceProgramType() {
    HMENU menu = CreatePopupMenu();
    if (!menu)
        return;
    AppendMenuW(menu, MF_STRING, 1, L"Drum Program");
    AppendMenuW(menu, MF_STRING, 2, L"Keygroup");
    AppendMenuW(menu, MF_STRING, 3, L"Clip — boucles déclenchées aux pads");
    AppendMenuW(menu, MF_STRING, 4, L"MIDI — instrument externe");
    AppendMenuW(menu, MF_STRING, 5, L"Audio — régions sur la timeline");
    POINT point;
    GetCursorPos(&point);
    const int choice =
        TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, point.x, point.y, 0, window, nullptr);
    DestroyMenu(menu);
    if (choice)
        createSurfaceProgram(false, lab::ProgramType(choice - 1));
}
Box audioRegionBox(int display, int row) const {
    const auto box = surfaceDisplayBox(display);
    return {box.x + 14, box.y + 46 + row * 49, box.w - 28, 42};
}
void editAudioRegion(int page, int knob, double value, bool relative) {
    const auto snapshot = engine.snapshot();
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    const auto& regions = sequence.audioRegions;
    if (regions.empty())
        return;
    const int last = int(regions.size()) - 1;
    audioRegionSelected = std::clamp(audioRegionSelected, 0, last);
    if (knob == 0) {
        audioRegionSelected =
            std::clamp(relative ? audioRegionSelected + int(value) : int(std::lround(value * last)), 0, last);
        return;
    }
    auto region = regions[audioRegionSelected];
    if (knob == 1) {
        const int steps = sequence.meter().stepsPerBar();
        const int position = region.step / lab::Steps * steps + std::min(region.step % lab::Steps, steps - 1);
        const int end = sequence.bars * steps - 1;
        const int next = std::clamp(relative ? position + int(value) : int(std::lround(value * end)), 0, end);
        region.step = next / steps * lab::Steps + next % steps;
    } else if (knob == 2) {
        region.length = std::clamp(relative ? region.length + int(value)
                                            : 1 + int(std::lround(value * (lab::MaxSequenceSteps - 1))),
                                   1, lab::MaxSequenceSteps);
    } else if (page == 0) {
        region.level = std::clamp(relative ? region.level + value * .01 : value, 0., 1.);
    } else {
        region.offset = std::clamp(relative ? region.offset + value * .01 : value * .99, 0., .99);
    }
    if (engine.setAudioRegion(audioRegionSelected, region))
        markProjectDirty();
}
void addSurfaceAudioRegion() {
    const auto snapshot = engine.snapshot();
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    const int step = std::clamp(eventStep, 0, sequence.meter().stepsPerBar() - 1);
    const int index = engine.addAudioRegion(selected, snapshot.viewBar * lab::Steps + step);
    if (index >= 0) {
        audioRegionSelected = index;
        markProjectDirty();
        status = L"Région ajoutée à partir du pad " + padName(selected) + L".";
    } else
        status = L"Sélectionne un pad avec un WAV. Le pattern peut contenir jusqu’à 32 régions.";
}

void deleteSurfaceProgram() {
    const auto snapshot = engine.snapshot();
    if (engine.deleteProgram(programSelected)) {
        markProjectDirty();
        status = L"Program supprimé.";
        for (int i = 0; i < lab::Programs; ++i)
            if (engine.snapshot().programs[i].used) {
                programSelected = i;
                break;
            }
    } else
        status = L"Suppression refusée : ce Program est actif ou encore référencé par un Pattern.";
}

void showSurfaceSong(int display) {
    surface.openSection(lab::DisplayModule::Song, lab::DisplayModule::Song, display);
    auto snapshot = engine.snapshot();
    songSelected = std::clamp(songSelected, 0, std::max(0, snapshot.songLength - 1));
    status = L"Song Editor — choisis une séquence avec les pads, règle Repeat puis ajoute-la.";
}

void openPerformancePage(lab::DisplayModule module) {
    const int display = surface.focusedDisplay;
    surface.bindDisplay(display, module);
    if (module == lab::DisplayModule::Swing)
        status = L"SWING · P1 règle la mesure du décalage. 50 % est droit.";
}

void openVolume(bool velocity) {
    if (velocity) {
        openFixedVelocity();
        return;
    }
    openPerformancePage(lab::DisplayModule::Volume);
    status = L"Volume master · P1 ou encodeur, par pas de 1 %.";
}

void showMacros(int display) {
    openLpdPage(lpdPage == 5 ? 5 : 4);
    surface.focusDisplay(display);
}

void startMacroLearn(int macro) {
    clearMidiLearn();
    lpdLearnKnob = macro;
    status = L"MIDI LEARN M" + number(macro + 1) + L" · tourne le potentiomètre du LPD8.";
}

void moveMacroDrag(int y) {
    const int delta = (macroDragY - y) / 3;
    if (!delta)
        return;
    macroDragY -= delta * 3;
    moveLpdPageControl(macroDrag, delta * .01);
}

void showSampler() {
    surface.bindDisplay(surface.focusedDisplay, lab::DisplayModule::Sampler);
    status =
        L"SAMPLER · choisis une entrée audio, enregistre puis sauve la prise ou charge-la sur le pad actif.";
}

std::wstring inputDeviceName() const {
    WAVEINCAPSW caps{};
    return inputId != WAVE_MAPPER && waveInGetDevCapsW(inputId, &caps, sizeof(caps)) == MMSYSERR_NOERROR
               ? caps.szPname
               : L"Entrée Windows par défaut";
}

void runSamplerAction(int action) {
    if (host) {
        status =
            L"Le VST3 instrument reçoit le MIDI. Charge un WAV ou utilise le Looper pour capturer le mix.";
        return;
    }
    if (action == 0) {
        if (waveInput.recording()) {
            status = L"Arrête la prise avant de changer d'entrée.";
            return;
        }
        HMENU menu = CreatePopupMenu();
        if (!menu)
            return;
        AppendMenuW(menu, MF_STRING, 1, L"Entrée Windows par défaut");
        for (UINT index = 0; index < waveInGetNumDevs(); ++index) {
            WAVEINCAPSW caps{};
            if (waveInGetDevCapsW(index, &caps, sizeof(caps)) == MMSYSERR_NOERROR)
                AppendMenuW(menu, MF_STRING, index + 2, caps.szPname);
        }
        POINT point;
        GetCursorPos(&point);
        const int choice =
            TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, point.x, point.y, 0, window, nullptr);
        DestroyMenu(menu);
        if (choice)
            inputId = choice == 1 ? WAVE_MAPPER : UINT(choice - 2);
        return;
    }
    if (action == 1) {
        if (waveInput.recording()) {
            waveInput.stop(window);
            status = L"Prise terminée. Sauve le WAV ou charge-le sur un pad.";
            return;
        }
        if (waveInput.frames() > 0 && MessageBoxW(window, L"Remplacer la prise en mémoire ?", L"Sampler",
                                                  MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) != IDYES)
            return;
        const auto result = waveInput.start(window, inputId);
        if (result == MMSYSERR_NOERROR)
            status = L"Enregistrement audio en cours.";
        else {
            wchar_t message[256]{};
            waveInGetErrorTextW(result, message, UINT(std::size(message)));
            status = L"Entrée audio indisponible : " + std::wstring(message);
        }
        return;
    }
    if (waveInput.recording()) {
        status = L"Arrête la prise avant de la sauvegarder.";
        return;
    }
    std::string error;
    const auto file = engine.saveInputCapture(waveInput.data(), waveInput.channelCount(),
                                              (library / L"Enregistrements").u8string(), error);
    if (file.empty()) {
        status = wide(error);
        return;
    }
    if (action == 3) {
        if (!engine.load(selected, file, error, true)) {
            status = wide(error);
            return;
        }
        markProjectDirty();
        status = L"Prise chargée sur le pad " + padName(selected) + L".";
    } else
        status = L"WAV enregistré dans samples / Enregistrements.";
}

void showLooper() {
    const int display = surface.focusedDisplay;
    surface.bindDisplay(display, lab::DisplayModule::Looper);
    status = L"LOOPER · P1 choisit 1–16 mesures. REC démarre au prochain début de mesure.";
}

void runLooperAction(int action) {
    using Capture = lab::LoopCaptureState;
    const auto info = engine.loopCaptureInfo();
    if (action == 0 || action == 1) {
        if (info.state == Capture::Ready && action == 0 &&
            MessageBoxW(window, L"Remplacer la prise en mémoire ?", L"Looper",
                        MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) != IDYES)
            return;
        if (info.state == Capture::Armed || info.state == Capture::Recording) {
            engine.cancelLoopCapture();
            status = L"Capture annulée.";
            return;
        }
        if (!audio.running) {
            status = L"Active la sortie audio avant d'enregistrer le Looper.";
            return;
        }
        std::string error;
        if (!engine.armLoopCapture(looperBars, action == 1, error)) {
            status = wide(error);
            return;
        }
        if (!engine.snapshot().playing)
            engine.setPlaying(true);
        status = L"Capture armée pour le prochain début de mesure.";
    } else if (action == 2) {
        looperReverse = !looperReverse;
    } else {
        std::string error;
        const auto file =
            engine.saveLoopCapture((library / L"Enregistrements").u8string(), looperReverse, error);
        if (file.empty()) {
            status = wide(error);
            return;
        }
        status = L"Boucle WAV enregistrée dans samples / Enregistrements.";
    }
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

static constexpr std::array<int, 5> MetronomeDivisions{0, 2, 4, 8, 16};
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
bool isSurfacePerformancePage(lab::DisplayModule module) const {
    return module == lab::DisplayModule::NoteRepeat || module == lab::DisplayModule::FixedVelocity ||
           module == lab::DisplayModule::Swing || module == lab::DisplayModule::Variation ||
           module == lab::DisplayModule::Looper || module == lab::DisplayModule::Sampler ||
           module == lab::DisplayModule::Metronome || module == lab::DisplayModule::LoopPoints ||
           module == lab::DisplayModule::Volume;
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

struct ListEditItem {
    bool melodic = false;
    int track = 0, step = 0, note = -1;
    lab::StepEvent event{};
};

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

void toggleStepFollow() {
    stepFollow = !stepFollow;
    if (stepFollow)
        engine.setViewBar(engine.snapshot().playBar);
    status = stepFollow ? L"Follow actif · la mesure affichée suit le transport."
                        : L"Follow coupé · mesure d'édition fixe.";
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
static constexpr std::array<double lab::EnvelopeSettings::*, 4> EnvelopePageControls{
    &lab::EnvelopeSettings::attack, &lab::EnvelopeSettings::hold, &lab::EnvelopeSettings::decay,
    &lab::EnvelopeSettings::sustain};
static constexpr int ProgramEditPages = 11;
static constexpr std::array<int, 4> ClipLaunchDivisions{0, 1, 4, 16};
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

static bool isMidiControl(lab::DisplayModule module) {
    return module == lab::DisplayModule::MidiControl || module == lab::DisplayModule::LpdMidiControl;
}

void showSurfaceMidiControl(int display, bool lpd = false) {
    display = std::clamp(display, 0, 1);
    clearMidiLearn();
    const auto module = lpd ? lab::DisplayModule::LpdMidiControl : lab::DisplayModule::MidiControl;
    tab = 0;
    surface.openSection(module, module, display);
    surface.setDisplayPage(1, 1);
    status = lpd ? L"MIDI Control · LPD8. Clique une ligne et actionne le contrôle physique."
                 : L"MIDI Control · Maschine+. Clique une ligne et actionne le contrôle physique.";
}

std::wstring surfaceBrowserModeName(int mode) const {
    return mode == 1 ? L"AUD AUTO" : mode == 2 ? L"AUD MAN" : L"AUD OFF";
}

void stopBrowserPreview() {
    if (browserPreviewDisplay < 0)
        return;
    ++browserPreviewRequest;
    browserPreviewDisplay = -1;
    pendingBrowserPreview.clear();
    engine.stopPreview();
}

void finishBrowserPreviewRead() {
    stopBrowserPreview();
    // On Windows a rename can fail while the decoder has the file open.
    if (browserPreview.valid())
        browserPreview.wait();
}

void startBrowserPreview() {
    if (browserPreview.valid() || pendingBrowserPreview.empty())
        return;
    const auto path = std::exchange(pendingBrowserPreview, {});
    try {
        browserPreview = std::async(std::launch::async, [path, id = browserPreviewRequest] {
            BrowserPreviewResult result{id, {}, {}};
            result.sample = lab::Engine::readPreview(path.u8string(), result.error);
            return result;
        });
    } catch (const std::exception& error) {
        browsers[browserPreviewDisplay].previewError = L"Préécoute impossible : " + wide(error.what());
    }
}

void pollBrowserPreview() {
    if (browserPreviewDisplay >= 0 &&
        (tab != 0 || surface.displays[browserPreviewDisplay].module != lab::DisplayModule::Browser))
        stopBrowserPreview();
    if (!browserPreview.valid() ||
        browserPreview.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return;
    const auto result = browserPreview.get();
    if (result.request == browserPreviewRequest && browserPreviewDisplay >= 0) {
        if (result.sample)
            engine.playPreview(*result.sample);
        else
            browsers[browserPreviewDisplay].previewError = L"Préécoute impossible : " + wide(result.error);
    }
    startBrowserPreview();
}

void auditionSurfaceBrowser(int display) {
    auto& browser = browsers[display];
    if (display != 1 || browser.auditionMode == 0)
        return;
    browser.previewError.clear();
    stopBrowserPreview();
    if (browser.selected < 0 || browser.selected >= int(browser.entries.size()) ||
        browser.entries[browser.selected].directory)
        return;
    browserPreviewDisplay = display;
    pendingBrowserPreview = browser.entries[browser.selected].path;
    startBrowserPreview();
}

bool isBrowserKit(const std::filesystem::path& path) const {
    auto extension = path.extension().wstring();
    for (auto& c : extension)
        c = wchar_t(std::towlower(c));
    return extension == L".kickkit";
}
std::wstring surfaceBrowserPath(const BrowserState& browser) const {
    return browser.directory.empty() ? L"Choisir un dossier" : browser.directory.wstring();
}

std::vector<BrowserEntry> browserEntries(const std::filesystem::path& directory) const {
    std::vector<BrowserEntry> entries;
    std::error_code error;
    if (directory.empty())
        return entries;
    for (std::filesystem::directory_iterator it(directory, error), end; !error && it != end;
         it.increment(error)) {
        if (lab::isLibraryInternal(it->path().filename()))
            continue;
        const auto type = it->symlink_status(error);
        if (error)
            break;
        const bool folder = std::filesystem::is_directory(type);
        const bool file = std::filesystem::is_regular_file(type);
        if (folder ||
            (file && (lab::isLibraryWave(it->path()) || (libraryPage == 2 && isBrowserKit(it->path())))))
            entries.push_back({it->path(), folder});
    }
    const auto folded = [](const auto& path) {
        auto name = path.filename().wstring();
        for (auto& c : name)
            c = wchar_t(std::towlower(c));
        return name;
    };
    std::sort(entries.begin(), entries.end(), [&](const auto& a, const auto& b) {
        return a.directory != b.directory ? a.directory > b.directory : folded(a.path) < folded(b.path);
    });
    return entries;
}
void setBrowserCursor(BrowserState& browser, int index) {
    browser.selected = std::clamp(index, 0, std::max(0, int(browser.entries.size()) - 1));
    browser.scroll = std::clamp(browser.scroll, std::max(0, browser.selected - 4),
                                std::min(browser.selected, std::max(0, int(browser.entries.size()) - 5)));
}
void populateBrowserContents(const std::filesystem::path& highlight = {}) {
    auto& tree = browsers[0];
    auto& files = browsers[1];
    files.entries.clear();
    files.selected = files.scroll = 0;
    files.previewError.clear();
    files.directory = tree.directory;
    browserKit.clear();
    if (tree.entries.empty())
        return;
    const auto& item = tree.entries[tree.selected];
    files.directory = item.directory ? item.path : tree.directory;
    if (!item.directory && isBrowserKit(item.path)) {
        browserKit = item.path;
        std::string error;
        for (const auto& path : lab::Engine::kitSamples(item.path.u8string(), library.u8string(), error))
            files.entries.push_back({std::filesystem::u8path(path), false});
        if (!error.empty())
            files.previewError = wide(error);
    } else {
        files.entries = browserEntries(files.directory);
        if (item.path == tree.directory)
            files.entries.erase(std::remove_if(files.entries.begin(), files.entries.end(),
                                               [](const auto& entry) { return entry.directory; }),
                                files.entries.end());
    }
    if (!highlight.empty()) {
        const auto found = std::find_if(files.entries.begin(), files.entries.end(),
                                        [&](const auto& entry) { return entry.path == highlight; });
        if (found != files.entries.end())
            setBrowserCursor(files, int(found - files.entries.begin()));
    }
}
void refreshBrowserTree(const std::filesystem::path& preferred = {}, const std::filesystem::path& file = {}) {
    auto& tree = browsers[0];
    const auto old = preferred.empty() && tree.selected < int(tree.entries.size())
                         ? tree.entries[tree.selected].path
                         : preferred;
    tree.entries = browserEntries(tree.directory);
    const bool ownWaves = std::any_of(tree.entries.begin(), tree.entries.end(), [&](const auto& entry) {
        return !entry.directory && !isBrowserKit(entry.path);
    });
    tree.entries.erase(
        std::remove_if(tree.entries.begin(), tree.entries.end(),
                       [&](const auto& entry) { return !entry.directory && !isBrowserKit(entry.path); }),
        tree.entries.end());
    if (ownWaves)
        tree.entries.push_back({tree.directory, true});
    const auto selected = std::find_if(tree.entries.begin(), tree.entries.end(),
                                       [&](const auto& entry) { return entry.path == old; });
    if (selected != tree.entries.end())
        setBrowserCursor(tree, int(selected - tree.entries.begin()));
    else
        setBrowserCursor(tree, tree.selected);
    populateBrowserContents(file);
}
void openBrowserPage(int page) {
    stopBrowserPreview();
    pendingBrowserFile.clear();
    libraryPage = std::clamp(page, 0, 3);
    auto& tree = browsers[0];
    tree.directory = libraryRoots[libraryPage];
    tree.selected = tree.scroll = 0;
    tree.entries.clear();
    surface.openSection(lab::DisplayModule::Browser, lab::DisplayModule::Browser);
    refreshBrowserTree();
    status = std::wstring(L"Browser · ") + libraryNames[libraryPage];
}
void selectSurfaceBrowserEntry(int display, int index, bool audition) {
    auto& browser = browsers[display];
    if (index < 0 || index >= int(browser.entries.size()))
        return;
    const bool changed = index != browser.selected;
    setBrowserCursor(browser, index);
    if (display == 0) {
        if (changed) {
            pendingBrowserFile.clear();
            stopBrowserPreview();
            populateBrowserContents();
        }
    } else if (audition && browser.auditionMode == 1)
        auditionSurfaceBrowser(1);
    else if (changed) {
        browser.previewError.clear();
        stopBrowserPreview();
    }
}
void moveSurfaceBrowserSelection(int display, int delta) {
    const auto& browser = browsers[display];
    if (browser.entries.empty() || !delta)
        return;
    const int index = std::clamp(browser.selected + (delta > 0 ? 1 : -1), 0, int(browser.entries.size()) - 1);
    if (index != browser.selected)
        selectSurfaceBrowserEntry(display, index, true);
}
void focusBrowserFiles() {
    surface.focusDisplay(1);
    if (browsers[1].auditionMode == 1)
        auditionSurfaceBrowser(1);
}
void moveSurfaceBrowserCategory(int display, int delta) {
    auto& tree = browsers[0];
    auto& pane = browsers[display];
    if (delta < 0) {
        const auto old = tree.directory;
        if (old.empty() || old == libraryRoots[libraryPage]) {
            surface.focusDisplay(0);
            return;
        }
        tree.directory = old.parent_path();
        tree.entries.clear();
        tree.selected = tree.scroll = 0;
        stopBrowserPreview();
        refreshBrowserTree(old);
        surface.focusDisplay(0);
        return;
    }
    if (pane.entries.empty())
        return;
    const auto entry = pane.entries[pane.selected];
    if (!entry.directory) {
        if (display == 0)
            focusBrowserFiles();
        return;
    }
    if (entry.path == tree.directory) {
        focusBrowserFiles();
        return;
    }
    stopBrowserPreview();
    tree.directory = entry.path;
    tree.entries.clear();
    tree.selected = tree.scroll = 0;
    refreshBrowserTree();
    if (tree.entries.size() == 1 && tree.entries[0].path == tree.directory)
        focusBrowserFiles();
    else
        surface.focusDisplay(0);
}
void setBrowserPendingFile() {
    const auto& pane = browsers[1];
    if (pane.entries.empty())
        return;
    const auto& entry = pane.entries[pane.selected];
    if (entry.directory) {
        moveSurfaceBrowserCategory(1, 1);
        return;
    }
    pendingBrowserFile = entry.path;
    status = L"Sélection · " + entry.path.filename().wstring();
}
void loadSurfaceBrowserSelection(int display) {
    if (display == 0) {
        focusBrowserFiles();
        return;
    }
    auto& pane = browsers[1];
    if (pane.entries.empty()) {
        status = L"Ce dossier est vide.";
        return;
    }
    const auto entry = pane.entries[pane.selected];
    if (entry.directory) {
        moveSurfaceBrowserCategory(1, 1);
        return;
    }
    const auto current = workspaceSnapshot();
    const int pad = selected;
    std::string error;
    stopBrowserPreview();
    if (isBrowserKit(entry.path)) {
        if (!engine.openKit(entry.path.u8string(), library.u8string(), error, current.sequence)) {
            status = wide(error);
            return;
        }
    } else if (!engine.loadForSequence(current.sequence, pad, entry.path.u8string(), error)) {
        status = L"Chargement impossible · " + wide(error);
        return;
    }
    pendingBrowserFile.clear();
    status = (isBrowserKit(entry.path) ? L"Kit chargé · " : L"Pad " + padName(pad) + L" · ") +
             entry.path.filename().wstring();
    markProjectDirty();
}
void loadBrowserKit() {
    if (browserKit.empty())
        return;
    std::string error;
    stopBrowserPreview();
    if (engine.openKit(browserKit.u8string(), library.u8string(), error, workspaceSnapshot().sequence)) {
        markProjectDirty();
        status = L"Kit chargé · " + browserKit.filename().wstring();
    } else
        status = wide(error);
}

void showSurfaceBrowser(int) {
    tab = 0;
    if (surface.displays[0].module != lab::DisplayModule::Browser) {
        beforeBrowser = surface;
        hasBrowserReturn = true;
    }
    openBrowserPage(0);
}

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

void setVolumeKnob(int knob, double ratio) {
    if (knob == 0) {
        engine.setVolume(ratio);
        markProjectDirty();
    }
    return;
}

void setSwingKnob(int knob, double ratio) {
    if (knob == 0) {
        engine.setSequenceSwing(50 + int(std::lround(ratio * 25)));
        markProjectDirty();
    }
    return;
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

void setMidiProgramKnob(int knob, double ratio) {
    const auto snapshot = engine.snapshot();
    const auto& program = snapshot.programs[snapshot.program];
    engine.setMidiProgram(knob == 0 ? 1 + int(std::lround(ratio * 15)) : program.midiChannel,
                          knob == 1 ? int(std::lround(ratio * (128 - lab::Pads))) : program.midiFirstNote);
    markProjectDirty();
    return;
}

void setMixerKnob(int display, int knob, double ratio) {
    const int track = mixerTrackFor(display, knob);
    if (mixerParameter == 0)
        engine.setTrackLevel(track, std::round(ratio * 100.) / 100., selectedSequence());
    else
        engine.setTrackPan(track, ratio * 2. - 1., selectedSequence());
    markProjectDirty();
    writeTrackAutomationPoint(track);
    return;
}

void setPadMixerKnob(int display, int knob, double ratio) {
    const int pad = padMixerPadFor(display, knob);
    if (padMixerParameter == 0)
        engine.setPadLevel(pad, ratio * 2.);
    else
        engine.setPadPan(pad, ratio * 2. - 1.);
    markProjectDirty();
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

void setPadPerformKnob(int knob, double ratio) {
    auto snapshot = engine.snapshot();
    if (knob == 0)
        engine.setPerformanceMode(lab::PerformanceMode(std::clamp(int(std::lround(ratio * 3)), 0, 3)));
    else if (knob == 1) {
        const int source = std::clamp(int(std::lround(ratio * 15)), 0, 15);
        if (snapshot.sequences[snapshot.sequence].editMelodyTrack >= 0)
            engine.selectMelodyTrack(source);
        else
            engine.setMelodicSourcePad(source);
    } else if (knob == 2)
        engine.setRootNote(24 + std::clamp(int(std::lround(ratio * 60)), 0, 60));
    else
        engine.setViewBar(
            std::clamp(int(std::lround(ratio * (snapshot.sequences[snapshot.sequence].bars - 1))), 0,
                       snapshot.sequences[snapshot.sequence].bars - 1));
    if (knob < 3)
        markProjectDirty();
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

void turnMacroMotionKnob(int display, int knob, int delta) {
    if (display == 0)
        setMacroMotionRatio(knob, macroMotionRatio(engine.snapshot().macroMotion[motionIndex()], knob) +
                                      delta * (knob == 0 ? .25 : .01));
    return;
}

void turnKeygroupsKnob(int knob, int delta) {
    const auto snapshot = engine.snapshot();
    const double step = knob == 0 ? 1. / (lab::Pads - 1) : 1. / 127.;
    setKeyZoneRatio(knob, keyZoneRatio(snapshot, knob) + delta * step);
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

void turnSwingKnob(int knob, int delta) {
    if (knob == 0) {
        const auto snapshot = engine.snapshot();
        engine.setSequenceSwing(snapshot.sequences[snapshot.sequence].swing + delta);
        markProjectDirty();
    }
    return;
}

void turnNoteRepeatKnob(int knob, int delta) {
    if (knob == 0)
        engine.setRepeatDivision(delta > 0 ? engine.snapshot().repeatDivision * 2
                                           : std::max(4, engine.snapshot().repeatDivision / 2));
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

void turnPadMixerKnob(int display, int knob, int delta) {
    const int pad = padMixerPadFor(display, knob);
    const auto edit = engine.padEdit(pad);
    if (padMixerParameter == 0)
        engine.setPadLevel(pad, (std::round(edit.gain * 100.) + delta) / 100.);
    else
        engine.setPadPan(pad, (std::round(edit.pan * 100.) + delta) / 100.);
    markProjectDirty();
    return;
}

void turnMidiProgramKnob(int knob, int delta) {
    const auto snapshot = engine.snapshot();
    const auto& program = snapshot.programs[snapshot.program];
    engine.setMidiProgram(std::clamp(program.midiChannel + (knob == 0 ? delta : 0), 1, 16),
                          std::clamp(program.midiFirstNote + (knob == 1 ? delta : 0), 0, 128 - lab::Pads));
    markProjectDirty();
    return;
}

void turnChordsKnob(int knob, int delta) {
    const auto snapshot = engine.snapshot();
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    const double step = knob == 0 ? .5 : knob == 1 ? 1. / (freeChordBank(sequence) ? 101. : 72.) : 1.;
    setChordRatio(knob, chordRatio(sequence, knob) + delta * step);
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

void turnRoutingKnob(int display, int knob, int delta) {
    const auto snapshot = engine.snapshot();
    double step = .01;
    if (display == 1 && knob == 0)
        step = 1. / (lab::SendBuses - 1);
    if (display == 1 && knob == 2)
        step =
            1. /
            std::max(1,
                     lab::insertParameterCount(snapshot.returns[routingBus].inserts[routingSlot].effect) - 1);
    setRoutingRatio(display, knob, routingRatio(snapshot, display, knob) + delta * step);
    return;
}

void turnMixerKnob(int display, int knob, int delta) {
    const int track = mixerTrackFor(display, knob);
    const auto snapshot = workspaceSnapshot();
    const auto data = snapshot.sequences[snapshot.sequence].tracks[track];
    if (mixerParameter == 0)
        engine.setTrackLevel(track, (std::round(data.level * 100.) + delta) / 100., selectedSequence());
    else
        engine.setTrackPan(track, (std::round(data.pan * 100.) + delta) / 100., selectedSequence());
    markProjectDirty();
    writeTrackAutomationPoint(track);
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

void turnPadPerformKnob(int knob, int delta) {
    auto snapshot = engine.snapshot();
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    if (knob == 0)
        engine.setPerformanceMode(
            lab::PerformanceMode(std::clamp(int(sequence.mode) + (delta > 0 ? 1 : -1), 0, 3)));
    else if (knob == 1) {
        const int source = std::clamp(sequence.melodySourceTrack() + (delta > 0 ? 1 : -1), 0, 15);
        if (sequence.editMelodyTrack >= 0)
            engine.selectMelodyTrack(source);
        else
            engine.setMelodicSourcePad(source);
    } else if (knob == 2)
        engine.setRootNote(sequence.rootNote + (delta > 0 ? 1 : -1));
    else
        engine.setViewBar(snapshot.viewBar + (delta > 0 ? 1 : -1));
    if (knob < 3)
        markProjectDirty();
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

std::wstring midiModeName(lab::MidiCcMode mode) const {
    if (mode == lab::MidiCcMode::Auto)
        return L"AUTO";
    if (mode == lab::MidiCcMode::Relative1)
        return L"REL 1/127";
    if (mode == lab::MidiCcMode::Relative65)
        return L"REL 63/65";
    return L"ABS";
}

void chooseDisplayKnobMode(int index) {
    auto& binding = midiQlinks[index];
    constexpr std::array<lab::MidiCcMode, 4> modes{lab::MidiCcMode::Auto, lab::MidiCcMode::Relative1,
                                                   lab::MidiCcMode::Relative65, lab::MidiCcMode::Absolute};
    HMENU menu = CreatePopupMenu();
    if (!menu)
        return;
    for (unsigned i = 0; i < modes.size(); ++i)
        AppendMenuW(menu, MF_STRING | (binding.mode == modes[i] ? MF_CHECKED : 0), i + 1,
                    midiModeName(modes[i]).c_str());
    POINT point{};
    GetCursorPos(&point);
    const unsigned choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, point.x,
                                           point.y, 0, window, nullptr);
    DestroyMenu(menu);
    if (choice == 0)
        return;
    binding = {binding.channel, binding.cc, modes[choice - 1]};
    status = saveMidiProfile() ? L"Mode du potard sauvegardé." : L"Impossible de sauvegarder le profil MIDI.";
}

std::wstring midiInputName() const {
    int count = 0;
    std::wstring surfaceName;
    for (const auto& port : midiPorts)
        if (port.handle) {
            ++count;
            if (port.role == MidiRole::Surface)
                surfaceName = port.name;
        }
    if (!count)
        return L"Choisir des entrées MIDI";
    if (count == 1 && !surfaceName.empty())
        return surfaceName;
    return number(count) + L" entrées · " + (surfaceName.empty() ? L"sans surface" : surfaceName);
}

int midiControlPages(bool lpd = false) const {
    return lpd ? 3 : 8 + (lab::MidiCommandCount + 3) / 4;
}

std::wstring midiLastMessage(bool lpd) const {
    const unsigned count = lpd ? lpdMessageCount : midiMessageCount;
    if (!count)
        return lpd ? L"Aucun message reçu du LPD8" : L"Aucun message reçu de la surface";
    const unsigned packed = lpd ? lpdLastPacked : midiLastPacked;
    const int midiStatus = packed & 255, type = midiStatus & 0xf0, channel = midiStatus & 15,
              data1 = (packed >> 8) & 127, data2 = (packed >> 16) & 127;
    std::wstring kind = type == 0x90   ? L"NOTE ON"
                        : type == 0x80 ? L"NOTE OFF"
                        : type == 0xb0 ? L"CC"
                                       : L"MIDI";
    return kind + L"  canal " + number(channel + 1) + L"  donnée " + number(data1) + L"  valeur " +
           number(data2) + L"  ·  #" + number(int(count));
}

std::wstring midiCommandBindingText(const lab::MidiCommandBinding& binding) const {
    if (binding.kind == lab::MidiMessageKind::None)
        return L"Non assigné";
    const std::wstring behaviour = binding.buttonMode == lab::MidiButtonMode::Toggle ? L"TOGGLE"
                                   : binding.buttonMode == lab::MidiButtonMode::Gate ? L"GATE"
                                                                                     : L"MOMENTARY";
    return std::wstring(binding.kind == lab::MidiMessageKind::Note ? L"Note " : L"CC ") +
           number(binding.number) + L" · ch " + number(binding.channel + 1) + L" · " + behaviour;
}

std::wstring midiPadBindingText(const lab::MidiPadBinding& binding) const {
    if (binding.note < 0)
        return L"Non assigné";
    return L"Note " + number(binding.note) + L" · canal " + number(binding.channel + 1);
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

void moveInsertCatalogMenu(int dx, int dy) {
    if (dx < 0)
        showFxPads(true);
    else if (dy)
        moveFxCatalog(dy);
    return;
}

void moveInsertsMenu(int dx, int dy) {
    if (dy < 0 || dx < 0)
        showFxPads(true);
    else if (dx > 0)
        surface.focusDisplay(1);
    return;
}

void moveSettingsMenu(int dx, int dy) {
    if (dx)
        surface.focusDisplay(dx > 0 ? 1 : 0);
    if (dy)
        turnSurfaceMenu(dy);
    return;
}

void moveSequencerMenu(int dx, int dy) {
    if (dx)
        selectStepBar(workspaceSnapshot().viewBar + dx);
    if (dy)
        selectStepTrack(stepTrack + dy);
    return;
}

void moveProgramsMenu(int dx, int dy) {
    const int first = surface.focusedDisplay * 8;
    int local = std::clamp(programSelected - first, 0, 7);
    int row = local / 2, col = local % 2;
    col = std::clamp(col + dx, 0, 1);
    row = std::clamp(row + dy, 0, 3);
    programSelected = first + row * 2 + col;
    return;
}

void moveTrackMuteMenu(int dx, int dy) {
    const int first = surface.focusedDisplay * 8;
    int local = std::clamp(stepTrack - first, 0, 7);
    int row = local / 2, col = local % 2;
    col = std::clamp(col + dx, 0, 1);
    row = std::clamp(row + dy, 0, 3);
    selectTrack(first + row * 2 + col);
    return;
}

void moveMixerMenu(int dx, int dy) {
    if (dx) {
        mixerBank = std::clamp(mixerBank + (dx > 0 ? 1 : -1), 0, 1);
        showSurfaceMixer();
    }
    if (dy) {
        mixerParameter = std::clamp(mixerParameter + (dy > 0 ? 1 : -1), 0, 1);
    }
    return;
}

void movePadMixerMenu(int dx, int dy) {
    if (dx) {
        padMixerBank = std::clamp(padMixerBank + (dx > 0 ? 1 : -1), 0, 1);
        showSurfacePadMixer();
    }
    if (dy) {
        padMixerParameter = std::clamp(padMixerParameter + (dy > 0 ? 1 : -1), 0, 1);
    }
    return;
}

void moveNextSequenceMenu(int dx, int dy) {
    if (dx)
        turnSurfaceQLink(surface.focusedDisplay, 0, dx);
    if (dy)
        turnSurfaceQLink(surface.focusedDisplay, 2, dy);
    return;
}

void moveChordsMenu(int dx, int dy) {
    if (dx)
        turnSurfaceQLink(surface.focusedDisplay, 0, dx);
    if (dy)
        turnSurfaceQLink(surface.focusedDisplay, 1, -dy);
    return;
}

void movePadPerformMenu(int dx, int dy) {
    if (dx)
        turnSurfaceQLink(surface.focusedDisplay, 0, dx);
    if (dy)
        turnSurfaceQLink(surface.focusedDisplay, 2, -dy);
    return;
}

void moveSongMenu(int dx, int dy) {
    if (dx)
        turnSurfaceQLink(surface.focusedDisplay, 1, dx);
    if (dy)
        turnSurfaceQLink(surface.focusedDisplay, 2, dy);
    return;
}

void moveColorEditorMenu(int dx, int dy) {
    if (dx)
        turnSurfaceQLink(0, 0, dx);
    if (dy)
        turnSurfaceQLink(1, 1, dy);
    return;
}

void moveMidiControlMenu(int dx, const lab::DisplayModule& module) {
    auto& binding = surface.displays[surface.focusedDisplay];
    binding.page = std::clamp(binding.page + (dx > 0 ? 1 : -1), 0,
                              midiControlPages(module == lab::DisplayModule::LpdMidiControl) - 1);
    return;
}

void moveTempoMenu(int dx, int dy) {
    if (dx)
        turnSurfaceQLink(surface.focusedDisplay, 0, dx);
    if (dy)
        turnSurfaceQLink(surface.focusedDisplay, 1, -dy);
    return;
}

void moveInsertPadsMenu(int dx, int dy) {
    if (dx)
        moveFxPad(dx);
    else if (dy > 0) {
        if (fxChoosingSlot)
            selectedInsert = std::min(selectedInsert + 1, lab::InsertSlots - 1);
        else
            showFxPads(true);
    } else if (dy < 0) {
        if (selectedInsert > 0)
            --selectedInsert;
        else
            showFxPads();
    }
    return;
}

void moveBrowserMenu(int dx, int dy) {
    if (dx < 0) {
        if (surface.focusedDisplay == 1) {
            stopBrowserPreview();
            surface.focusDisplay(0);
        } else
            moveSurfaceBrowserCategory(0, -1);
    }
    if (dx > 0 && surface.focusedDisplay == 0)
        focusBrowserFiles();
    if (dy)
        moveSurfaceBrowserSelection(surface.focusedDisplay, dy);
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

void turnInsertPadsMenu(int delta) {
    if (fxChoosingSlot)
        selectedInsert = std::clamp(selectedInsert + (delta > 0 ? 1 : -1), 0, lab::InsertSlots - 1);
    else
        moveFxPad(delta > 0 ? 1 : -1);
    return;
}

void turnSettingsMenu(int delta) {
    if (surface.focusedDisplay == 0) {
        settingsCategory = std::clamp(settingsCategory + (delta > 0 ? 1 : -1), 0, 3);
        settingsChoice = 0;
    } else
        settingsChoice = std::clamp(settingsChoice + (delta > 0 ? 1 : -1), 0, 3);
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

void turnInsertsMenu(int delta) {
    const auto binding = surface.displays[surface.focusedDisplay];
    const int slot = (binding.slot + (delta > 0 ? 1 : -1) + lab::InsertSlots) % lab::InsertSlots;
    selectedInsert = slot;
    arrangeSurfaceInsertPages(binding.pad, slot, surface.focusedDisplay);
    status = L"FX — rotation : slot " + number(slot + 1) + L" sélectionné.";
    return;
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

void activateInsertPadsMenu() {
    if (fxChoosingSlot)
        openFxCatalog();
    else
        showFxPads(true);
    return;
}

void activateSettingsMenu() {
    if (surface.focusedDisplay == 0)
        surface.focusDisplay(1);
    else
        activateSettingsAction(settingsChoice);
    return;
}

void activateKeygroupsMenu() {
    const auto snapshot = engine.snapshot();
    if (snapshot.programs[snapshot.program].keyZones)
        engine.trigger(selected);
    return;
}

void activateBrowserMenu() {
    if (surface.focusedDisplay == 0)
        moveSurfaceBrowserCategory(0, 1);
    else
        setBrowserPendingFile();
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

void activateEditOperationsMenu() {
    if (surface.focusedDisplay == 0)
        copyEditPad();
    else
        eraseEditNotes();
    return;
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

bool clickQLinksDisplay(int x, int y, bool right, int& display) {
    for (int row = 0; row < 4; ++row) {
        if (!surfaceMixerTrackBox(display, row).contains(x, y))
            continue;
        selectedQLink = display * 4 + row;
        if (right)
            chooseQLinkTarget(selectedQLink);
        break;
    }
    return true;
}

bool clickAudioTimelineDisplay(int x, int y, int& display) {
    const auto snapshot = engine.snapshot();
    const int count = int(snapshot.sequences[snapshot.sequence].audioRegions.size());
    const int first = std::clamp(audioRegionSelected - 1, 0, std::max(0, count - 4));
    for (int row = 0; row < 4 && first + row < count; ++row) {
        if (audioRegionBox(display, row).contains(x, y))
            audioRegionSelected = first + row;
    }
    return true;
}

bool clickMidiProgramDisplay(int x, int y, bool right, int& display) {
    const auto box = surfaceDisplayBox(display);
    if (!right && Box{box.x + 36, box.y + 207, box.w - 72, 47}.contains(x, y))
        midiOutputMenu();
    return true;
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

bool clickProgramsDisplay(int x, int y, bool right, int& display) {
    for (int local = 0; local < 8; ++local)
        if (surfaceDisplayItemBox(display, local).contains(x, y)) {
            programSelected = display * 8 + local;
            if (right)
                assignSelectedProgram();
            return true;
        }
    return true;
}

bool clickMixerDisplay(int x, int y, bool right, int& display) {
    for (int channel = 0; channel < 4; ++channel)
        if (trackMixerChannelBox(display, channel).contains(x, y)) {
            const int track = mixerTrackFor(display, channel);
            selectTrack(track);
            if (right)
                toggleTrackMute(track);
            return true;
        }
    return true;
}

bool clickPadMixerDisplay(int x, int y, bool right, int& display) {
    for (int row = 0; row < 4; ++row)
        if (surfaceMixerTrackBox(display, row).contains(x, y)) {
            const int pad = padMixerPadFor(display, row);
            selectPad(pad);
            if (right)
                toggleProgramPadMute(pad);
            return true;
        }
    return true;
}

bool clickPadMuteDisplay(int x, int y, int& display) {
    for (int local = 0; local < 8; ++local)
        if (surfaceTrackMuteBox(display, local).contains(x, y)) {
            const int pad = display * 8 + local;
            selectPad(pad);
            toggleProgramPadMute(pad);
            return true;
        }
    return true;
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

bool clickLpdPageDisplay(int x, int y, bool right, int& display) {
    if (lpdPage >= 6 && masterFxToggleBox(display).contains(x, y)) {
        const int stage = (lpdPage - 6) * 2 + display;
        engine.setMasterStage(lab::MasterStage(stage), !engine.snapshot().masterFx.enabled[stage]);
        markProjectDirty();
        return true;
    }
    for (int row = 0; row < 4; ++row)
        if (surfaceMixerTrackBox(display, row).contains(x, y)) {
            selectedMacro = display * 4 + row;
            if (right && lpdPage >= 4 && lpdPage < 6)
                chooseQLinkTarget(selectedMacro, true);
            break;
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

bool clickTrackMuteDisplay(int x, int y, bool right, int& display) {
    for (int local = 0; local < 8; ++local)
        if (surfaceTrackMuteBox(display, local).contains(x, y)) {
            const int track = display * 8 + local;
            selectTrack(track);
            if (right || surface.shift)
                toggleTrackSolo(track);
            else
                toggleTrackMute(track);
            return true;
        }
    return true;
}

bool clickRoutingDisplay(int x, int y, bool right, int& display) {
    if (display == 0 && routingNotesBox().contains(x, y))
        chooseRoutingNotesTrack(right);
    if (display == 1)
        for (int slot = 0; slot < lab::InsertSlots; ++slot) {
            if (!returnInsertBox(slot).contains(x, y))
                continue;
            selectReturnInsert(slot);
            if (right)
                toggleReturnBypass();
            break;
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

bool clickBrowserDisplay(int x, int y, bool right, int& display) {
    auto& browser = browsers[display];
    if (surfaceBrowserSourceBox(display).contains(x, y) ||
        surfaceBrowserCategoryBox(display).contains(x, y)) {
        chooseBrowserSource(display, surfaceBrowserSourceBox(display));
        return true;
    }
    if (surfaceBrowserPreviousBox(display).contains(x, y)) {
        moveSurfaceBrowserCategory(display, -1);
        return true;
    }
    if (surfaceBrowserNextBox(display).contains(x, y)) {
        moveSurfaceBrowserCategory(display, 1);
        return true;
    }
    for (int row = 0; row < 5; ++row)
        if (surfaceBrowserFileBox(display, row).contains(x, y)) {
            selectSurfaceBrowserEntry(display, browser.scroll + row, !right);
            if (right)
                manageLibrary(display, surfaceBrowserFileBox(display, row));
            return true;
        }
    if (surfaceBrowserModeBox(display).contains(x, y)) {
        browser.auditionMode = (browser.auditionMode + 1) % 3;
        browser.previewError.clear();
        if (browser.auditionMode == 1)
            auditionSurfaceBrowser(display);
        else if (browserPreviewDisplay == display)
            stopBrowserPreview();
        return true;
    }
    if (surfaceBrowserAuditionBox(display).contains(x, y)) {
        if (display == 0)
            focusBrowserFiles();
        else
            auditionSurfaceBrowser(1);
        return true;
    }
    if (surfaceBrowserLoadBox(display).contains(x, y)) {
        if (display == 0)
            moveSurfaceBrowserCategory(0, 1);
        else
            loadSurfaceBrowserSelection(1);
        return true;
    }
    if (surfaceBrowserManageBox(display).contains(x, y)) {
        manageLibrary(display, surfaceBrowserManageBox(display));
        return true;
    }
    return true;
}

bool clickInsertPadsDisplay(int x, int y, bool right, int& display) {
    fxPad = fxFirstPad + display;
    selectPad(fxPad);
    for (int slot = 0; slot < lab::InsertSlots; ++slot)
        if (surfaceBrowserFileBox(display, slot).contains(x, y)) {
            selectedInsert = slot;
            showFxPads(true);
            if (!right)
                openFxCatalog();
            return true;
        }
    showFxPads(fxChoosingSlot);
    return true;
}

bool clickInsertCatalogDisplay(int x, int y, int& display) {
    if (display == 0)
        return true;
    const int start = std::clamp(fxCatalogCursor - 2, 0, int(lab::InsertEffect::Count) - 5);
    for (int row = 0; row < 5; ++row)
        if (surfaceBrowserFileBox(1, row).contains(x, y)) {
            fxCatalogCursor = start + row;
            confirmFxCatalog();
            return true;
        }
    return true;
}

bool clickSettingsDisplay(int x, int y, int& display) {
    for (int row = 0; row < 4; ++row)
        if (surfaceBrowserFileBox(display, row).contains(x, y)) {
            if (display == 0) {
                settingsCategory = row;
                settingsChoice = 0;
            } else
                activateSettingsAction(row);
            return true;
        }
    return true;
}

bool clickInsertsDisplay(int x, int y, int& display, lab::DisplayBinding& binding) {
    const auto current = workspaceSnapshot();
    if (surfacePagePreviousBox(display).contains(x, y)) {
        showFxPads(true);
        return true;
    }
    if (surfacePageNextBox(display).contains(x, y)) {
        openFxCatalog();
        return true;
    }
    for (int slot = 0; slot < lab::InsertSlots; ++slot)
        if (surfaceInsertSlotBox(display, slot).contains(x, y)) {
            selectedInsert = slot;
            arrangeSurfaceInsertPages(binding.pad, slot, display);
            return true;
        }
    if (surfaceInsertEffectBox(display).contains(x, y)) {
        selectedInsert = binding.slot;
        openFxCatalog();
        return true;
    }
    if (surfaceInsertBypassBox(display).contains(x, y)) {
        auto edit = engine.padEdit(binding.pad, current.program);
        auto& insert = edit.inserts[binding.slot];
        if (insert.effect != lab::InsertEffect::None) {
            insert.bypass = !insert.bypass;
            engine.setEdit(binding.pad, edit, current.program);
            markProjectDirty();
        }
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

bool clickMidiControlDisplay(int x, int y, bool right, int& display, lab::DisplayBinding& binding) {
    const bool lpd = binding.module == lab::DisplayModule::LpdMidiControl;
    for (int controller = 0; controller < 2; ++controller)
        if (surfaceMidiControllerBox(display, controller).contains(x, y)) {
            if (bool(controller) != lpd)
                showSurfaceMidiControl(display, controller != 0);
            return true;
        }
    if (surfaceMidiDeviceBox(display).contains(x, y)) {
        if (host)
            midiMenu();
        else
            midiPickerRelease = right ? WM_RBUTTONUP : WM_LBUTTONUP;
        return true;
    }
    if (surfaceMidiPreviousBox(display).contains(x, y)) {
        binding.page = std::max(0, binding.page - 1);
        return true;
    }
    if (surfaceMidiNextBox(display).contains(x, y)) {
        binding.page = std::min(midiControlPages(lpd) - 1, binding.page + 1);
        return true;
    }
    if (lpd) {
        clickLpdMidiBinding(display, binding.page, x, y, right);
        return true;
    }
    for (int row = 0; row < 4; ++row)
        if (surfaceMidiBindingBox(display, row).contains(x, y)) {
            if (binding.page < 4) {
                const int target = binding.page * 4 + row;
                if (right)
                    chooseDisplayKnobMode(target);
                else {
                    clearMidiLearn();
                    midiLearnTarget = target;
                    status = L"MIDI Learn armé pour P" + number(target + 1) +
                             L" — tourne maintenant le contrôle physique.";
                }
            } else if (binding.page < 8) {
                const int target = padGroup * lab::SurfacePads + (binding.page - 4) * 4 + row;
                auto& learned = midiPads[target];
                const std::wstring padLabel = std::wstring(1, wchar_t(L'A' + target / lab::SurfacePads)) +
                                              number(target % lab::SurfacePads + 1);
                if (right) {
                    learned = {};
                    const bool saved = saveMidiProfile();
                    status = L"Pad " + padLabel +
                             (saved ? L" : affectation effacée." : L" : effacement non sauvegardé.");
                } else {
                    clearMidiLearn();
                    midiLearnPad = target;
                    status =
                        L"MIDI Learn armé pour PAD " + padLabel + L" — frappe maintenant le pad physique.";
                }
            } else {
                const int target = (binding.page - 8) * 4 + row;
                if (target >= lab::MidiCommandCount)
                    return true;
                auto& learned = midiCommands[target];
                if (right && target == int(lab::MidiCommandTarget::Turn)) {
                    learned.mode = learned.mode == lab::MidiCcMode::Absolute    ? lab::MidiCcMode::Relative1
                                   : learned.mode == lab::MidiCcMode::Relative1 ? lab::MidiCcMode::Relative65
                                                                                : lab::MidiCcMode::Absolute;
                    const bool saved = saveMidiProfile();
                    status = L"Rotation 4D : mode " + midiModeName(learned.mode) +
                             (saved ? L" · profil sauvegardé." : L" · sauvegarde impossible.");
                } else if (target == int(lab::MidiCommandTarget::Slide)) {
                    if (right) {
                        ribbonMidi = {};
                        ribbonLearn = false;
                        saveMidiProfile();
                    } else
                        learnSlide();
                } else if (right) {
                    learned = {};
                    const bool saved = saveMidiProfile();
                    status = midiCommandLabels[target] +
                             (saved ? L" : affectation effacée." : L" : effacement non sauvegardé.");
                } else {
                    clearMidiLearn();
                    midiLearnCommand = target;
                    status = L"MIDI Learn armé pour " + midiCommandLabels[target] +
                             L" — actionne le contrôle physique.";
                }
            }
            return true;
        }
    return true;
}

bool surfaceBrowserDoubleClick(int x, int y) {
    for (int display = 0; display < lab::SurfaceDisplays; ++display) {
        auto& binding = surface.displays[display];
        if (binding.module != lab::DisplayModule::Browser || !surfaceDisplayBox(display).contains(x, y))
            continue;
        auto& browser = browsers[display];
        surface.focusDisplay(display);
        for (int row = 0; row < 5; ++row)
            if (surfaceBrowserFileBox(display, row).contains(x, y)) {
                const int index = browser.scroll + row;
                if (index < 0 || index >= int(browser.entries.size()))
                    return true;
                selectSurfaceBrowserEntry(display, index, false);
                if (display == 0 || browser.entries[index].directory)
                    moveSurfaceBrowserCategory(display, 1);
                else
                    loadSurfaceBrowserSelection(1);
                return true;
            }
        return true;
    }
    return false;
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

enum class FutureContext {
    Pad,
    Step,
    Pattern,
    Mixer
};
FutureContext futureContext() const {
    const auto module = surface.displays[surface.focusedDisplay].module;
    if (module == lab::DisplayModule::Sequencer || module == lab::DisplayModule::Events ||
        module == lab::DisplayModule::ListEdit)
        return FutureContext::Step;
    for (const auto& binding : surface.displays)
        if (binding.module == lab::DisplayModule::NextSequence)
            return FutureContext::Pattern;
    for (const auto& binding : surface.displays)
        if (binding.module == lab::DisplayModule::Mixer || binding.module == lab::DisplayModule::PadMixer)
            return FutureContext::Mixer;
    return FutureContext::Pad;
}
std::wstring futureCommandLabel(int index) const {
    const auto module = surface.displays[0].module;
    if (index == 4 && lpdPage >= 4 && lpdPage <= 5 &&
        (module == lab::DisplayModule::LpdPage || module == lab::DisplayModule::MacroMotion))
        return module == lab::DisplayModule::MacroMotion ? L"MACROS" : L"LFO";

    static const std::array<std::wstring, 18> step = {
        L"BAR 1", L"BAR 2",    L"BAR 3", L"BAR 4",   L"BAR <",   L"BAR >",  L"FOLLOW", L"SEQ VIEW", L"COPY",
        L"PASTE", L"DUP NEXT", L"ERASE", L"TRACK −", L"TRACK +", L"EVENTS", L"GRID",   L"PLAY",     L"MENU"};
    static const std::array<std::wstring, 18> pad = {
        L"COPY",     L"PASTE",    L"ERASE",    L"UNDO",     L"COPY KIT", L"PASTE KIT",
        L"LOAD KIT", L"SAVE KIT", L"BROWSER",  L"PROGRAMS", L"PAD EDIT", L"LAYERS",
        L"FX",       L"PAD MIX",  L"AUDITION", L"MUTE PAD", L"KICK",     L"MENU"};
    static const std::array<std::wstring, 18> pattern = {
        L"COPY",    L"PASTE",      L"DUP PAT",  L"ERASE",    L"PREV PAT", L"NEXT PAT",
        L"QUEUE",   L"SELECT NOW", L"LENGTH 1", L"LENGTH 2", L"LENGTH 3", L"LENGTH 4",
        L"PROGRAM", L"COPY KIT",   L"NEW PAT",  L"SONG",     L"STEP",     L"MENU"};
    static const std::array<std::wstring, 18> mixer = {
        L"LEVEL",    L"PAN",         L"BANK 1",   L"BANK 2", L"TRACK −",   L"TRACK +",
        L"UNITY",    L"PAN C",       L"MUTE",     L"SOLO",   L"TRACK MIX", L"PAD MIX",
        L"RESET PK", L"MASTER 0 dB", L"PAD EDIT", L"FX",     L"KICK",      L"MENU"};
    index = std::clamp(index, 0, 17);
    switch (futureContext()) {
        case FutureContext::Step:
            return step[index];
        case FutureContext::Pattern:
            return pattern[index];
        case FutureContext::Mixer:
            return mixer[index];
        default:
            return pad[index];
    }
}
void activateFutureCommand(int index) {
    const auto module = surface.displays[0].module;
    if (index == 4 && lpdPage >= 4 && lpdPage <= 5) {
        if (module == lab::DisplayModule::LpdPage) {
            openMacroMotion();
            return;
        }
        if (module == lab::DisplayModule::MacroMotion) {
            showMacros(0);
            return;
        }
    }

    index = std::clamp(index, 0, 17);
    const auto context = futureContext();
    auto snapshot = workspaceSnapshot();
    if (context == FutureContext::Step) {
        activateStepCommand(index, snapshot);
        return;
    }
    if (context == FutureContext::Pattern) {
        activatePatternCommand(index, snapshot);
        return;
    }
    if (context == FutureContext::Mixer) {
        activateMixerCommand(index);
        return;
    }
    if (index < 3)
        dispatch({std::array{lab::SurfaceAction::Copy, lab::SurfaceAction::Paste,
                             lab::SurfaceAction::Erase}[index]});
    else if (index == 3)
        undoWorkspaceEdit();
    else if (index == 4 || index == 5) {
        auto target = workspaceEditTarget();
        target.scope = lab::EditScope::Kit;
        runWorkspaceEdit(index == 4 ? lab::SurfaceAction::Copy : lab::SurfaceAction::Paste, target);
    } else if (index == 6)
        loadKit();
    else if (index == 7)
        saveCurrentKit();
    else if (index == 8)
        showSurfaceBrowser(surface.focusedDisplay);
    else if (index == 9)
        showSurfacePrograms(surface.focusedDisplay);
    else if (index == 10)
        showSurfaceProgram(surface.focusedDisplay);
    else if (index == 11) {
        showSurfaceProgram(surface.focusedDisplay);
        surface.displays[surface.focusedDisplay].page = 4;
    } else if (index == 12)
        showSurfaceInserts(surface.focusedDisplay);
    else if (index == 13)
        showSurfacePadMixer(0);
    else if (index == 14)
        play(selected);
    else if (index == 15)
        toggleProgramPadMute(selected);
    else if (index == 16) {
        sequencerView = false;
    } else
        showSurfaceHome();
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

void activateMixerCommand(int index) {
    if (index == 0)
        mixerParameter = 0;
    else if (index == 1)
        mixerParameter = 1;
    else if (index == 2)
        showSurfaceMixer(0);
    else if (index == 3)
        showSurfaceMixer(1);
    else if (index == 4)
        selectStepTrack(stepTrack - 1);
    else if (index == 5)
        selectStepTrack(stepTrack + 1);
    else if (index == 6) {
        engine.setTrackLevel(stepTrack, 1);
        markProjectDirty();
    } else if (index == 7) {
        engine.setTrackPan(stepTrack, 0);
        markProjectDirty();
    } else if (index == 8)
        toggleTrackMute(stepTrack);
    else if (index == 9)
        toggleTrackSolo(stepTrack);
    else if (index == 10)
        showSurfaceMixer(mixerBank);
    else if (index == 11)
        showSurfacePadMixer(padMixerBank);
    else if (index == 12) {
        engine.resetMeters();
        status = L"Crêtes réinitialisées.";
    } else if (index == 13) {
        engine.setVolume(1);
        markProjectDirty();
    } else if (index == 14)
        showSurfaceProgram(surface.focusedDisplay);
    else if (index == 15)
        showSurfaceInserts(surface.focusedDisplay);
    else if (index == 16) {
        sequencerView = false;
    } else
        showSurfaceHome();
    return;
}

bool maschineClick(int x, int y, bool right) {
    if (clickRibbon(x, y, right))
        return true;
    for (int display = 0; display < 2; ++display)
        for (int soft = 0; soft < 4; ++soft)
            if (surfaceSoftButtonBox(display, soft).contains(x, y)) {
                activateSurfaceSoft(display, soft, mixerBank);
                return true;
            }
    if (clickMaschineShortcut(x, y, right))
        return true;
    if (clickMaschineUtilityButton(x, y))
        return true;
    for (int group = 0; group < 8; ++group)
        if (groupBox(group).contains(x, y)) {
            selectGroupBlock(group);
            return true;
        }
    if (clickMaschineMode(x, y))
        return true;
    if (clickMaschineSideCommand(x, y, right))
        return true;
    for (int command = 0; command < 18; ++command)
        if (futureCommandBox(command).contains(x, y)) {
            activateFutureCommand(command);
            return true;
        }
    if (clickMaschineSmallControl(x, y, right))
        return true;
    if (clickMaschinePerformanceButton(x, y, right))
        return true;
    if (clickMaschineTransport(x, y, right))
        return true;
    if (sequencerGridClick(x, y, right))
        return true;
    if (clickMaschinePad(x, y, right))
        return true;
    if (clickMaschineBrandMacro(x, y, right))
        return true;
    if (clickMaschineBrandPush(x, y, right))
        return true;
    if (brandMasterBox().contains(x, y)) {
        const auto box = brandMasterBox();
        if (y < box.y + 94)
            openLpdPage(6);
        else if (y >= box.y + 112 && y < box.y + 147) {
            engine.setVolume(std::clamp((x - (box.x + 12)) / double(box.w - 24), 0., 1.));
            markProjectDirty();
        }
        return true;
    }
    return false;
}

bool clickMaschineShortcut(int x, int y, bool right) {
    for (int index = 0; index < 12; ++index)
        if (shortcutBox(index).contains(x, y)) {
            switch (index) {
                case 0:
                    showSurfaceMidiControl(surface.focusedDisplay);
                    break;
                case 1:
                    showSurfacePrograms(surface.focusedDisplay);
                    break;
                case 2:
                    showSurfaceSong(surface.focusedDisplay);
                    break;
                case 3:
                    if (right || surface.shift)
                        showSurfacePadMixer(0);
                    else
                        showSurfaceMixer(0);
                    break;
                case 4:
                    showSurfaceBrowser(surface.focusedDisplay);
                    break;
                case 5:
                    openSampleEditor();
                    break;
                case 6:
                    dispatch({lab::SurfaceAction::PagePrevious});
                    break;
                case 7:
                    dispatch({lab::SurfaceAction::PageNext});
                    break;
                case 8:
                    if (right || surface.shift)
                        project(true);
                    else
                        fileMenu();
                    break;
                case 9:
                    openSettings();
                    break;
                case 10:
                    handleAutomationCommand(right || surface.shift);
                    break;
                case 11:
                    showMacros(surface.focusedDisplay);
                    break;
            }
            return true;
        }
    return false;
}

bool clickMaschineUtilityButton(int x, int y) {
    for (int column = 0; column < 3; ++column)
        if (utilityButtonBox(column).contains(x, y)) {
            if (column == 0)
                showSurfaceHome();
            else if (column == 1) {
                sequencerView = false;
                status = L"Vue KICK — matrice de pads active.";
            } else
                showSequencerView();
            return true;
        }
    return false;
}

bool clickMaschineMode(int x, int y) {
    for (int mode = 0; mode < 4; ++mode)
        if (modeBox(mode).contains(x, y)) {
            if (mode == 2) {
                showSurfaceChords(surface.focusedDisplay);
                return true;
            }
            if (mode == 3) {
                enterStepMode();
                return true;
            }
            if (mode == 0) {
                openPadWorkspace();
                return true;
            }
            if (mode == 1) {
                enterKeyboardMode();
                return true;
            }
            status = mode == 0 ? L"Pad Mode — les 16 pads jouent les samples du groupe."
                               : L"Keyboard — joue une hauteur puis passe sur Step pour la séquencer.";
            return true;
        }
    return false;
}

bool clickMaschineSideCommand(int x, int y, bool right) {
    for (int command = 0; command < 9; ++command)
        if (sideCommandBox(command).contains(x, y)) {
            if (command == 0)
                openFixedVelocity();
            else if (command == 1) {
                if (right || surface.shift)
                    showSurfaceRouting();
                else
                    showSurfaceSong(surface.focusedDisplay);
            } else if (command == 4)
                showVariation();
            else if (command == 2) {
                if (right || surface.shift)
                    showSurfaceLoopPoints();
                else {
                    showSurfaceNextSequence(surface.focusedDisplay);
                    status = L"Pattern / Clip — sélection des séquences KICK.";
                }
            } else if (command == 3) {
                if (right || surface.shift)
                    showSurfaceListEdit();
                else
                    showSurfaceEvents(surface.focusedDisplay);
            } else if (command == 5) {
                if (right || surface.shift)
                    undoWorkspaceEdit();
                else
                    toggleDuplicate();
            } else if (command == 6) {
                selectLatch = !selectLatch;
                if (selectLatch)
                    status = L"Select actif — choisis maintenant la piste avec un pad.";
                else
                    status = L"Select relâché — piste " + number(stepTrack + 1) + L".";
            } else if (command == 7) {
                soloLatch = !soloLatch;
                muteLatch = selectLatch = false;
                status =
                    soloLatch ? L"Solo actif — frappe un pad pour isoler sa piste." : L"Mode Solo relâché.";
            } else if (command == 8) {
                if (right || surface.shift)
                    showSurfacePadMute();
                else {
                    muteLatch = !muteLatch;
                    soloLatch = selectLatch = false;
                    status = muteLatch ? L"Mute actif — frappe un pad pour couper sa piste."
                                       : L"Mode Mute relâché.";
                }
            } else
                status = std::array<std::wstring, 9>{L"Fixed Velocity / 16 Vel",
                                                     L"Scene / Section",
                                                     L"Pattern / Clip",
                                                     L"Events",
                                                     L"Variation",
                                                     L"Duplicate / Double",
                                                     L"Select",
                                                     L"Solo",
                                                     L"Mute / Choke"}[command] +
                         L" — commande visible, portage KICK à venir.";
            return true;
        }
    return false;
}

bool clickMaschineSmallControl(int x, int y, bool right) {
    for (int column = 0; column < 2; ++column)
        for (int row = 0; row < 3; ++row)
            if (smallControlBox(column, row).contains(x, y)) {
                if (column == 0 && row == 0)
                    openVolume(surface.shift || right);
                else if (column == 1 && row == 0)
                    openNoteRepeat();
                else if (column == 0 && row == 1)
                    openPerformancePage(lab::DisplayModule::Swing);
                else if (column == 1 && row == 1)
                    captureRibbonScene(surface.shift || right ? 1 : 0);
                else if (column == 0 && row == 2)
                    showSurfaceTempo(surface.focusedDisplay);
                else if (column == 1 && row == 2)
                    dispatch({lab::SurfaceAction::TempoDelta, 0, right ? -1 : 1});
                else
                    status = L"Commande Maschine+ réservée au portage KICK suivant.";
                return true;
            }
    return false;
}

bool clickMaschinePerformanceButton(int x, int y, bool right) {
    for (int column = 0; column < 4; ++column)
        if (performanceButtonBox(column).contains(x, y)) {
            if (column == 0)
                showSurfaceProgram(surface.focusedDisplay, right || surface.shift);
            else if (column == 1)
                showSurfaceEnvelopes();
            else if (column == 2)
                showSurfaceInserts(surface.focusedDisplay);
            else if (column == 3) {
                padMode = 1;
                showSurfacePadPerform(surface.focusedDisplay);
            } else
                status = L"Contrôle performance visible ; routage KICK pas encore porté.";
            return true;
        }
    return false;
}

bool clickMaschineTransport(int x, int y, bool right) {
    for (int index = 0; index < 8; ++index)
        if (transportBox(index).contains(x, y)) {
            if (index == 4)
                dispatch({lab::SurfaceAction::PlayPause});
            else if (index == 0)
                restartPattern();
            else if (index == 2) {
                if (right || surface.shift)
                    showSurfaceMetronome();
                else
                    tapTempo();
            } else if (index == 1)
                dispatch({lab::SurfaceAction::Erase});
            else if (index == 3) {
                if (padMode == 3 && !right && !surface.shift)
                    toggleStepFollow();
                else
                    cycleRecordQuantize();
            } else if (index == 5) {
                if (right || surface.shift)
                    showSurfaceMetronome();
                else
                    toggleRecord();
            } else if (index == 6)
                dispatch({lab::SurfaceAction::Stop});
            else if (index == 7) {
                surface.shift = !surface.shift;
                status = surface.shift ? L"SHIFT actif." : L"SHIFT relâché.";
            } else
                status = L"Commande transport visible ; fonction KICK pas encore portée.";
            return true;
        }
    return false;
}

bool clickMaschinePad(int x, int y, bool right) {
    for (int p = 0; p < 16 && !sequencerView; ++p)
        if (padBox(p).contains(x, y)) {
            if (surface.displays[surface.focusedDisplay].module == lab::DisplayModule::EditOperations) {
                selectEditOperationPad(p);
                return true;
            }
            if (surface.displays[surface.focusedDisplay].module == lab::DisplayModule::ColorEditor) {
                applySurfaceColor(p);
                return true;
            }
            if (surface.displays[surface.focusedDisplay].module == lab::DisplayModule::ListEdit) {
                selectListEditTrack(p);
                return true;
            }
            if (surface.displays[surface.focusedDisplay].module == lab::DisplayModule::PadMute) {
                selectPad(p);
                toggleProgramPadMute(p);
                return true;
            }
            if (surface.displays[surface.focusedDisplay].module == lab::DisplayModule::PadMixer) {
                selectPad(p);
                if (right)
                    toggleProgramPadMute(p);
                return true;
            }
            if (surface.displays[surface.focusedDisplay].module == lab::DisplayModule::TrackMute) {
                selectTrack(p);
                if (surface.shift)
                    toggleTrackSolo(p);
                else
                    toggleTrackMute(p);
                return true;
            }
            if (soloLatch) {
                selectTrack(p);
                toggleTrackSolo(p);
                status = L"Solo piste " + number(p + 1) + L" basculé.";
                return true;
            }
            if (muteLatch) {
                selectTrack(p);
                toggleTrackMute(p);
                status = L"Mute piste " + number(p + 1) + L" basculé.";
                return true;
            }
            if (padMode == 3 && (selectLatch || surface.shift)) {
                stepTrack = p;
                selectPad(p);
                if (selectLatch)
                    selectLatch = false;
                status = L"Step — piste " + number(stepTrack + 1) + L" sélectionnée.";
                return true;
            }
            if (padMode == 3) {
                dispatch({lab::SurfaceAction::StepToggle, stepTrack, p});
                return true;
            }
            if (right && padMode == 0) {
                selectPad(p);
                sampleMenu();
                return true;
            }
            if (!right) {
                dispatch({lab::SurfaceAction::PadPress, p}, &mouseMelody);
                // The scripted Win32 press supplies its own release. It does not
                // own the CI desktop's physical mouse capture.
                if (mouseMelody && !smoke)
                    SetCapture(window);
            } else {
                LiveKeys tap;
                dispatch({lab::SurfaceAction::PadPress, p}, &tap);
                endLiveMelody(tap);
            }
            return true;
        }
    return false;
}

bool clickMaschineBrandMacro(int x, int y, bool right) {
    for (int macro = 0; macro < 8; ++macro)
        if (brandMacroBox(macro).contains(x, y)) {
            selectedMacro = macro;
            if (right) {
                if (surface.shift)
                    startMacroLearn(macro);
                else {
                    if (lpdPage < 4 || lpdPage > 5)
                        openLpdPage(4);
                    chooseQLinkTarget(macro, true);
                }
            } else {
                macroDrag = macro;
                macroDragY = y;
                SetCapture(window);
            }
            return true;
        }
    return false;
}

bool clickMaschineBrandPush(int x, int y, bool right) {
    for (int buttonIndex = 0; buttonIndex < 8; ++buttonIndex)
        if (brandPushBox(buttonIndex).contains(x, y)) {
            if (right && surface.shift)
                chooseLpdPageLearn(buttonIndex);
            else if (right)
                startLpdNoteLearn(buttonIndex);
            else if (surface.shift)
                openLpdPage(buttonIndex);
            else
                selectGroupBlock(buttonIndex);
            return true;
        }
    return false;
}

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

void paintVolumeDisplay(HDC dc, const lab::Snapshot& snapshot, Box& box) {
    text(dc, {box.x + 14, box.y + 13, box.w - 28, 28}, L"VOLUME MASTER", 14, accent, FW_SEMIBOLD);
    text(dc, {box.x + 14, box.y + 72, box.w - 28, 56},
         number(int(std::lround(100. * snapshot.volume))) + L" %", 32, ink, FW_SEMIBOLD,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    text(dc, {box.x + 14, box.y + 220, box.w - 28, 28}, L"P1 OU ENCODEUR · 1 % PAR PAS", 10, muted,
         FW_SEMIBOLD, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    return;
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

void paintQLinksDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box, bool& focused) {
    const auto& program = snapshot.programs[snapshot.program];
    const auto mode = program.customQLinks ? L"CUSTOM" : L"ÉCRAN";
    const auto header = L"Q-LINKS  ·  " + std::wstring(mode) + L"  ·  BANQUE " + number(qLinkBank + 1);
    text(dc, {box.x + 14, box.y + 9, box.w - 28, 24}, header, 12, focused ? accent : muted, FW_SEMIBOLD);
    for (int row = 0; row < 4; ++row) {
        const int logical = display * 4 + row, index = qLinkBank * 8 + logical;
        const auto area = surfaceMixerTrackBox(display, row);
        const auto& target = program.qLinks[index];
        const bool chosen = logical == selectedQLink;
        const double value = lab::customQLinkValue(snapshot, index);
        round(dc, area, chosen ? RGB(31, 62, 59) : panel, chosen ? accent : line);
        text(dc, {area.x + 10, area.y, area.w - 125, area.h},
             L"Q" + number(index + 1) + L" · " + qLinkName(target), 11, ink, FW_SEMIBOLD,
             DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        const auto amount = value >= 0 ? number(int(std::lround(value * 100))) + L" %"
                            : target.parameter == lab::QLinkParameter::None ? L"—"
                                                                            : L"INDISPONIBLE";
        text(dc, {area.x + area.w - 112, area.y, 100, area.h}, amount, 9, value >= 0 ? accent : muted,
             FW_SEMIBOLD, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }
    return;
}

void paintPerformancePageDisplay(HDC dc, const lab::Snapshot& snapshot, Box& box,
                                 const lab::DisplayBinding& binding) {
    std::wstring title, first, second, third;
    if (binding.module == lab::DisplayModule::NoteRepeat) {
        title = L"NOTE REPEAT / ARP";
        first = snapshot.noteRepeat ? (snapshot.arpeggiator ? L"ARP ACTIF" : L"REPEAT ACTIF") : L"DÉSACTIVÉ";
        second = L"DIVISION 1/" + number(snapshot.repeatDivision);
        third = L"Choisis une division, puis maintiens un pad ou une touche.";
    } else if (binding.module == lab::DisplayModule::FixedVelocity) {
        title = L"FIXED VELOCITY";
        first = fixedVelocity ? L"VÉLOCITÉ FIXE · " + number(fixedVelocity) : L"VÉLOCITÉ MIDI ACTIVE";
        second = L"P1 règle la valeur de 1 à 127. 0 rétablit la vélocité du jeu.";
        third = L"Les événements déjà enregistrés restent à leur valeur.";
    } else if (binding.module == lab::DisplayModule::Sampler) {
        title = L"SAMPLER · ENTRÉE AUDIO";
        first = waveInput.recording()    ? L"ENREGISTREMENT"
                : waveInput.frames() > 0 ? L"PRISE DISPONIBLE"
                                         : L"PRÊT";
        first += L" · " + number(waveInput.frames() / lab::Rate) + L" s";
        second = inputDeviceName();
        third =
            L"REC / STOP capture jusqu’à 60 secondes. SAUVER WAV et CHARGER PAD écrivent dans samples / Enregistrements.";
    } else if (binding.module == lab::DisplayModule::LoopPoints) {
        const auto& sequence = snapshot.sequences[snapshot.sequence];
        title = L"BOUCLE · PATTERN " + number(snapshot.sequence + 1);
        first = sequence.loopEnd ? L"MESURES " + number(sequence.firstPlaybackBar() + 1) + L"–" +
                                       number(sequence.endPlaybackBar())
                                 : L"PATTERN ENTIER";
        second = L"P1 · DÉBUT    P2 · FIN    P3 · MESURE " + number(snapshot.viewBar + 1);
        third = L"Début et fin limitent la lecture du pattern et son export WAV.";
    } else if (binding.module == lab::DisplayModule::Metronome) {
        const auto& met = snapshot.metronome;
        title = L"MÉTRONOME";
        first = snapshot.countInBeats ? L"DÉCOMPTE · " + number(snapshot.countInBeats)
                                      : std::array<const wchar_t*, 4>{L"COUPÉ", L"LECTURE", L"ENREGISTREMENT",
                                                                      L"LECTURE + REC"}[int(met.mode)];
        second =
            L"P1 · MODE    P2 · " + (met.division ? L"1/" + number(met.division) : L"TEMPS DE LA MESURE");
        third = L"P3 · NIVEAU " + decimal(met.level * 100, 0) + L" %     P4 · DÉCOMPTE " +
                number(met.countInBars) + L" mesure(s)";
    } else if (binding.module == lab::DisplayModule::Looper) {
        const auto capture = engine.loopCaptureInfo();
        title = L"LOOPER · SORTIE KICK";
        const std::array<const wchar_t*, 4> states = {L"PRÊT", L"ATTENTE DU DÉBUT DE MESURE",
                                                      L"ENREGISTREMENT", L"PRISE DISPONIBLE"};
        first = states[int(capture.state)];
        if (capture.total)
            first += L" · " + number(100 * capture.frames / capture.total) + L" %";
        second = L"P1 · " + number(looperBars) + L" mesure(s)     REVERSE " +
                 std::wstring(looperReverse ? L"ON" : L"OFF");
        third =
            (capture.canUndo || capture.canRedo)
                ? L"SHIFT affiche UNDO et REDO pour revenir aux prises précédentes."
                : L"REC prend le mix. OVERDUB ajoute une prise. SAUVER écrit le WAV dans les enregistrements.";
    } else if (binding.module == lab::DisplayModule::Swing) {
        title = L"SWING · PATTERN " + number(snapshot.sequence + 1);
        first = number(snapshot.sequences[snapshot.sequence].swing) + L" %";
        second = L"P1 · 50 % droit, jusqu’à 75 %";
        third = L"Décale une double croche sur deux et conserve la longueur de la boucle.";
    } else {
        title = L"VARIATION RYTHMIQUE";
        first =
            L"Source " + number(variationSource + 1) + L" → Destination " + number(variationDestination + 1);
        second = L"P2 · PISTE " + number(stepTrack + 1) + L"    P3 · " + number(variationFills) +
                 L" AJOUT(S) PAR MESURE";
        third = L"P1 choisit la destination. GÉNÉRER ajoute des coups légers sur des contretemps libres.";
    }
    text(dc, {box.x + 14, box.y + 9, 520, 24}, title, 12, accent, FW_SEMIBOLD);
    text(dc, {box.x + 14, box.y + 66, 520, 40}, first, 18, ink, FW_BOLD);
    text(dc, {box.x + 14, box.y + 117, 520, 37}, second, 11, ink);
    text(dc, {box.x + 14, box.y + 173, 520, 53}, third, 10, muted, FW_NORMAL, DT_LEFT | DT_WORDBREAK);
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

void paintProgramsDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box, bool& focused) {
    text(dc, {box.x + 14, box.y + 9, 310, 24},
         L"ÉCRAN " + std::wstring(display ? L"B" : L"A") + L"  ·  PROGRAM MANAGER", 12,
         focused ? accent : muted, FW_SEMIBOLD);
    text(dc, {box.x + 316, box.y + 9, 124, 24}, L"PATTERN " + number(snapshot.sequence + 1), 9, muted,
         FW_NORMAL, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    fill(dc, {box.x + 14, box.y + 39, box.w - 28, 1}, RGB(34, 48, 57));
    const int assigned = snapshot.sequences[snapshot.sequence].program;
    for (int local = 0; local < 8; ++local) {
        const int index = display * 8 + local;
        const auto& info = snapshot.programs[index];
        const auto b = surfaceDisplayItemBox(display, local);
        const bool selectedProgram = index == programSelected, linked = index == assigned;
        if (selectedProgram)
            round(dc, b, accent, accent);
        else
            fill(dc, b, local % 2 ? RGB(18, 31, 35) : RGB(17, 28, 33));
        text(dc, {b.x + 9, b.y + 3, b.w - 18, 18},
             number(index + 1) + L"  " + (info.used ? wide(info.name) : L"— SLOT VIDE —"), 9,
             selectedProgram ? bg : (info.used ? ink : muted), selectedProgram ? FW_SEMIBOLD : FW_NORMAL);
        constexpr std::array<const wchar_t*, 5> types{L"DRUM PROGRAM", L"KEYGROUP", L"CLIP", L"MIDI",
                                                      L"AUDIO"};
        const std::wstring description = info.used ? types[int(info.type)] : L"SLOT DISPONIBLE";
        text(dc, {b.x + 9, b.y + 23, b.w - 18, 16}, description + (linked ? L" · ASSIGNÉ" : L""), 8,
             selectedProgram ? bg : (linked ? accent : muted), linked ? FW_SEMIBOLD : FW_NORMAL);
    }
    text(dc, {box.x + 14, box.y + 270, box.w - 28, 16}, L"ENCODEUR : CHOISIR · ENTER/CLIC DROIT : ASSIGNER",
         8, muted, FW_SEMIBOLD, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    return;
}

void paintTrackMuteDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box, bool& focused) {
    text(dc, {box.x + 14, box.y + 9, 300, 24},
         L"ÉCRAN " + std::wstring(display ? L"B" : L"A") + L"  ·  TRACK MUTES", 12, focused ? accent : muted,
         FW_SEMIBOLD);
    text(dc, {box.x + 316, box.y + 9, 124, 24},
         L"PISTES " + number(display * 8 + 1) + L"–" + number(display * 8 + 8), 9, muted, FW_NORMAL,
         DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    fill(dc, {box.x + 14, box.y + 39, box.w - 28, 1}, RGB(34, 48, 57));
    for (int local = 0; local < 8; ++local) {
        const int track = display * 8 + local;
        const auto& data = snapshot.sequences[snapshot.sequence].tracks[track];
        const auto b = surfaceTrackMuteBox(display, local);
        const bool selectedTrack = track == stepTrack;
        round(dc, b, data.mute ? RGB(81, 31, 39) : (selectedTrack ? RGB(31, 62, 59) : RGB(18, 31, 35)),
              data.solo ? RGB(241, 184, 88) : (selectedTrack ? accent : RGB(34, 48, 57)));
        text(dc, {b.x + 9, b.y + 4, b.w - 18, 18}, number(track + 1) + L"  " + wide(snapshot.names[track]),
             10, data.mute ? RGB(255, 154, 135) : ink, FW_SEMIBOLD);
        const std::wstring state =
            (data.mute ? std::wstring(L"MUTE  ") : std::wstring(L"ACTIF  ")) + (data.solo ? L"SOLO" : L"");
        text(dc, {b.x + 9, b.y + 23, b.w - 18, 17}, state, 8, data.solo ? RGB(241, 184, 88) : muted,
             FW_SEMIBOLD);
    }
    text(dc, {box.x + 14, box.y + 272, box.w - 28, 14}, L"CLIC / ENTER : MUTE  ·  SHIFT + PAD : SOLO", 8,
         muted, FW_SEMIBOLD, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    return;
}

void paintRoutingDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box, bool& focused) {
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    const auto& route = sequence.tracks[snapshot.selectedTrack];
    const auto& send = snapshot.returns[routingBus];
    const int parameter = currentRoutingParameter(snapshot);
    const auto pct = [&](double value) {
        return decimal(value * 100, 0) + L" %";
    };
    const auto title = display == 0 ? L"PISTE " + number(snapshot.selectedTrack + 1) + L" · ENVOIS"
                                    : L"RETOUR " + number(routingBus + 1);
    const auto subtitle =
        display == 0 ? (route.programOverride < 0 ? L"Program du pattern"
                                                  : wide(snapshot.programs[route.programOverride].name) +
                                                        L" · pad " + number(route.sourcePad + 1))
                     : (send.inserts[routingSlot].effect == lab::InsertEffect::None
                            ? L"Aucun effet"
                            : wide(lab::insertEffectName(send.inserts[routingSlot].effect)));
    text(dc, {box.x + 14, box.y + 9, 190, 24}, title, 12, focused ? accent : muted, FW_SEMIBOLD);
    text(dc, {box.x + 211, box.y + 9, box.w - 225, 24}, subtitle, 10, ink, FW_SEMIBOLD,
         DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    if (display == 1)
        for (int slot = 0; slot < lab::InsertSlots; ++slot) {
            const auto& insert = send.inserts[slot];
            button(dc, returnInsertBox(slot), insertSlotName(slot, insert), routingSlot == slot);
        }
    for (int knob = 0; knob < 4; ++knob) {
        auto row = surfaceMixerTrackBox(display, knob);
        if (display == 1) {
            row.y = box.y + 77 + knob * 48;
            row.h = 40;
        }
        const auto name = display == 0 ? L"Vers retour " + number(knob + 1)
                                       : std::array<std::wstring, 4>{L"Bus", L"Niveau retour",
                                                                     L"Paramètre FX", L"Valeur FX"}[knob];
        const auto value =
            display == 0 ? pct(route.sends[knob])
                         : std::array<std::wstring, 4>{
                               number(routingBus + 1), pct(send.level),
                               wide(lab::insertParameterName(send.inserts[routingSlot].effect, parameter)),
                               send.inserts[routingSlot].effect == lab::InsertEffect::None
                                   ? L"—"
                                   : pct(send.inserts[routingSlot].parameters[parameter])}[knob];
        fill(dc, row, knob % 2 ? RGB(18, 31, 35) : RGB(17, 28, 33));
        text(dc, {row.x + 8, row.y, row.w / 2, row.h}, name, 10, ink);
        text(dc, {row.x + row.w / 2, row.y, row.w / 2 - 8, row.h}, value, 11, accent, FW_SEMIBOLD,
             DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    if (display == 0) {
        const auto label =
            sequence.editMelodyTrack == snapshot.selectedTrack
                ? L"NOTES PISTE " + number(snapshot.selectedTrack + 1) + L" · ACTIF"
                : L"JOUER / ÉDITER LES NOTES DE LA PISTE " + number(snapshot.selectedTrack + 1);
        button(dc, routingNotesBox(), label, sequence.editMelodyTrack == snapshot.selectedTrack);
    }
    return;
}

void paintMixerDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box, bool& focused) {
    constexpr DWORD centered = DT_CENTER | DT_VCENTER | DT_SINGLELINE;
    const COLORREF amber = RGB(238, 179, 93), red = RGB(255, 97, 96);
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    text(dc, {box.x + 14, box.y + 9, 208, 24}, L"TRACK MIXER", 12, focused ? accent : muted, FW_SEMIBOLD);
    if (automationWrite)
        text(dc, {box.x + box.w - 100, box.y + 9, 86, 24}, L"AUTO REC", 10, red, FW_SEMIBOLD, centered);
    fill(dc, {box.x + 14, box.y + 39, box.w - 28, 1}, RGB(40, 54, 67));
    for (int channel = 0; channel < 4; ++channel) {
        const int index = mixerTrackFor(display, channel);
        const auto& track = sequence.tracks[index];
        const auto column = trackMixerChannelBox(display, channel);
        const int center = column.x + column.w / 2;
        const bool chosen = index == stepTrack;
        if (channel > 0)
            fill(dc, {column.x - 2, column.y + 7, 1, column.h - 4}, RGB(35, 48, 59));
        if (chosen)
            fill(dc, {center - 16, column.y + 1, 32, 2}, accent);
        text(dc, {column.x, column.y + 6, column.w, 23}, number(index + 1), 14, chosen ? accent : ink,
             FW_SEMIBOLD, centered);

        const double level = std::clamp(double(snapshot.trackMeters[index]), 0., 1.);
        const double peak = snapshot.trackPeaks[index];
        const Box meter{center - 5, column.y + 37, 10, 135};
        const int bottom = meter.y + meter.h;
        const auto height = [&](double value) {
            return int(std::lround(meter.h * std::clamp(value, 0., 1.)));
        };
        fill(dc, meter, RGB(16, 26, 34));
        for (double tick : {.25, .5, .75, 1.})
            fill(dc, {meter.x + meter.w + 3, bottom - height(tick), tick == 1. ? 7 : 4, 1}, RGB(72, 91, 104));
        const int lit = height(level);
        if (lit > 0)
            fill(dc, {meter.x, bottom - lit, meter.w, lit}, accent);
        if (lit > height(.8))
            fill(dc, {meter.x, bottom - lit, meter.w, lit - height(.8)}, amber);
        if (peak > 0.)
            fill(dc, {meter.x - 2, bottom - std::max(1, height(peak)), meter.w + 4, 2},
                 peak > 1.00001 ? red : ink);

        const auto value = mixerParameter == 0 ? number(int(std::lround(track.level * 100))) + L" %"
                           : std::abs(track.pan) < .01
                               ? L"C"
                               : std::wstring(track.pan < 0 ? L"L " : L"R ") +
                                     number(int(std::lround(std::abs(track.pan) * 100)));
        text(dc, {column.x, column.y + 179, column.w, 27}, value, 16, chosen ? accent : ink, FW_SEMIBOLD,
             centered);
        const auto flags = track.mute ? L"MUTE" : track.solo ? L"SOLO" : track.armed ? L"REC" : L"";
        if (*flags)
            text(dc, {column.x, column.y + 207, column.w, 16}, flags, 9,
                 track.mute || track.armed ? red : amber, FW_SEMIBOLD, centered);
    }
    return;
}

void paintPadMixerDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box, bool& focused) {
    text(dc, {box.x + 14, box.y + 9, 290, 24},
         L"ÉCRAN " + std::wstring(display ? L"B" : L"A") + L"  ·  PAD MIXER", 12, focused ? accent : muted,
         FW_SEMIBOLD);
    text(dc, {box.x + 310, box.y + 9, 130, 24},
         L"PADS " + number(padMixerBank * 8 + 1) + L"–" + number(padMixerBank * 8 + 8), 9, muted, FW_NORMAL,
         DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    fill(dc, {box.x + 14, box.y + 39, box.w - 28, 1}, RGB(34, 48, 57));
    for (int row = 0; row < 4; ++row) {
        const int pad = padMixerPadFor(display, row);
        const auto& edit = snapshot.edits[pad];
        auto b = surfaceMixerTrackBox(display, row);
        const bool selectedPad = pad == selected;
        fill(dc, b,
             edit.mute ? RGB(81, 31, 39)
                       : (selectedPad ? RGB(31, 62, 59) : (row % 2 ? RGB(18, 31, 35) : RGB(17, 28, 33))));
        text(dc, {b.x + 10, b.y, b.w - 210, b.h}, padName(pad) + L"  " + wide(snapshot.names[pad]), 10,
             selectedPad ? accent : (edit.mute ? RGB(255, 154, 135) : ink), FW_SEMIBOLD,
             DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        text(dc, {b.x + b.w - 202, b.y, 90, b.h}, edit.mute ? L"MUTE" : L"ACTIF", 8,
             edit.mute ? RGB(255, 133, 103) : muted, FW_SEMIBOLD, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        const std::wstring value = padMixerParameter == 0
                                       ? number(int(std::round(edit.gain * 100))) + L" %"
                                       : (std::abs(edit.pan) < .01 ? L"C"
                                          : edit.pan < 0 ? L"L " + number(int(std::round(-edit.pan * 100)))
                                                         : L"R " + number(int(std::round(edit.pan * 100))));
        text(dc, {b.x + b.w - 102, b.y, 92, b.h}, value, 10, accent, FW_SEMIBOLD,
             DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }
    text(dc, {box.x + 14, box.y + 268, box.w - 28, 16},
         padMixerParameter == 0 ? L"KNOBS : LEVEL · bas : PAN · clic droit : MUTE"
                                : L"KNOBS : PAN · haut : LEVEL · gauche/droite : banques",
         9, muted, FW_SEMIBOLD, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    return;
}

void paintPadMuteDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box, bool& focused) {
    text(dc, {box.x + 14, box.y + 9, 300, 24},
         L"ÉCRAN " + std::wstring(display ? L"B" : L"A") + L"  ·  PAD MUTES", 12, focused ? accent : muted,
         FW_SEMIBOLD);
    text(dc, {box.x + 316, box.y + 9, 124, 24}, L"PROGRAM " + number(snapshot.program + 1), 9, muted,
         FW_NORMAL, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    fill(dc, {box.x + 14, box.y + 39, box.w - 28, 1}, RGB(34, 48, 57));
    for (int local = 0; local < 8; ++local) {
        const int pad = display * 8 + local;
        const auto& edit = snapshot.edits[pad];
        const auto b = surfaceTrackMuteBox(display, local);
        const bool selectedPad = pad == selected;
        round(dc, b, edit.mute ? RGB(81, 31, 39) : (selectedPad ? RGB(31, 62, 59) : RGB(18, 31, 35)),
              selectedPad ? accent : RGB(34, 48, 57));
        text(dc, {b.x + 9, b.y + 4, b.w - 18, 18}, padName(pad) + L"  " + wide(snapshot.names[pad]), 10,
             edit.mute ? RGB(255, 154, 135) : ink, FW_SEMIBOLD,
             DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        const std::wstring group =
            edit.chokeGroup < 0 ? L"AUCUN GROUPE" : L"CHOKE " + number(edit.chokeGroup + 1);
        text(dc, {b.x + 9, b.y + 23, b.w - 18, 17}, (edit.mute ? L"MUTE · " : L"ACTIF · ") + group, 8,
             edit.mute ? RGB(255, 133, 103) : muted, FW_SEMIBOLD);
    }
    text(dc, {box.x + 14, box.y + 272, box.w - 28, 14}, L"CLIC / PAD / ENTER : MUTE PROGRAM", 8, muted,
         FW_SEMIBOLD, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    return;
}

void paintBrowserDisplay(HDC dc, int display, Box& box, bool& focused, const lab::DisplayBinding& binding) {
    const auto& browser = browsers[display];
    text(dc, {box.x + 14, box.y + 9, 290, 24},
         L"ÉCRAN " + std::wstring(display ? L"B" : L"A") + L"  ·  BROWSER  ·  PAD " + padName(binding.pad),
         12, focused ? accent : muted, FW_SEMIBOLD);
    button(dc, surfaceBrowserSourceBox(display), std::wstring(L"DOSSIER · ") + libraryNames[libraryPage]);
    fill(dc, {box.x + 14, box.y + 39, box.w - 28, 1}, RGB(34, 48, 57));
    button(dc, surfaceBrowserPreviousBox(display), L"<");
    button(dc, surfaceBrowserCategoryBox(display), surfaceBrowserPath(browser), true);
    button(dc, surfaceBrowserNextBox(display), L">");
    for (int row = 0; row < 5; ++row) {
        auto b = surfaceBrowserFileBox(display, row);
        const int index = browser.scroll + row;
        const bool selectedFile = index == browser.selected && index < int(browser.entries.size());
        if (selectedFile)
            round(dc, b, accent, accent);
        else
            fill(dc, b, row % 2 ? RGB(18, 31, 35) : RGB(17, 28, 33));
        const bool directory = index < int(browser.entries.size()) && browser.entries[index].directory;
        const std::wstring name = index < int(browser.entries.size())
                                      ? (directory && browser.entries[index].path == browser.directory
                                             ? L"WAV de ce dossier"
                                             : (directory ? L"[DOSSIER]  " : L"") +
                                                   browser.entries[index].path.filename().wstring())
                                      : (row == 0 && browser.entries.empty() ? L"Dossier vide" : L"");
        text(dc, {b.x + 10, b.y, b.w - 20, b.h}, name, 10,
             selectedFile ? bg : (browser.entries.empty() ? muted : ink),
             selectedFile ? FW_SEMIBOLD : FW_NORMAL);
    }
    if (!browser.previewError.empty())
        text(dc, {box.x + 14, box.y + 240, box.w - 28, 12}, browser.previewError, 9, RGB(255, 133, 103));
    const bool directory = browser.selected >= 0 && browser.selected < int(browser.entries.size()) &&
                           browser.entries[browser.selected].directory;
    button(dc, surfaceBrowserModeBox(display), surfaceBrowserModeName(browser.auditionMode),
           browser.auditionMode > 0);
    button(dc, surfaceBrowserAuditionBox(display), L"Écouter", browser.auditionMode > 0 && !directory);
    button(dc, surfaceBrowserLoadBox(display), directory ? L"Ouvrir" : L"Charger", !browser.entries.empty());
    button(dc, surfaceBrowserManageBox(display), libraryImport.valid() ? L"Import en cours" : L"Gérer");
    return;
}

void paintChordsDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box, bool& focused) {
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    const auto& settings = sequence.chords;
    const bool free = freeChordBank(sequence);
    const bool minor = free ? sequence.mode == lab::PerformanceMode::Minor : settings.minor;
    static const std::array<const wchar_t*, 3> banks = {L"Triades libres", L"Degrés de la gamme",
                                                        L"Progressions"};
    text(dc, {box.x + 14, box.y + 9, 360, 24}, L"PAD PERFORM  ·  CHORDS", 12, focused ? accent : muted,
         FW_SEMIBOLD);
    fill(dc, {box.x + 14, box.y + 39, box.w - 28, 1}, line);
    const std::array<const wchar_t*, 4> labels = {L"Banque", L"Tonique", L"Gamme", L"Voix"};
    const std::array<std::wstring, 4> values = {
        banks[int(settings.bank)], noteName(free ? sequence.rootNote : settings.tonic),
        minor ? L"Mineure naturelle" : L"Majeure", !free && settings.sevenths ? L"Septième" : L"Triade"};
    for (int knob = 0; knob < 4; ++knob) {
        const int y = box.y + 48 + knob * 50;
        fill(dc, {box.x + 14, y, box.w - 28, 42}, knob % 2 ? RGB(18, 31, 35) : RGB(17, 28, 33));
        text(dc, {box.x + 24, y, 42, 42}, L"P" + number(display * 4 + knob + 1), 10, accent, FW_SEMIBOLD);
        text(dc, {box.x + 68, y, 175, 42}, labels[knob], 10, muted);
        text(dc, {box.x + 252, y, 262, 42}, values[knob], 11, ink, FW_SEMIBOLD,
             DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }
    if (settings.bank == lab::ChordBank::Progressions) {
        text(dc, {box.x + 14, box.y + 247, box.w - 28, 17}, L"PADS 1–4  I–V–VI–IV      5–8  VI–IV–I–V", 9,
             muted);
        text(dc, {box.x + 14, box.y + 265, box.w - 28, 17}, L"PADS 9–12  II–V–I–VI      13–16  I–VI–II–V", 9,
             muted);
    }
    return;
}

void paintPadPerformDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box, bool& focused) {
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    text(dc, {box.x + 14, box.y + 9, 360, 24},
         L"ÉCRAN " + std::wstring(display ? L"B" : L"A") + L"  ·  PAD NOTES / KEYGROUP", 12,
         focused ? accent : muted, FW_SEMIBOLD);
    fill(dc, {box.x + 14, box.y + 39, box.w - 28, 1}, RGB(34, 48, 57));
    const std::array<std::wstring, 4> labels = {
        L"Type", sequence.editMelodyTrack >= 0 ? L"Piste notes" : L"Sample source", L"Note racine",
        L"Mesure affichée"};
    const std::array<std::wstring, 4> values = {
        performanceModeName(sequence.mode),
        sequence.editMelodyTrack >= 0
            ? number(sequence.editMelodyTrack + 1)
            : L"Pad " + padName(sequence.sourcePad) + L" · " + wide(snapshot.names[sequence.sourcePad]),
        noteName(sequence.rootNote), number(snapshot.viewBar + 1) + L" / " + number(sequence.bars)};
    for (int knob = 0; knob < 4; ++knob) {
        const int y = box.y + 48 + knob * 55;
        fill(dc, {box.x + 14, y, box.w - 28, 46}, knob % 2 ? RGB(18, 31, 35) : RGB(17, 28, 33));
        text(dc, {box.x + 24, y, 42, 46}, L"P" + number(display * 4 + knob + 1), 10, accent, FW_SEMIBOLD);
        text(dc, {box.x + 68, y, 144, 46}, labels[knob], 10, muted);
        text(dc, {box.x + 210, y, 216, 46}, values[knob], 11, ink, FW_SEMIBOLD,
             DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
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

void paintAudioTimelineDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box, bool& focused,
                               const lab::DisplayBinding& binding) {
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    const auto& regions = sequence.audioRegions;
    const int count = int(regions.size());
    const int index = std::clamp(audioRegionSelected, 0, std::max(0, count - 1));
    const int first = std::clamp(index - 1, 0, std::max(0, count - 4));
    text(dc, {box.x + 14, box.y + 9, box.w - 28, 24},
         L"ÉCRAN " + std::wstring(display ? L"B" : L"A") + L"  ·  RÉGIONS AUDIO", 12,
         focused ? accent : muted, FW_SEMIBOLD);
    for (int row = 0; row < 4 && first + row < count; ++row) {
        const auto& region = regions[first + row];
        const auto area = audioRegionBox(display, row);
        const bool active = first + row == index;
        const auto title = number(first + row + 1) + L" · " + wide(snapshot.names[region.pad]);
        const auto details =
            L"Pad " + padName(region.pad) + L"  ·  M" + number(region.step / lab::Steps + 1) + L" / pas " +
            number(region.step % lab::Steps + 1) + L"  ·  " + number(region.length) + L" pas";
        round(dc, area, active ? accent : panel, line);
        text(dc, {area.x + 10, area.y, area.w - 20, 21}, title, 12, active ? bg : ink, FW_SEMIBOLD);
        text(dc, {area.x + 10, area.y + 21, area.w - 20, 19}, details, 10, active ? bg : muted);
    }
    if (count == 0) {
        text(dc, {box.x + 24, box.y + 85, box.w - 48, 100},
             L"Charge un WAV sur un pad. Choisis ensuite AJOUTER.", 14, muted, FW_SEMIBOLD,
             DT_CENTER | DT_VCENTER | DT_WORDBREAK);
    } else {
        const auto& region = regions[index];
        const auto parameter = binding.page == 0
                                   ? L"P4 NIVEAU " + number(int(std::lround(region.level * 100))) + L" %"
                                   : L"P4 DÉBUT WAV " + number(int(std::lround(region.offset * 100))) + L" %";
        text(dc, {box.x + 14, box.y + 247, box.w - 28, 30},
             L"P1 RÉGION  ·  P2 POSITION  ·  P3 DURÉE  ·  " + parameter, 10, muted, FW_SEMIBOLD,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    return;
}

void paintMidiProgramDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box, bool& focused) {
    const auto& program = snapshot.programs[snapshot.program];
    text(dc, {box.x + 14, box.y + 9, box.w - 28, 24},
         L"ÉCRAN " + std::wstring(display ? L"B" : L"A") + L"  ·  PROGRAM MIDI", 12, focused ? accent : muted,
         FW_SEMIBOLD);
    text(dc, {box.x + 35, box.y + 60, box.w - 70, 42}, L"P1 · Canal MIDI  " + number(program.midiChannel), 19,
         ink, FW_SEMIBOLD);
    text(dc, {box.x + 35, box.y + 112, box.w - 70, 42},
         L"P2 · Note du pad 1  " + noteName(program.midiFirstNote) + L" · " + number(program.midiFirstNote),
         19, ink, FW_SEMIBOLD);
    button(dc, {box.x + 36, box.y + 207, box.w - 72, 47},
           midiOutput ? preferredMidiOutput : L"Choisir la sortie MIDI…", bool(midiOutput));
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

void paintMidiControlDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box, bool& focused,
                             const lab::DisplayBinding& binding) {
    const bool lpd = binding.module == lab::DisplayModule::LpdMidiControl;
    text(dc, {box.x + 14, box.y + 9, 144, 24}, L"MIDI CONTROL", 12, focused ? accent : muted, FW_SEMIBOLD);
    button(dc, surfaceMidiControllerBox(display, 0), L"Maschine+", !lpd);
    button(dc, surfaceMidiControllerBox(display, 1), L"LPD8", lpd);
    text(dc, {box.x + 429, box.y + 9, 109, 24},
         L"PAGE " + number(binding.page + 1) + L" / " + number(midiControlPages(lpd)), 9, muted, FW_NORMAL,
         DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    fill(dc, {box.x + 14, box.y + 39, box.w - 28, 1}, RGB(34, 48, 57));
    const auto lpdPort = lpd ? activeLpdPortName() : std::wstring{};
    button(dc, surfaceMidiDeviceBox(display),
           lpd ? (lpdPort.empty() ? L"Choisir le LPD8" : lpdPort) : midiInputName(),
           lpd ? !lpdPort.empty() : anyMidiInput());
    button(dc, surfaceMidiPreviousBox(display), L"<");
    button(dc, surfaceMidiNextBox(display), L">");
    text(dc, {box.x + 14, box.y + 90, box.w - 28, 22}, midiLastMessage(lpd), 9,
         (lpd ? lpdMessageCount : midiMessageCount) ? accent : muted, FW_NORMAL,
         DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    if (lpd) {
        paintLpdMidiBindings(dc, display, binding.page, snapshot);
        return;
    }
    const bool anyLearn = midiLearnTarget >= 0 || midiLearnPad >= 0 || midiLearnCommand >= 0;
    std::wstring learnText =
        midiLearnTarget >= 0 ? L"EN ATTENTE : bouge le contrôle K" + number(midiLearnTarget + 1)
        : midiLearnPad >= 0  ? L"EN ATTENTE : frappe le PAD " +
                                  std::wstring(1, wchar_t(L'A' + midiLearnPad / lab::SurfacePads)) +
                                  number(midiLearnPad % lab::SurfacePads + 1)
        : midiLearnCommand >= 0
            ? L"EN ATTENTE : actionne " + midiCommandLabels[midiLearnCommand]
            : (midiProfileLoaded ? L"Profil Maschine+ chargé · clic : Learn · droit : option"
                                 : L"Profil Maschine+ vide · clic : Learn · droit : option");
    text(dc, {box.x + 14, box.y + 114, box.w - 28, 22}, learnText, 9, anyLearn ? RGB(241, 184, 88) : muted,
         FW_SEMIBOLD);
    for (int row = 0; row < 4; ++row) {
        auto b = surfaceMidiBindingBox(display, row);
        if (binding.page < 4) {
            const int target = binding.page * 4 + row;
            const auto& learned = midiQlinks[target];
            const bool learning = midiLearnTarget == target;
            if (learning)
                round(dc, b, RGB(64, 49, 25), RGB(241, 184, 88));
            else
                fill(dc, b, row % 2 ? RGB(18, 31, 35) : RGB(17, 28, 33));
            text(dc, {b.x + 10, b.y, 52, b.h}, L"P" + number(target % 8 + 1), 10,
                 learning ? RGB(241, 184, 88) : accent, FW_SEMIBOLD);
            text(dc, {b.x + 62, b.y, 190, b.h},
                 learned.cc < 0 ? L"Non assigné"
                                : L"CC " + number(learned.cc) + L" · canal " + number(learned.channel + 1),
                 10, learned.cc < 0 ? muted : ink);
            auto protocol = midiModeName(learned.mode);
            if (learned.mode == lab::MidiCcMode::Auto && learned.detectedMode != lab::MidiCcMode::Auto)
                protocol += L" · " + midiModeName(learned.detectedMode);
            text(dc, {b.x + 258, b.y, 148, b.h}, protocol, 9, muted, FW_SEMIBOLD,
                 DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            text(dc, {b.x + 418, b.y, 88, b.h}, L"PAGE " + number(target / 8 + 1), 9, muted, FW_NORMAL,
                 DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        } else if (binding.page < 8) {
            const int target = padGroup * lab::SurfacePads + (binding.page - 4) * 4 + row;
            const auto& learned = midiPads[target];
            const bool learning = midiLearnPad == target;
            if (learning)
                round(dc, b, RGB(64, 49, 25), RGB(241, 184, 88));
            else
                fill(dc, b, row % 2 ? RGB(18, 31, 35) : RGB(17, 28, 33));
            text(dc, {b.x + 10, b.y, 74, b.h},
                 L"PAD " + std::wstring(1, wchar_t(L'A' + padGroup)) + number(target % lab::SurfacePads + 1),
                 10, learning ? RGB(241, 184, 88) : accent, FW_SEMIBOLD);
            text(dc, {b.x + 86, b.y, 298, b.h},
                 learning ? L"EN ATTENTE — frappe le pad" : midiPadBindingText(learned), 10,
                 learning ? RGB(241, 184, 88) : (learned.note < 0 ? muted : ink));
        } else {
            const int target = (binding.page - 8) * 4 + row;
            if (target >= lab::MidiCommandCount)
                continue;
            const bool slide = target == int(lab::MidiCommandTarget::Slide);
            const auto& learned = slide ? ribbonMidi : midiCommands[target];
            const bool learning = slide ? ribbonLearn : midiLearnCommand == target;
            if (learning)
                round(dc, b, RGB(64, 49, 25), RGB(241, 184, 88));
            else
                fill(dc, b, row % 2 ? RGB(18, 31, 35) : RGB(17, 28, 33));
            text(dc, {b.x + 10, b.y, 104, b.h}, midiCommandLabels[target], 10,
                 learning ? RGB(241, 184, 88) : accent, FW_SEMIBOLD);
            text(dc, {b.x + 116, b.y, 174, b.h}, midiCommandBindingText(learned), 10,
                 learned.kind == lab::MidiMessageKind::None ? muted : ink);
            text(dc, {b.x + 296, b.y, 88, b.h},
                 target == int(lab::MidiCommandTarget::Turn)
                     ? midiModeName(learned.mode)
                     : (learned.kind == lab::MidiMessageKind::Note            ? L"NOTE"
                        : learned.kind == lab::MidiMessageKind::ControlChange ? L"CC"
                                                                              : L""),
                 9, muted, FW_SEMIBOLD, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        }
    }
    return;
}

void paintMacroMotionDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box) {
    const int index = motionIndex();
    const auto& motion = snapshot.macroMotion[index];
    const std::array<const wchar_t*, 5> waves{L"Off", L"Sinus", L"Triangle", L"Carré", L"Scie"};
    text(dc, {box.x + 14, box.y + 9, 510, 24},
         L"MACRO M" + number(index + 1) + L" · " + qLinkName(snapshot.performanceMacros[index]), 12, accent,
         FW_SEMIBOLD);
    if (display == 0) {
        const std::array<std::wstring, 4> values{L"P1 Forme   " + std::wstring(waves[int(motion.wave)]),
                                                 L"P2 Vitesse   " + decimal(motion.rate, 1) + L" Hz",
                                                 L"P3 Profondeur   " + decimal(motion.depth * 100., 0) +
                                                     L" %",
                                                 L"P4 Courbe   " + decimal(motion.curve, 2)};
        for (int row = 0; row < 4; ++row)
            text(dc, surfaceBrowserFileBox(0, row), values[row], 11, ink);
    } else {
        const auto points = snapshot.sequences[snapshot.sequence].macroAutomation[index].count();
        text(dc, surfaceBrowserFileBox(1, 0), L"Automation · " + number(points) + L" points", 11, ink);
        text(dc, surfaceBrowserFileBox(1, 1), automationWrite ? L"AUTO actif" : L"AUTO inactif", 11, ink);
    }
    return;
}

void paintSettingsDisplay(HDC dc, int display, Box& box, bool& focused) {
    text(dc, {box.x + 14, box.y + 9, 520, 24}, display == 0 ? L"SETTINGS" : L"RÉGLAGES", 12,
         focused ? accent : muted, FW_SEMIBOLD);
    const auto labels =
        display == 0 ? std::array<std::wstring, 4>{L"Audio", L"MIDI", L"Apparence", L"Bibliothèques externes"}
                     : sectionSettingsActions();
    for (int row = 0; row < 4; ++row)
        if (!labels[row].empty())
            button(dc, surfaceBrowserFileBox(display, row), labels[row],
                   row == (display == 0 ? settingsCategory : settingsChoice));
    return;
}

void paintInsertPadsDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box) {
    const int pad = fxFirstPad + display;
    text(dc, {box.x + 14, box.y + 9, 520, 24},
         L"FX · PAD " + padName(pad) + L" · " + wide(snapshot.names[pad]), 12, pad == fxPad ? accent : muted,
         FW_SEMIBOLD);
    for (int slot = 0; slot < lab::InsertSlots; ++slot) {
        const auto& effect = snapshot.edits[pad].inserts[slot];
        button(dc, surfaceBrowserFileBox(display, slot),
               std::wstring(1, wchar_t(L'A' + slot)) + L"  " + insertName(effect.effect),
               pad == fxPad && fxChoosingSlot && selectedInsert == slot);
    }
    text(dc, {box.x + 14, box.y + 255, 520, 24},
         fxChoosingSlot ? L"4D · tourner pour choisir un slot · appuyer pour le catalogue"
                        : L"4D · gauche / droite pour choisir le pad · bas pour les slots",
         10, muted);
    return;
}

void paintInsertCatalogDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box) {
    text(dc, {box.x + 14, box.y + 9, 520, 24},
         display == 0
             ? L"FX · PAD " + padName(fxPad) + L" · SLOT " + std::wstring(1, wchar_t(L'A' + selectedInsert))
             : L"CATALOGUE FX",
         12, accent, FW_SEMIBOLD);
    if (display == 0) {
        for (int slot = 0; slot < lab::InsertSlots; ++slot)
            button(dc, surfaceBrowserFileBox(0, slot),
                   std::wstring(1, wchar_t(L'A' + slot)) + L"  " +
                       insertName(snapshot.edits[fxPad].inserts[slot].effect),
                   slot == selectedInsert);
    } else {
        const int start = std::clamp(fxCatalogCursor - 2, 0, int(lab::InsertEffect::Count) - 5);
        for (int row = 0; row < 5; ++row) {
            const int item = start + row;
            const auto type = lab::InsertEffect(item);
            button(dc, surfaceBrowserFileBox(1, row), insertName(type), fxCatalogCursor == item);
        }
        text(dc, {box.x + 14, box.y + 254, 520, 24}, L"4D · tourner pour parcourir · appuyer pour charger",
             10, muted);
    }
    return;
}

void paintInsertsDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box, bool& focused,
                         const lab::DisplayBinding& binding) {
    const int pad = std::clamp(binding.pad, 0, lab::Pads - 1),
              slot = std::clamp(binding.slot, 0, lab::InsertSlots - 1);
    const auto& edit = snapshot.edits[pad];
    const auto& insert = edit.inserts[slot];
    const int count = lab::insertParameterCount(insert.effect);
    const int pages = std::max(1, (count + lab::SurfaceQLinks - 1) / lab::SurfaceQLinks);
    text(dc, {box.x + 14, box.y + 9, 300, 24},
         L"ÉCRAN " + std::wstring(display ? L"B" : L"A") + L"  ·  INSERTS  ·  PAD " + padName(pad), 12,
         focused ? accent : muted, FW_SEMIBOLD);
    text(dc, {box.x + 318, box.y + 9, 48, 24}, number(binding.page + 1) + L"/" + number(pages), 9, muted,
         FW_NORMAL, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    button(dc, surfacePagePreviousBox(display), L"<");
    button(dc, surfacePageNextBox(display), L">");
    fill(dc, {box.x + 14, box.y + 39, box.w - 28, 1}, RGB(34, 48, 57));
    for (int s = 0; s < lab::InsertSlots; ++s)
        button(dc, surfaceInsertSlotBox(display, s),
               number(s + 1) + L"  " + insertName(edit.inserts[s].effect), s == slot);
    button(dc, surfaceInsertEffectBox(display),
           insert.effect == lab::InsertEffect::None ? L"Choisir un effet"
                                                    : L"Effet : " + insertName(insert.effect));
    button(dc, surfaceInsertBypassBox(display), insert.bypass ? L"Slot bypass" : L"Slot actif",
           insert.effect != lab::InsertEffect::None && !insert.bypass);
    for (int knob = 0; knob < lab::SurfaceQLinks; ++knob) {
        const int parameter = binding.parameterForKnob(knob), y = box.y + 142 + knob * 34;
        const bool valid = parameter >= 0 && parameter < count;
        fill(dc, {box.x + 14, y, box.w - 28, 28}, knob % 2 ? RGB(18, 31, 35) : RGB(17, 28, 33));
        text(dc, {box.x + 24, y, 42, 28}, L"P" + number(display * lab::SurfaceQLinks + knob + 1), 10,
             valid ? accent : muted, FW_SEMIBOLD);
        text(dc, {box.x + 68, y, 220, 28},
             valid ? wide(lab::insertParameterName(insert.effect, parameter)) : L"—", 10,
             valid ? ink : muted);
        int points = 0;
        if (valid)
            for (const auto& lane : snapshot.sequences[snapshot.sequence].effectAutomation)
                if (lane.pad == pad && lane.slot == slot && lane.parameter == parameter)
                    points += lane.values.count();
        text(dc, {box.x + 300, y, 126, 28},
             valid ? insertValue(insert.effect, parameter, insert.parameters[parameter]) +
                         (points ? L" · A" + number(points) : L"")
                   : L"Non assigné",
             10, points ? RGB(255, 133, 103) : (valid ? accent : muted), FW_SEMIBOLD,
             DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }
    text(dc, {box.x + 14, box.y + 270, box.w - 28, 16},
         automationWrite ? L"AUTO WRITE FX · paramètres et macros enregistrés au step"
                         : L"HAUT/BAS : SLOT · GAUCHE/DROITE : PAGE · ENTER : EFFET",
         8, automationWrite ? RGB(255, 133, 103) : muted, FW_SEMIBOLD,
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

void activateMixerSoft(int display, int soft) {
    showSurfaceMixer();
    const int track = mixerTrackFor(display, soft);
    selectTrack(track);
    if (surface.shift)
        toggleTrackArm(track);
    status = L"Track " + number(track + 1) +
             (surface.shift ? L" : armement basculé." : L" sélectionnée dans le Mixer.");
    return;
}

void activatePadMixerSoft(int display, int soft) {
    showSurfacePadMixer();
    const int pad = padMixerPadFor(display, soft);
    selectPad(pad);
    if (surface.shift)
        toggleProgramPadMute(pad);
    status =
        L"Pad " + padName(pad) + (surface.shift ? L" : mute basculé." : L" sélectionné dans le Pad Mixer.");
    return;
}

void activatePadMuteSoft(int display, int soft) {
    const int pad = display * 8 + soft;
    selectPad(pad);
    toggleProgramPadMute(pad);
    return;
}

void activateTrackMuteSoft(int display, int soft) {
    const int track = display * 8 + soft;
    selectTrack(track);
    if (surface.shift)
        toggleTrackSolo(track);
    else
        toggleTrackMute(track);
    return;
}

void activateChordsSoft(int soft) {
    if (soft < 3)
        setChordRatio(0, soft / 2.);
    else
        showSurfaceListEdit();
    return;
}

void activatePadPerformSoft(int display, int soft) {
    if (soft == 0)
        showSurfaceChords(display);
    else if (soft == 1)
        showSequencerView();
    else if (soft == 2)
        showSurfaceListEdit();
    else
        showSurfaceMenu(display);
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

void activateLooperSoft(int soft) {
    if (surface.shift && soft < 2) {
        const bool redo = soft == 1;
        const bool changed = engine.stepLoopHistory(redo);
        status = changed ? (redo ? L"Prise rétablie." : L"Prise annulée.")
                         : (redo ? L"Aucune prise à rétablir." : L"Aucune prise à annuler.");
    } else
        runLooperAction(soft);
    return;
}

void activateVariationSoft(int soft) {
    if (soft == 0)
        closeSurfaceModule();
    else if (soft == 3)
        generateVariation();
    return;
}

void activateMidiProgramSoft(int display, int soft) {
    if (soft == 0)
        midiOutputMenu();
    else if (soft == 3)
        showSurfacePrograms(display);
    else
        turnSurfaceQLink(display, 0, soft == 1 ? -1 : 1);
    return;
}

void activateInsertPadsSoft(int display, int soft) {
    fxPad = fxFirstPad + display;
    selectedInsert = soft;
    showFxPads(true);
    return;
}

void activateInsertCatalogSoft(int display, int soft) {
    if (display == 0 && soft == 0)
        showFxPads(true);
    if (display == 1 && soft == 3)
        confirmFxCatalog();
    return;
}

void activateSettingsSoft(int display, int soft) {
    if (display == 0) {
        settingsCategory = soft;
        settingsChoice = 0;
    } else
        activateSettingsAction(soft);
    return;
}

void activateMenuSoft(int display, int soft) {
    static const std::array<int, 8> items = {0, 1, 2, 3, 4, 11, 12, 15};
    selectSurfaceMenu(items[display * 4 + soft]);
    activateSurfaceMenu();
    return;
}

void activateQLinksSoft(int display, int soft) {
    if (soft < 2) {
        engine.setCustomQLinksEnabled(soft == 1);
        markProjectDirty();
        paintSnapshotDirty = true;
    } else if (soft == 2)
        qLinkBank = 1 - qLinkBank;
    else {
        const int first = display * 4;
        chooseQLinkTarget(std::clamp(selectedQLink, first, first + 3));
    }
    return;
}

void activateBrowserSoft(int display, int soft) {
    if (display == 0) {
        openBrowserPage(soft);
        return;
    }
    if (soft == 0)
        chooseLibraryRoot(libraryPage);
    else if (soft == 1)
        auditionSurfaceBrowser(1);
    else if (soft == 2)
        loadSurfaceBrowserSelection(1);
    else if (libraryPage == 2 && !browserKit.empty())
        loadBrowserKit();
    else
        manageLibrary(1, surfaceSoftButtonBox(1, soft));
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

void activateProgramsSoft(int display, int soft) {
    if (display == 0) {
        if (soft == 0) {
            if (surface.shift)
                showSurfaceRouting();
            else
                assignSelectedProgram();
        } else if (soft == 1)
            chooseSurfaceProgramType();
        else if (soft == 2)
            createSurfaceProgram(true);
        else
            deleteSurfaceProgram();
    } else {
        if (soft < 2) {
            const auto snapshot = engine.snapshot();
            if (programSelected >= 0 && programSelected < lab::Programs &&
                snapshot.programs[programSelected].used) {
                assignSelectedProgram();
                if (soft == 0)
                    loadKit();
                else
                    saveCurrentKit();
            } else
                status = L"Slot vide — crée d'abord un Program.";
        } else if (soft == 2)
            showSurfaceProgram(display);
        else
            createSurfaceProgram(false, lab::ProgramType::Keygroup);
    }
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

void activateAudioTimelineSoft(int display, int soft) {
    if (soft == 0)
        addSurfaceAudioRegion();
    else if (soft == 1) {
        if (engine.deleteAudioRegion(audioRegionSelected))
            markProjectDirty();
    } else if (soft == 2)
        showSurfaceBrowser(display);
    else
        surface.displays[display].page = 1 - surface.displays[display].page;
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

void activateMidiControlSoft(int display, int soft, lab::DisplayModule& module) {
    auto& binding = surface.displays[display];
    const bool lpd = module == lab::DisplayModule::LpdMidiControl;
    if (soft == 0) {
        const bool saved = lpd ? saveLpdProfile() : saveMidiProfile();
        status = saved ? L"Profil MIDI sauvegardé." : L"Impossible de sauvegarder le profil MIDI.";
    } else if (soft == 1)
        ShellExecuteW(window, L"open", portableMidiProfile.parent_path().c_str(), nullptr, nullptr,
                      SW_SHOWNORMAL);
    else
        binding.page = std::clamp(binding.page + (soft == 2 ? -1 : 1), 0, midiControlPages(lpd) - 1);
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

void hardwareButton(HDC dc, Box box, const std::wstring& primary, const std::wstring& shifted = L"",
                    bool on = false, bool available = true) {
    round(dc, box, on ? accent : themeButtons, on ? accent : (available ? line : RGB(35, 41, 51)));
    text(dc, {box.x + 6, box.y + 3, box.w - 12, shifted.empty() ? box.h - 6 : 17}, primary, 10,
         on ? bg : (available ? ink : muted), FW_SEMIBOLD,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    if (!shifted.empty())
        text(dc, {box.x + 6, box.y + 19, box.w - 12, box.h - 21}, shifted, 8, on ? RGB(24, 55, 51) : muted,
             FW_NORMAL, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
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

void paintMaschineControls(HDC dc, const lab::Snapshot& snapshot) {
    static const std::array<std::pair<const wchar_t*, const wchar_t*>, 12> shortcuts = {
        {{L"MIDI CONTROL", L""},
         {L"PROGRAM", L"Manager"},
         {L"SONG EDITOR", L""},
         {L"MIXER", L""},
         {L"BROWSER", L"Plug-in"},
         {L"SAMPLING", L""},
         {L"<", L"Page"},
         {L">", L"Page"},
         {L"FILE", L"Save"},
         {L"SETTINGS", L""},
         {L"AUTO", L"Write"},
         {L"MACROS", L"Assignations"}}};
    for (int i = 0; i < 12; ++i) {
        const bool available = true;
        const auto module = surface.displays[0].module;
        const bool on = i == 10 ? automationWrite
                                : i == 3 && (module == lab::DisplayModule::Mixer ||
                                             module == lab::DisplayModule::PadMixer);
        hardwareButton(dc, shortcutBox(i), shortcuts[i].first, shortcuts[i].second, on, available);
    }

    hardwareButton(dc, utilityButtonBox(0), L"MENU", L"A + B", false, true);
    hardwareButton(dc, utilityButtonBox(1), L"KICK", L"Pads", !sequencerView, true);
    hardwareButton(dc, utilityButtonBox(2), L"SÉQ", L"16 × 16", sequencerView, true);

    static const std::array<std::pair<const wchar_t*, const wchar_t*>, 5> smallButtons = {
        {{L"VOLUME", L"Velocity"},
         {L"NOTE REPEAT", L"Arp"},
         {L"SWING", L"Position"},
         {L"LOCK", L"CAP A / B"},
         {L"TEMPO", L"Tune"}}};
    hardwareButton(dc, smallControlBox(0, 0), smallButtons[0].first, smallButtons[0].second);
    hardwareButton(dc, smallControlBox(1, 0), smallButtons[1].first, smallButtons[1].second,
                   snapshot.noteRepeat, true);
    hardwareButton(dc, smallControlBox(0, 1), smallButtons[2].first, L"Pattern",
                   surface.displays[surface.focusedDisplay].module == lab::DisplayModule::Swing, true);
    hardwareButton(dc, smallControlBox(1, 1), smallButtons[3].first, smallButtons[3].second, false, true);
    hardwareButton(dc, smallControlBox(0, 2), smallButtons[4].first, smallButtons[4].second,
                   surface.displays[surface.focusedDisplay].module == lab::DisplayModule::Tempo);
    text(dc, smallControlBox(1, 2),
         number(int(snapshot.tempoAtBar(snapshot.sequence,
                                        snapshot.playing ? snapshot.playBar : snapshot.viewBar))) +
             L" BPM",
         15, accent, FW_SEMIBOLD, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    static const std::array<const wchar_t*, 4> performance = {L"PITCH / PAD EDIT", L"MOD", L"PERFORM / FX",
                                                              L"NOTES"};
    for (int i = 0; i < 4; ++i)
        hardwareButton(dc, performanceButtonBox(i), performance[i], i == 1 ? L"Enveloppes" : L"", false,
                       true);
    paintRibbon(dc, snapshot);

    for (int group = 0; group < 8; ++group)
        hardwareButton(dc, groupBox(group), std::wstring(1, wchar_t(L'A' + group)),
                       group == snapshot.queuedGroup ? L"NEXT" : L"",
                       group == snapshot.group || group == snapshot.queuedGroup);

    static const std::array<std::pair<const wchar_t*, const wchar_t*>, 9> commands = {
        {{L"FIXED VEL", L"Vélocité"},
         {L"SCENE", L"Shift · Routage"},
         {L"PATTERN", L"Boucle"},
         {L"EVENTS", L""},
         {L"VARIATION", L""},
         {L"DUPLICATE", L"Double"},
         {L"SELECT", L""},
         {L"SOLO", L""},
         {L"MUTE", L"Choke"}}};
    for (int i = 0; i < 9; ++i) {
        const bool available = true;
        const auto focused = surface.displays[surface.focusedDisplay].module;
        const bool active =
            i == 0   ? fixedVelocity > 0
            : i == 4 ? focused == lab::DisplayModule::Variation
            : i == 3 ? (focused == lab::DisplayModule::Events || focused == lab::DisplayModule::ListEdit)
            : i == 5 ? (duplicateSourceSequence >= 0 || focused == lab::DisplayModule::EditOperations)
            : i == 6 ? selectLatch
            : i == 7 ? soloLatch
            : i == 8 ? muteLatch
                     : false;
        hardwareButton(dc, sideCommandBox(i), commands[i].first, commands[i].second, active, available);
    }

    // The former nine empty placeholders are now two columns of contextual
    // editing shortcuts. Their labels change with STEP, PAD/KIT, PATTERN or
    // MIXER, keeping the surface compact instead of showing every command.
    for (int i = 0; i < 18; ++i) {
        const auto label = futureCommandLabel(i);
        const bool on = futureContext() == FutureContext::Step &&
                        ((i < 4 && snapshot.viewBar == i) || (i == 6 && stepFollow));
        hardwareButton(dc, futureCommandBox(i), label, L"", on, true);
    }

    static const std::array<const wchar_t*, 4> modes = {L"PAD MODE", L"KEYBOARD", L"CHORDS", L"STEP"};
    for (int mode = 0; mode < 4; ++mode)
        hardwareButton(dc, modeBox(mode), modes[mode], L"", mode == padMode, true);

    const bool clips = snapshot.programs[snapshot.program].type == lab::ProgramType::Clip;
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    const bool notes = !clips && (padMode == 1 || padMode == 2);
    const bool steps = padMode == 3;
    const bool melodicSteps = steps && sequence.mode != lab::PerformanceMode::Drum;
    const auto focusedModule = surface.displays[surface.focusedDisplay].module;
    const bool editingEvents = focusedModule == lab::DisplayModule::Events;
    const bool editingColors = focusedModule == lab::DisplayModule::ColorEditor;
    const bool editingPads = focusedModule == lab::DisplayModule::EditOperations;
    const bool editingPadMix =
        focusedModule == lab::DisplayModule::PadMixer || focusedModule == lab::DisplayModule::PadMute;
    const int stepPitch = melodicSteps ? lab::sequencerNote(sequence, stepTrack) : -1;
    const bool playVisible = snapshot.playing && snapshot.playBar == snapshot.viewBar;
    ULONGLONG now = GetTickCount64();
    if (sequencerView)
        paintSequencerGrid(dc, snapshot);
    else
        for (int p = 0; p < 16; ++p) {
            if (steps && p >= sequence.meter().stepsPerBar()) {
                round(dc, padBox(p), panel, line);
                continue;
            }
            const auto box = padBox(p);
            const bool active =
                editingPadMix ? snapshot.edits[p].mute
                : steps ? (melodicSteps ? sequence.editMelody().melodyEvent(snapshot.viewBar * lab::Steps + p,
                                                                            stepPitch) != nullptr
                                        : snapshot.pattern[stepTrack][p])
                : notes ? false
                        : snapshot.active[p];
            const bool hot = now < flashed[p] || active || (steps && playVisible && snapshot.step == p) ||
                             (editingEvents && p == eventStep) || (editingPadMix && p == selected) ||
                             (editingPads && (p == editSourcePad || p == editDestinationPad));
            const COLORREF color = editingPadMix && snapshot.edits[p].mute  ? RGB(225, 92, 78)
                                   : editingPads && p == editDestinationPad ? RGB(241, 148, 88)
                                   : steps                                  ? RGB(241, 184, 88)
                                           : programPadColor(snapshot.edits[p].color);
            COLORREF face = dimColor(themePads, .28);
            const auto& colorMode = snapshot.programs[snapshot.program];
            if (editingColors)
                face = color;
            else if (hot && colorMode.padOnColor != lab::PadOnColorMode::Off)
                face = color;
            else if (snapshot.paths[p].empty() && colorMode.emptyPadColor == lab::EmptyPadColorMode::Dim)
                face = dimColor(color, .22);
            else if (!snapshot.paths[p].empty() && colorMode.padOffColor == lab::PadOffColorMode::Dim)
                face = dimColor(color, .28);
            round(dc, box, face,
                  (padMode == 0 && p == selected) || editingColors && p == selected ? color : line);
            const bool chordPad = notes && padMode == 2 && sequence.mode != lab::PerformanceMode::Drum;
            const auto chord = chordPad ? lab::chordForPad(sequence, p) : lab::NoMelodyNotes;
            std::wstring title = editingPadMix ? wide(snapshot.names[p])
                                 : steps       ? L"STEP " + number(p + 1)
                                 : chordPad    ? chordName(chord)
                                 : notes       ? noteName(engine.performanceNote(p))
                                               : wide(snapshot.names[p]);
            std::wstring sub = editingPads     ? (p == editSourcePad        ? L"SOURCE"
                                                  : p == editDestinationPad ? L"DESTINATION"
                                                                            : L"PAD " + padName(p))
                               : editingPadMix ? (snapshot.edits[p].mute ? L"PAD MUTE" : L"PAD ACTIF")
                               : steps ? (melodicSteps ? noteName(stepPitch) : L"TRACK " + padName(stepTrack))
                               : chordPad ? chordPitches(chord)
                               : notes    ? L"PAD " + padName(sequence.sourcePad)
                                          : L"PAD " + padName(p);
            if (colorMode.type == lab::ProgramType::Midi && !steps && !notes && !editingPadMix &&
                !editingPads) {
                title = noteName(colorMode.midiFirstNote + p);
                sub = L"MIDI · CANAL " + number(colorMode.midiChannel);
            }
            if (clips && !steps && !editingPads && !editingPadMix && !snapshot.paths[p].empty()) {
                if (snapshot.queuedClips[p])
                    sub = active ? L"ARRÊT EN ATTENTE" : L"DÉPART EN ATTENTE";
                else if (snapshot.edits[p].samplePlay == lab::SamplePlayType::NoteOn)
                    sub = L"CLIP · BOUCLE";
                else
                    sub = L"CLIP · ONE SHOT";
            }
            text(dc, {box.x + 8, box.y + 7, box.w - 16, 25}, title, 12, hot || editingColors ? bg : ink,
                 FW_SEMIBOLD, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            text(dc, {box.x + 8, box.y + 52, box.w - 16, 18}, sub, 9,
                 hot || editingColors ? RGB(40, 46, 50) : muted, FW_NORMAL,
                 DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }

    hardwareButton(dc, transportBox(0), L"RESTART", L"Début", false, true);
    hardwareButton(dc, transportBox(1), L"ERASE", L"Replace",
                   focusedModule == lab::DisplayModule::EditOperations, true);
    hardwareButton(dc, transportBox(2), L"TAP", L"Métronome", false, true);
    hardwareButton(dc, transportBox(3), L"FOLLOW", L"Grid " + recordQuantizeName(), false, true);
    hardwareButton(dc, transportBox(4),
                   snapshot.countInBeats ? L"COUNT " + number(snapshot.countInBeats)
                   : snapshot.playing    ? L"PAUSE"
                                         : L"PLAY",
                   L"", snapshot.playing);
    hardwareButton(dc, transportBox(5), L"REC",
                   recordArmed ? (snapshot.playing ? L"Recording " : L"Armed ") + recordQuantizeName()
                               : L"Count-in",
                   recordArmed, true);
    hardwareButton(dc, transportBox(6), L"STOP");
    hardwareButton(dc, transportBox(7), L"SHIFT", L"", surface.shift);

    paintBrandPanel(dc, snapshot);
}

void paintMasterMeter(HDC dc, double value, double mixPeak, double preLimiterPeak, double outputPeak,
                      double reductionDb) {
    const auto master = brandMasterBox();
    value = std::clamp(value, 0., 1.);
    mixPeak = std::max(0., mixPeak);
    preLimiterPeak = std::max(0., preLimiterPeak);
    outputPeak = std::max(0., outputPeak);
    const auto db = [](double peak) {
        return peak > 0 ? 20. * std::log10(peak) : -60.;
    };
    const double mixDb = db(mixPeak), preDb = db(preLimiterPeak), outDb = db(outputPeak),
                 masterDb = value > 0 ? 20. * std::log10(value) : -60.;
    text(dc, {master.x + 8, master.y + 94, master.w - 16, 18},
         value > 0
             ? L"MASTER " + number(int(std::round(value * 100))) + L" %  ·  " + decimal(masterDb, 1) + L" dB"
             : L"MASTER 0 %  ·  −∞",
         9, ink, FW_SEMIBOLD, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    const Box fader{master.x + 12, master.y + 118, master.w - 24, 10};
    round(dc, fader, RGB(20, 26, 34), line);
    const int marker = fader.x + 2 + int((fader.w - 4) * value);
    fill(dc, {marker - 1, fader.y - 2, 3, fader.h + 4}, accent);
    text(dc, {master.x + 8, master.y + 136, master.w - 16, 16},
         L"MIX " + (mixDb <= -59.9 ? std::wstring(L"−∞") : decimal(mixDb, 1) + L" dB"), 8,
         mixDb > .001 ? RGB(255, 95, 90) : (mixDb > -6 ? RGB(241, 184, 88) : muted), FW_SEMIBOLD,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    text(dc, {master.x + 8, master.y + 153, master.w - 16, 16},
         L"PRE " + (preDb <= -59.9 ? std::wstring(L"−∞") : decimal(preDb, 1) + L" dB") + L"  OUT " +
             (outDb <= -59.9 ? std::wstring(L"−∞") : decimal(outDb, 1) + L" dB"),
         7, preDb > .001 ? RGB(255, 95, 90) : (preDb > -6 ? RGB(241, 184, 88) : muted), FW_SEMIBOLD,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    text(dc, {master.x + 8, master.y + 170, master.w - 16, 15},
         reductionDb > .05 ? L"LIMIT GR " + decimal(reductionDb, 1) + L" dB" : L"LIMIT GR 0.0 dB", 8,
         reductionDb > 3 ? RGB(255, 133, 103) : (reductionDb > .05 ? RGB(241, 184, 88) : muted), FW_SEMIBOLD,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    const Box meter{master.x + 12, master.y + 194, master.w - 24, 16};
    round(dc, meter, RGB(20, 26, 34), line);
    const int lit = int((meter.w - 4) * std::clamp((outDb + 48.) / 48., 0., 1.));
    if (lit > 0)
        fill(dc, {meter.x + 2, meter.y + 3, lit, meter.h - 6}, outDb > -6 ? RGB(241, 184, 88) : accent);
    fill(dc, {meter.x + meter.w - 2, meter.y - 2, 1, meter.h + 4}, ink);
}

void paintBackdrop(HDC dc) {
    // Quiet organic/cybernetic texture: thin traces only, kept behind every
    // control so readability remains identical on low-contrast displays.
    HPEN blue = CreatePen(PS_SOLID, 1, RGB(15, 42, 58));
    HPEN red = CreatePen(PS_SOLID, 1, RGB(56, 22, 30));
    auto old = SelectObject(dc, blue);
    for (int y = 408; y < 890; y += 48) {
        MoveToEx(dc, 270, y, nullptr);
        LineTo(dc, 1400, y + ((y / 48) % 2 ? 18 : -18));
    }
    SelectObject(dc, red);
    for (int x = 270; x < 1400; x += 92) {
        MoveToEx(dc, x, 404, nullptr);
        LineTo(dc, x + 118, 884);
    }
    Arc(dc, 330, 470, 635, 790, 330, 630, 635, 630);
    Arc(dc, 1040, 490, 1344, 820, 1040, 650, 1344, 650);
    SelectObject(dc, old);
    DeleteObject(blue);
    DeleteObject(red);
}

void paintBrandPanel(HDC dc, const lab::Snapshot& snapshot) {
    const auto identity = brandHomeBox(), controls = brandControlBox(), master = brandMasterBox();
    round(dc, identity, RGB(11, 17, 27), RGB(42, 69, 88));
    fill(dc, {identity.x + 8, identity.y + 7, identity.w - 16, 2}, accent);
    text(dc, {identity.x + 8, identity.y + 12, identity.w - 16, 52}, L"KICK", 36, ink, FW_BOLD,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    text(dc, {identity.x + 8, identity.y + 62, identity.w - 16, 18}, L"ANKS Labs", 12, accent, FW_SEMIBOLD,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    text(dc, {identity.x + 8, identity.y + 82, identity.w - 16, 14}, KICKLAB_VERSION, 9, muted, FW_NORMAL,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    round(dc, controls, RGB(11, 17, 27), RGB(42, 69, 88));
    for (int macro = 0; macro < 8; ++macro) {
        const auto box = brandMacroBox(macro);
        const bool assigned = lpdPageValue(snapshot, lpdPage, macro) >= 0.;
        paintRotary(dc, box.x + box.w / 2, box.y + 23, 14, lpdKnobValue(snapshot, macro), assigned);
        text(dc, {box.x, box.y + 40, box.w, 14}, L"M" + number(macro + 1), 9, assigned ? ink : muted,
             FW_SEMIBOLD, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    for (int buttonIndex = 0; buttonIndex < 8; ++buttonIndex) {
        const auto box = brandPushBox(buttonIndex);
        round(dc, box, buttonIndex == snapshot.group ? accent : themeButtons, line);
        text(dc, box, std::wstring(1, wchar_t(L'A' + buttonIndex)), 9,
             buttonIndex == snapshot.group ? RGB(8, 18, 22) : muted, FW_BOLD,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    round(dc, master, RGB(11, 17, 27), RGB(42, 69, 88));
    text(dc, {master.x + 8, master.y + 18, master.w - 16, 24}, L"MASTER", 13, ink, FW_BOLD,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    text(dc, {master.x + 8, master.y + 50, master.w - 16, 28}, L"●", 24, accent, FW_NORMAL,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    text(dc, {controls.x + 8, controls.y + 465, controls.w - 16, 16}, lpdPageNames[lpdPage], 10, accent,
         FW_SEMIBOLD, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    paintMasterMeter(dc, snapshot.volume, snapshot.mixPeak, snapshot.preLimiterPeak, snapshot.peak,
                     snapshot.limiterReductionDb);
}
