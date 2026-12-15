// SPDX-License-Identifier: AGPL-3.0-or-later
// Façade virtuelle de la Maschine : boutons, pads, transport, colonne KICK, raccourcis contextuels.
// Fichier inclus dans la classe App de windows.cpp (fonctions membres uniquement).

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

Box brandMasterBox() const {
    return {1418, 650, 164, 234};
}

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
