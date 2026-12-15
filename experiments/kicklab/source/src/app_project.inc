// SPDX-License-Identifier: AGPL-3.0-or-later
// Fichiers : projets .kicklab, kits, import KICK, export WAV, menu FILE.
// Fichier inclus dans la classe App de windows.cpp (fonctions membres uniquement).

void readHostedProject() {
    currentProject.clear();
    importedProject.clear();
    projectDirty = false;
    resetProjectUi();
    const auto snapshot = engine.snapshot();
    padGroup = snapshot.group;
    programSelected = snapshot.program;
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    padMode = sequence.mode == lab::PerformanceMode::Drum    ? 0
              : sequence.chords.bank == lab::ChordBank::Free ? 1
                                                             : 2;
    selectTrack(snapshot.selectedTrack);
    status = host->followsHost() ? L"VST3 · le transport suit l’hôte." : L"VST3 · transport KICK manuel.";
}

void refreshHostedProject() {
    if (!host || hostRevision == host->restoredRevision())
        return;
    hostRevision = host->restoredRevision();
    readHostedProject();
}

std::wstring choose(bool save, bool project, const std::filesystem::path& initial = {},
                    const std::wstring& suggested = {}) {
    std::vector<wchar_t> name(32768, 0);
    if (!suggested.empty())
        std::copy_n(suggested.c_str(), std::min(suggested.size(), name.size() - 1), name.data());
    auto initialText = initial.wstring();
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = window;
    dialog.lpstrFile = name.data();
    dialog.nMaxFile = DWORD(name.size());
    dialog.lpstrFilter = project ? (save ? L"Projet KICK Lab (*.kicklab)\0*.kicklab\0\0"
                                         : L"Projets KICK (*.kicklab;*.kickPrj)\0*.kicklab;*.kickPrj\0\0")
                                 : L"Audio WAV (*.wav)\0*.wav\0\0";
    dialog.lpstrDefExt = project ? L"kicklab" : L"wav";
    dialog.lpstrInitialDir = initialText.empty() ? nullptr : initialText.c_str();
    dialog.Flags =
        OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    if (save ? GetSaveFileNameW(&dialog) : GetOpenFileNameW(&dialog))
        return name.data();
    return {};
}

std::filesystem::path chooseKit(bool save, const std::wstring& suggested = {}) {
    std::vector<wchar_t> name(32768, 0);
    if (!suggested.empty())
        std::copy_n(suggested.c_str(), std::min(suggested.size(), name.size() - 1), name.data());
    const auto initial = (kitLibrary / L"User").wstring();
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = window;
    dialog.lpstrFile = name.data();
    dialog.nMaxFile = DWORD(name.size());
    dialog.lpstrFilter = L"Kit de pads KICK (*.kickkit)\0*.kickkit\0\0";
    dialog.lpstrDefExt = L"kickkit";
    dialog.lpstrInitialDir = initial.c_str();
    dialog.Flags =
        OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    return (save ? GetSaveFileNameW(&dialog) : GetOpenFileNameW(&dialog)) ? std::filesystem::path(name.data())
                                                                          : std::filesystem::path();
}

void load(const std::wstring& path) {
    if (path.empty())
        return;
    std::string error;
    if (engine.load(selected, utf8(path), error)) {
        markProjectDirty();
        status = L"WAV chargé sur le pad " + padName(selected) + L". Conversion à 48 kHz si nécessaire.";
        play(selected);
    } else
        MessageBoxW(window, wide(error).c_str(), L"Chargement WAV", MB_OK | MB_ICONINFORMATION);
}

