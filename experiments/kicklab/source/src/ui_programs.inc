// SPDX-License-Identifier: AGPL-3.0-or-later
// PROGRAM MANAGER : Programs, Program MIDI externe, Program Audio (régions).
// Fichier inclus dans la classe App de windows.cpp (fonctions membres uniquement).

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

void setMidiProgramKnob(int knob, double ratio) {
    const auto snapshot = engine.snapshot();
    const auto& program = snapshot.programs[snapshot.program];
    engine.setMidiProgram(knob == 0 ? 1 + int(std::lround(ratio * 15)) : program.midiChannel,
                          knob == 1 ? int(std::lround(ratio * (128 - lab::Pads))) : program.midiFirstNote);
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

void moveProgramsMenu(int dx, int dy) {
    const int first = surface.focusedDisplay * 8;
    int local = std::clamp(programSelected - first, 0, 7);
    int row = local / 2, col = local % 2;
    col = std::clamp(col + dx, 0, 1);
    row = std::clamp(row + dy, 0, 3);
    programSelected = first + row * 2 + col;
    return;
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

void activateMidiProgramSoft(int display, int soft) {
    if (soft == 0)
        midiOutputMenu();
    else if (soft == 3)
        showSurfacePrograms(display);
    else
        turnSurfaceQLink(display, 0, soft == 1 ? -1 : 1);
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
