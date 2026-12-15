// SPDX-License-Identifier: AGPL-3.0-or-later
Box ribbonBox() const {
    return {101, 575, 252, 19};
}
Box ribbonSceneBox(int scene) const {
    return {scene ? 359 : 20, 569, 77, 30};
}

void setRibbonPosition(double position) {
    if (!engine.setBlockSlidePosition(position)) {
        auto slide = engine.snapshot().blockSlide;
        slide.enabled = true;
        slide.position = position;
        if (!engine.configureBlockSlide(slide))
            return;
    }
    markProjectDirty();
    paintSnapshotDirty = true;
}
void moveRibbon(int x) {
    const auto box = ribbonBox();
    setRibbonPosition(std::clamp(double(x - box.x) / box.w, 0., 1.));
}
void captureRibbonScene(int scene) {
    if (engine.capturePerformanceScene(scene)) {
        status = scene ? L"Scène B du ruban mémorisée." : L"Scène A du ruban mémorisée.";
        markProjectDirty();
        paintSnapshotDirty = true;
    } else
        status = L"Assigne d'abord au moins une commande sur la page Macro E ou F.";
}
void learnSlide() {
    clearMidiLearn();
    ribbonLearn = true;
    status = L"MIDI Learn Slide · glisse sur le ruban de la Maschine+.";
}
void ribbonMenu(int endpoint = -1) {
    HMENU menu = CreatePopupMenu();
    if (!menu)
        return;
    const auto previous = engine.snapshot().blockSlide;
    if (endpoint >= 0) {
        for (int block = 0; block < lab::Groups; ++block) {
            const auto flags = block == previous.blocks[1 - endpoint] ? MF_GRAYED
                               : block == previous.blocks[endpoint]   ? MF_CHECKED
                                                                      : 0;
            AppendMenuW(menu, MF_STRING | flags, block + 1,
                        (L"Bloc " + std::wstring(1, wchar_t(L'A' + block))).c_str());
        }
    } else {
        AppendMenuW(menu, MF_STRING, 11, L"Apprendre le Slide · CC ou Pitch Bend");
        AppendMenuW(menu, MF_STRING, 12, L"Retirer l'assignation MIDI du Slide");
        AppendMenuW(menu, MF_STRING | (previous.enabled ? MF_CHECKED : 0), 13, L"Slide actif");
    }
    POINT point{};
    GetCursorPos(&point);
    const UINT choice =
        TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, point.x, point.y, 0, window, nullptr);
    DestroyMenu(menu);
    if (endpoint >= 0 && choice >= 1 && choice <= lab::Groups) {
        auto slide = previous;
        slide.blocks[endpoint] = int(choice) - 1;
        if (engine.configureBlockSlide(slide))
            markProjectDirty();
    } else if (choice == 11)
        learnSlide();
    else if (choice == 12) {
        ribbonLearn = false;
        ribbonMidi = {};
        saveMidiProfile();
    } else if (choice == 13) {
        auto slide = previous;
        slide.enabled = !slide.enabled;
        if (engine.configureBlockSlide(slide))
            markProjectDirty();
    }
}

bool receiveRibbonMidi(int type, int channel, int data1, int data2) {
    using Kind = lab::MidiMessageKind;
    if (type != 0xb0 && type != 0xe0)
        return false;
    const auto kind = type == 0xb0 ? Kind::ControlChange : Kind::PitchBend;
    if (ribbonLearn) {
        if (kind == Kind::ControlChange) {
            for (const auto& binding : midiQlinks)
                if (binding.channel == channel && binding.cc == data1)
                    return true;
            for (const auto& binding : midiCommands)
                if (binding.kind == kind && binding.channel == channel && binding.number == data1)
                    return true;
        }
        ribbonMidi = {kind, channel, type == 0xb0 ? data1 : 0};
        ribbonLearn = false;
        status = saveMidiProfile() ? L"Slide assigné au profil Maschine+."
                                   : L"Impossible de sauvegarder le profil MIDI.";
        return true;
    }
    if (ribbonMidi.kind != kind || ribbonMidi.channel != channel ||
        (type == 0xb0 && ribbonMidi.number != data1))
        return false;
    setRibbonPosition(type == 0xb0 ? data2 / 127. : (data1 + 128. * data2) / 16383.);
    return true;
}
bool clickRibbon(int x, int y, bool right) {
    for (int end = 0; end < 2; ++end)
        if (ribbonSceneBox(end).contains(x, y)) {
            if (surface.shift)
                captureRibbonScene(end);
            else
                ribbonMenu(end);
            return true;
        }
    if (!ribbonBox().contains(x, y))
        return false;
    if (right)
        ribbonMenu();
    else {
        ribbonDrag = true;
        SetCapture(window);
        moveRibbon(x);
    }
    return true;
}
void paintRibbon(HDC dc, const lab::Snapshot& snapshot) {
    const auto box = ribbonBox();
    const auto& slide = snapshot.blockSlide;
    round(dc, box, RGB(14, 24, 34));
    constexpr int segments = 24;
    for (int i = 0; i < segments; ++i) {
        const int start = box.x + 4 + i * (box.w - 8) / segments;
        const int end = box.x + 4 + (i + 1) * (box.w - 8) / segments;
        fill(dc, {start, box.y + 3, end - start - 2, box.h - 6},
             (i + 1.) / segments <= slide.position ? dimColor(accent, .55) : RGB(33, 50, 61));
    }
    const auto fillText =
        ribbonLearn ? L"MIDI LEARN" : number(int(std::lround(slide.position * 100.))) + L" %";
    text(dc, box, fillText, 10, ink, FW_SEMIBOLD, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    for (int end = 0; end < 2; ++end)
        button(dc, ribbonSceneBox(end), L"BLOC " + std::wstring(1, wchar_t(L'A' + slide.blocks[end])),
               slide.enabled);
}