void sampleMenu() {
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, 700, L"Factory Sample Library");
    AppendMenuW(menu, MF_STRING, 701, L"Importer depuis l'ordinateur");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, 702, L"Ouvrir le dossier de la bibliothèque");
    POINT p;
    GetCursorPos(&p);
    int choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, p.x, p.y, 0, window, nullptr);
    DestroyMenu(menu);
    if (choice == 700)
        load(choose(false, false, library));
    else if (choice == 701)
        load(choose(false, false));
    else if (choice == 702)
        ShellExecuteW(window, L"open", library.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void updateProjectTitle() {
    if (!window)
        return;
    const auto name = !currentProject.empty()    ? currentProject.filename().wstring()
                      : !importedProject.empty() ? importedProject.filename().wstring()
                                                 : L"Nouveau projet";
    SetWindowTextW(window,
                   (L"KICK Lab " KICKLAB_VERSION L" — " + name + (projectDirty ? L" *" : L"")).c_str());
}

void markProjectDirty() {
    if (!projectDirty) {
        projectDirty = true;
        updateProjectTitle();
    }
    if (host)
        host->projectEdited(false);
}

bool writeProjectFile(const std::filesystem::path& destination) {
    std::string error;
    const auto temporary = lab::midi_files::sidecar(destination, L".writing");
    const bool saved = engine.save(temporary.u8string(), error);
    if (saved && MoveFileExW(temporary.c_str(), destination.c_str(),
                             MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return true;
    if (saved)
        error = "Impossible de remplacer le fichier du projet.";
    std::error_code ignored;
    std::filesystem::remove(temporary, ignored);
    MessageBoxW(window, wide(error).c_str(), L"Enregistrer le projet KICK", MB_OK | MB_ICONINFORMATION);
    return false;
}

bool saveProjectAs() {
    const auto suggested = !currentProject.empty()    ? currentProject.filename().wstring()
                           : !importedProject.empty() ? importedProject.stem().wstring() + L".kicklab"
                                                      : L"Nouveau-projet.kicklab";
    const auto folder = currentProject.empty() ? importedProject.parent_path() : currentProject.parent_path();
    const auto p = choose(true, true, folder, suggested);
    if (p.empty())
        return false;
    if (!importedProject.empty() &&
        _wcsicmp(std::filesystem::path(p).extension().c_str(), L".kicklab") != 0) {
        MessageBoxW(window, L"Choisis un nom qui se termine par .kicklab pour enregistrer le projet importé.",
                    L"Enregistrer le projet KICK", MB_OK | MB_ICONINFORMATION);
        return false;
    }
    if (!writeProjectFile(p))
        return false;
    currentProject = p;
    importedProject.clear();
    projectDirty = false;
    updateProjectTitle();
    status = L"Projet enregistré : " + currentProject.filename().wstring();
    return true;
}

bool saveProject(bool forceAs = false) {
    if (forceAs || currentProject.empty())
        return saveProjectAs();
    if (!writeProjectFile(currentProject))
        return false;
    projectDirty = false;
    updateProjectTitle();
    status = L"Projet enregistré : " + currentProject.filename().wstring();
    return true;
}

bool confirmDiscard() {
    if (!projectDirty)
        return true;
    const int answer = MessageBoxW(
        window,
        L"Le projet contient des modifications non enregistrées.\n\nOui : enregistrer avant de continuer\nNon : abandonner les modifications\nAnnuler : rester dans le projet",
        L"Projet KICK modifié", MB_YESNOCANCEL | MB_ICONWARNING);
    if (answer == IDCANCEL)
        return false;
    if (answer == IDYES)
        return saveProject(false);
    return true;
}

void resetProjectUi() {
    stopBrowserPreview();
    for (auto& browser : browsers)
        browser.previewError.clear();
    waveInput.stop(window);
    waveInput.clear();
    engine.clearLoopCapture();
    looperBars = 1;
    looperReverse = false;
    surface = lab::SurfaceState{};
    selected = tab = padGroup = stepTrack = eventStep = listEditRow = mixerBank = mixerParameter =
        padMixerBank = padMixerParameter = 0;
    colorSelection = 3;
    colorAllPads = false;
    duplicateSourceSequence = -1;
    padMode = 0;
    engine.setRecordArmed(false);
    selectLatch = soloLatch = muteLatch = recordArmed = automationWrite = sequencerView = stepFollow = false;
    songChoice = songSelected = programSelected = 0;
    songRepeats = 1;
    editSourcePad = 0;
    editDestinationPad = 1;
    editPadRole = 0;
    eraseSequence = eraseTrack = eraseStartStep = 0;
    eraseEndStep = 15;
    copiedBarSequence = copiedBar = copiedPattern = copiedKitProgram = -1;
    selectedInsert = editorInsertPage = editorDrag = 0;
    surfaceDragDisplay = surfaceDragKnob = -1;
    surfaceDragStartY = surfaceDragLastStep = 0;
    midiLearnTarget = midiLearnPad = midiLearnCommand = lpdLearnPad = lpdLearnKnob = lpdLearnPage = -1;
    lastEffectPad = lastEffectSlot = lastEffectParameter = -1;
    ribbonLearn = ribbonDrag = false;
    editBlock = -1;
    editMeasure = 0;
    hasBrowserReturn = false;
    editClipboard.reset();
    editUndo.reset();
    editClipboardName.clear();
    padTargetSelected = false;
    stepEditScope = lab::EditScope::Track;
    fixedVelocity = 0;
    macroDrag = -1;
    selectedMacro = 0;
    qLinkBank = selectedQLink = 0;
    clearManualChop();
    midiMelody.clear();
    computerMelody = {};
    mouseMelody = {};
    flashed.fill(0);
    mouseX = mouseY = -1;
    paintSnapshotDirty = true;
}

void newProject() {
    if (!confirmDiscard())
        return;
    audio.stop();
    engine.stop();
    drainMidiOutput();
    engine.resetProject();
    resetProjectUi();
    currentProject.clear();
    importedProject.clear();
    projectDirty = false;
    audio.start(audioId);
    if (host)
        host->projectEdited(true);
    updateProjectTitle();
    status = L"Nouveau projet vide — la bibliothèque samples et le profil MIDI sont conservés.";
}

bool openProjectPath(const std::filesystem::path& path, std::vector<std::string>& warnings,
                     std::string& error) {
    const bool original = _wcsicmp(path.extension().c_str(), L".kickprj") == 0;
    const auto source = path.u8string();
    if (original) {
        if (!engine.importKickProject(source, error, warnings, library.u8string()))
            return false;
    } else if (!engine.open(source, error, library.u8string()))
        return false;
    resetProjectUi();
    importedProject = original ? path : std::filesystem::path{};
    currentProject = original ? std::filesystem::path{} : path;
    projectDirty = original;
    const auto snapshot = engine.snapshot();
    padGroup = snapshot.group;
    programSelected = snapshot.program;
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    padMode = sequence.mode == lab::PerformanceMode::Drum    ? 0
              : sequence.chords.bank == lab::ChordBank::Free ? 1
                                                             : 2;
    selectTrack(snapshot.selectedTrack);
    updateProjectTitle();
    if (host)
        host->projectEdited(true);
    status = original ? L"Projet KICK importé · FILE → Enregistrer pour créer un .kicklab."
                      : L"Projet chargé : " + currentProject.filename().wstring() +
                            L" · presse STEP ou KICK pour reprendre l’édition.";
    return true;
}

void openProject() {
    if (!confirmDiscard())
        return;
    const auto folder = currentProject.empty() ? importedProject.parent_path() : currentProject.parent_path();
    const auto path = choose(false, true, folder);
    if (path.empty())
        return;
    std::string error;
    std::vector<std::string> warnings;
    if (!openProjectPath(path, warnings, error)) {
        MessageBoxW(window, wide(error).c_str(), L"Ouvrir le projet KICK", MB_OK | MB_ICONINFORMATION);
        return;
    }
    if (!warnings.empty()) {
        std::wstring message = L"Projet ouvert. Points à vérifier après l’import :";
        for (const auto& warning : warnings)
            message += L"\n\n• " + wide(warning);
        MessageBoxW(window, message.c_str(), L"Import .kickPrj", MB_OK | MB_ICONINFORMATION);
    }
}

void clearCurrentPattern() {
    if (MessageBoxW(window, L"Effacer toutes les notes du pattern actuellement sélectionné ?",
                    L"Effacer le pattern", MB_YESNO | MB_ICONWARNING) != IDYES)
        return;
    engine.clearPattern();
    markProjectDirty();
    status = L"Pattern courant effacé. Les autres patterns et les samples sont conservés.";
}

void exportCurrentPattern(bool song = false) {
    const auto snapshot = engine.snapshot();
    if (song && !snapshot.songLength) {
        status = L"Ajoute une séquence dans Song Editor avant d'exporter.";
        return;
    }
    const std::wstring suggested =
        song ? L"KICK-Song.wav" : L"KICK-Bloc-" + std::wstring(1, wchar_t(L'A' + snapshot.group)) + L".wav";
    const auto destination = choose(true, false, currentProject.parent_path(), suggested);
    if (destination.empty())
        return;
    status = song ? L"Export WAV de l’arrangement Song…" : L"Export WAV du pattern…";
    InvalidateRect(window, nullptr, FALSE);
    UpdateWindow(window);
    stopBrowserPreview();
    const auto previousCursor = SetCursor(LoadCursor(nullptr, IDC_WAIT));
    audio.stop();
    std::string error;
    const bool exported = song ? engine.exportSongWav(utf8(destination), error)
                               : engine.exportCurrentPatternWav(utf8(destination), error);
    audio.start(audioId);
    SetCursor(previousCursor);
    if (!exported) {
        MessageBoxW(window, wide(error).c_str(), L"Exporter le pattern en WAV", MB_OK | MB_ICONINFORMATION);
        status = L"Échec de l'export WAV.";
        return;
    }
    status = L"WAV exporté : " + std::filesystem::path(destination).filename().wstring() +
             L" · stéréo 48 kHz, 24 bits.";
}

void saveCurrentKit() {
    if (!prepareLibraryRoot(2))
        return;
    const auto snapshot = workspaceSnapshot();
    const std::wstring suggested = wide(snapshot.programs[snapshot.program].name) + L".kickkit";
    const auto destination = chooseKit(true, suggested);
    if (destination.empty())
        return;
    std::string error;
    if (!engine.saveKit(destination.u8string(), library.u8string(), error, snapshot.sequence)) {
        MessageBoxW(window, wide(error).c_str(), L"Sauvegarder le kit", MB_OK | MB_ICONINFORMATION);
        return;
    }
    status = L"Program sauvegardé comme kit : " + destination.filename().wstring() +
             L" · aucun pattern ni WAV copié.";
}

void loadKit() {
    const auto source = chooseKit(false);
    if (source.empty())
        return;
    std::string error;
    if (!engine.openKit(source.u8string(), library.u8string(), error, workspaceSnapshot().sequence)) {
        MessageBoxW(window, wide(error).c_str(), L"Charger un kit", MB_OK | MB_ICONINFORMATION);
        return;
    }
    markProjectDirty();
    selectPad(selected);
    const auto snapshot = engine.snapshot();
    if (snapshot.programs[snapshot.program].keyZones)
        showSurfaceKeygroups();
    else
        status =
            L"Kit chargé dans le Program actif : " + source.filename().wstring() + L" · patterns conservés.";
}

void project(bool save) {
    if (save)
        saveProject(false);
    else
        openProject();
}

void fileMenu() {
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, 909, L"Nouveau projet...");
    AppendMenuW(menu, MF_STRING, 910, L"Ouvrir un projet KICK...");
    AppendMenuW(menu, MF_STRING, 911, L"Enregistrer");
    AppendMenuW(menu, MF_STRING, 913, L"Enregistrer sous...");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, 916, L"Charger un kit dans le Program actif...");
    AppendMenuW(menu, MF_STRING, 917, L"Sauvegarder le Program actif comme kit...");
    AppendMenuW(menu, MF_STRING, 918, L"Ouvrir le dossier des kits");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, 915, L"Exporter le pattern actif en WAV...");
    AppendMenuW(menu, MF_STRING, 919, L"Exporter l’arrangement Song en WAV...");
    AppendMenuW(menu, MF_STRING, 914, L"Effacer le pattern courant...");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, 912, L"Ouvrir la Factory Sample Library");
    POINT p;
    GetCursorPos(&p);
    int choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, p.x, p.y, 0, window, nullptr);
    DestroyMenu(menu);
    if (choice == 909)
        newProject();
    else if (choice == 910)
        openProject();
    else if (choice == 911)
        saveProject(false);
    else if (choice == 913)
        saveProject(true);
    else if (choice == 916)
        loadKit();
    else if (choice == 917)
        saveCurrentKit();
    else if (choice == 918)
        ShellExecuteW(window, L"open", kitLibrary.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    else if (choice == 915)
        exportCurrentPattern();
    else if (choice == 919)
        exportCurrentPattern(true);
    else if (choice == 914)
        clearCurrentPattern();
    else if (choice == 912)
        ShellExecuteW(window, L"open", library.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}
