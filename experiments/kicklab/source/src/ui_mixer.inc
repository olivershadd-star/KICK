// SPDX-License-Identifier: AGPL-3.0-or-later
// Écrans TRACK MIXER, PAD MIXER, MUTE/SOLO, VOLUME, ROUTING (retours FX) et vumètre Master.
// Fichier inclus dans la classe App de windows.cpp (fonctions membres uniquement).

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

Box routingNotesBox() const {
    return {surfaceX(0) + 14, SurfaceY + 267, SurfaceContentWidth, 22};
}

Box returnInsertBox(int slot) const {
    return {surfaceX(1) + 14 + slot * 132, SurfaceY + 40, 128, 26};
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

int mixerTrackFor(int display, int control) const {
    return std::clamp(mixerBank * 8 + display * 4 + control, 0, lab::Pads - 1);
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

void openVolume(bool velocity) {
    if (velocity) {
        openFixedVelocity();
        return;
    }
    openPerformancePage(lab::DisplayModule::Volume);
    status = L"Volume master · P1 ou encodeur, par pas de 1 %.";
}

void setVolumeKnob(int knob, double ratio) {
    if (knob == 0) {
        engine.setVolume(ratio);
        markProjectDirty();
    }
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

void paintVolumeDisplay(HDC dc, const lab::Snapshot& snapshot, Box& box) {
    text(dc, {box.x + 14, box.y + 13, box.w - 28, 28}, L"VOLUME MASTER", 14, accent, FW_SEMIBOLD);
    text(dc, {box.x + 14, box.y + 72, box.w - 28, 56},
         number(int(std::lround(100. * snapshot.volume))) + L" %", 32, ink, FW_SEMIBOLD,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    text(dc, {box.x + 14, box.y + 220, box.w - 28, 28}, L"P1 OU ENCODEUR · 1 % PAR PAS", 10, muted,
         FW_SEMIBOLD, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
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
