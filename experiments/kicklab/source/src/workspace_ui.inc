// SPDX-License-Identifier: AGPL-3.0-or-later
int selectedSequence() const {
    const auto current = engine.snapshot();
    return editBlock >= 0 ? editBlock : current.sequence;
}
lab::Snapshot workspaceSnapshot() {
    return editBlock >= 0 ? engine.editingSnapshot(editBlock, editMeasure) : engine.snapshot();
}
int workspaceProgram() {
    return workspaceSnapshot().program;
}

void showKitOverview() {
    stopBrowserPreview();
    surface.openSection(lab::DisplayModule::PadOverview, lab::DisplayModule::PadOverview);
    padTargetSelected = false;
    paintSnapshotDirty = true;
    status = L"Kit · sélectionne un pad pour éditer son son.";
}
bool inPadWorkspace() const {
    const auto a = surface.displays[0].module, b = surface.displays[1].module;
    return a == lab::DisplayModule::PadOverview ||
           (a == lab::DisplayModule::Sample && b == lab::DisplayModule::Sample);
}
void openPadWorkspace() {
    if (padMode != 0)
        engine.setPerformanceMode(lab::PerformanceMode::Drum);
    padMode = 0;
    tab = 0;
    sequencerView = false;
    showKitOverview();
}
void selectPadWorkspaceTarget() {
    if (!inPadWorkspace() || padMode != 0)
        return;
    const bool opening = !padTargetSelected;
    padTargetSelected = true;
    if (opening)
        showSurfaceProgram(0, true);
}

lab::EditTarget workspaceEditTarget() {
    using Scope = lab::EditScope;
    using Module = lab::DisplayModule;
    const auto current = workspaceSnapshot();
    lab::EditTarget target;
    target.sequence = current.sequence;
    target.pad = selected;
    target.track = stepTrack;
    target.bar = current.viewBar;
    target.step = eventStep;
    const auto module = surface.displays[surface.focusedDisplay].module;
    if (module == Module::InsertPads || module == Module::Inserts || module == Module::InsertCatalog) {
        target.pad = fxPad;
        target.slot = selectedInsert;
        target.scope = fxChoosingSlot || module != Module::InsertPads ? Scope::Insert : Scope::Inserts;
    } else if (module == Module::MacroMotion || module == Module::Macros || module == Module::LpdPage) {
        target.scope = Scope::Macro;
        target.slot = (lpdPage == 5 ? 8 : 0) + selectedMacro;
    } else if (module == Module::NextSequence)
        target.scope = Scope::Sequence;
    else if (module == Module::Sequencer || module == Module::Events || module == Module::ListEdit ||
             sequencerView) {
        target.scope = module == Module::Events ? Scope::Note : stepEditScope;
        if (target.scope == Scope::Note &&
            current.sequences[current.sequence].mode != lab::PerformanceMode::Drum)
            target.note = surfaceEventPitch(current, surface.displays[surface.focusedDisplay],
                                            target.bar * lab::Steps + target.step);
    } else
        target.scope = padTargetSelected ? Scope::Pad : Scope::Kit;
    return target;
}

std::wstring editTargetName(const lab::EditTarget& target) const {
    const std::wstring block = target.sequence < lab::Groups
                                   ? L"bloc " + std::wstring(1, wchar_t(L'A' + target.sequence))
                                   : L"pattern " + number(target.sequence + 1);
    using Scope = lab::EditScope;
    switch (target.scope) {
        case Scope::Kit:
            return L"kit et séquence du " + block;
        case Scope::Pad:
            return L"pad " + padName(target.pad) + L" du " + block;
        case Scope::Sequence:
            return L"séquence du " + block;
        case Scope::Bar:
            return L"mesure " + number(target.bar + 1) + L" du " + block;
        case Scope::Track:
            return L"piste " + number(target.track + 1) + L" du " + block;
        case Scope::Note:
            return (target.note >= 0 ? noteName(target.note) : L"piste " + number(target.track + 1)) +
                   L" · mesure " + number(target.bar + 1) + L" · pas " + number(target.step + 1) + L" du " +
                   block;
        case Scope::Inserts:
            return L"chaîne FX du pad " + padName(target.pad) + L" du " + block;
        case Scope::Insert:
            return L"FX " + std::wstring(1, wchar_t(L'A' + target.slot)) + L" du pad " + padName(target.pad) +
                   L" du " + block;
        case Scope::Macro:
            return L"macro " + number(target.slot + 1) + L" et son automation";
    }
    return {};
}
void runWorkspaceEdit(lab::SurfaceAction action, const lab::EditTarget& target, bool confirm = true) {
    using Action = lab::SurfaceAction;
    const auto name = editTargetName(target);
    if (action == Action::Copy) {
        editClipboard = engine.captureEdit(target);
        editClipboardName = editClipboard ? name : std::wstring{};
        status = editClipboard ? L"Copie · " + name : L"Sélection indisponible.";
        return;
    }
    if (action == Action::Paste && !editClipboard) {
        status = L"Copie d’abord une sélection.";
        return;
    }
    if (action == Action::Erase && confirm &&
        MessageBoxW(window, (L"Effacer " + name + L" ?").c_str(), L"Erase",
                    MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) != IDYES)
        return;
    auto previous = engine.captureEdit(target);
    std::string error;
    if (!previous ||
        !engine.applyEdit(target, action == Action::Paste ? editClipboard.get() : nullptr, error)) {
        status = error.empty() ? L"Sélection indisponible." : wide(error);
        return;
    }
    editUndo = std::move(previous);
    editUndoTarget = target;
    status = action == Action::Paste ? L"Collé · " + editClipboardName + L" → " + name : L"Effacé · " + name;
    markProjectDirty();
}
void undoWorkspaceEdit() {
    if (!editUndo)
        return;
    std::string error;
    if (!engine.applyEdit(editUndoTarget, editUndo.get(), error)) {
        status = wide(error);
        return;
    }
    status = L"Annulé · " + editTargetName(editUndoTarget);
    editUndo.reset();
    markProjectDirty();
}

void showFxPads(bool slots = false) {
    fxChoosingSlot = slots;
    surface.openSection(lab::DisplayModule::InsertPads, lab::DisplayModule::InsertPads, fxPad - fxFirstPad);
    for (int display = 0; display < 2; ++display)
        surface.displays[display].pad = fxFirstPad + display;
    paintSnapshotDirty = true;
}
void moveFxPad(int delta) {
    fxPad = std::clamp(fxPad + delta, 0, lab::Pads - 1);
    if (fxPad < fxFirstPad)
        fxFirstPad = fxPad;
    if (fxPad > fxFirstPad + 1)
        fxFirstPad = fxPad - 1;
    selectPad(fxPad);
    showFxPads();
}
void openFxCatalog() {
    const auto state = workspaceSnapshot();
    const auto loaded = state.edits[fxPad].inserts[selectedInsert].effect;
    fxCatalogCursor = int(loaded);
    surface.openSection(lab::DisplayModule::InsertCatalog, lab::DisplayModule::InsertCatalog, 1);
}
void moveFxCatalog(int delta) {
    fxCatalogCursor = std::clamp(fxCatalogCursor + delta, 0, int(lab::InsertEffect::Count) - 1);
}
void confirmFxCatalog() {
    const auto program = workspaceProgram();
    auto edit = engine.padEdit(fxPad, program);
    edit.inserts[selectedInsert] = lab::defaultInsertState(lab::InsertEffect(fxCatalogCursor));
    engine.setEdit(fxPad, edit, program);
    arrangeSurfaceInsertPages(fxPad, selectedInsert, 0);
    markProjectDirty();
}

std::array<std::wstring, 4> sectionSettingsActions() const {
    const bool vst = host != nullptr;
    switch (settingsCategory) {
        case 0:
            return {vst ? L"Transport hôte" : L"Sortie audio", L"", L"", L""};
        case 1:
            return {L"Maschine+ · MIDI Control", L"LPD8 · MIDI Control", vst ? L"" : L"Choisir les entrées",
                    vst ? L"" : L"Choisir la sortie"};
        case 2:
            return {L"Image de fond", L"Couleur du fond", L"Couleur des boutons", L"Couleur des pads"};
        default:
            return {L"Dossier Samples", L"Dossier Loops", L"Dossier Kits", L"Dossier Packs"};
    }
}
void openSettings() {
    tab = 0;
    surface.openSection(lab::DisplayModule::Settings, lab::DisplayModule::Settings);
    settingsChoice = 0;
}
void activateSettingsAction(int action) {
    if (action < 0 || action >= 4 || sectionSettingsActions()[action].empty())
        return;
    if (settingsCategory == 0) {
        if (host)
            host->setFollowHost(!hostTransport());
        else
            audioMenu();
    } else if (settingsCategory == 1) {
        if (action < 2)
            showSurfaceMidiControl(0, action == 1);
        else if (action == 2)
            midiMenu();
        else
            midiOutputMenu();
    } else if (settingsCategory == 2) {
        if (action == 0)
            chooseWallpaper();
        else if (action == 1)
            chooseAppearanceColor(themeBackground);
        else if (action == 2)
            chooseAppearanceColor(themeButtons);
        else
            chooseAppearanceColor(themePads);
    } else
        chooseLibraryRoot(action);
}

void openMacroMotion() {
    surface.openSection(lab::DisplayModule::MacroMotion, lab::DisplayModule::MacroMotion);
}
int motionIndex() const {
    return (lpdPage == 5 ? 8 : 0) + selectedMacro;
}
double macroMotionRatio(lab::MacroMotion motion, int knob) const {
    return std::array<double, 4>{int(motion.wave) / 4., (motion.rate - .1) / 19.9, motion.depth,
                                 (motion.curve + 1.) * .5}[knob];
}
void setMacroMotionRatio(int knob, double ratio) {
    ratio = std::clamp(ratio, 0., 1.);
    const int index = motionIndex();
    auto motion = engine.snapshot().macroMotion[index];
    if (knob == 0)
        motion.wave = lab::MacroWave(int(std::lround(4. * ratio)));
    else if (knob == 1)
        motion.rate = std::round((.1 + 19.9 * ratio) * 10.) / 10.;
    else if (knob == 2)
        motion.depth = ratio;
    else if (knob == 3)
        motion.curve = ratio * 2. - 1.;
    if (engine.setMacroMotion(index, motion))
        markProjectDirty();
}
