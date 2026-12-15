// SPDX-License-Identifier: AGPL-3.0-or-later
static constexpr std::array<const wchar_t*, 8> lpdPageNames{
    L"Mix 1–8",         L"Mix 9–16",        L"FX Pad 1–2",       L"FX Pad 3–4",
    L"Macros libres 1", L"Macros libres 2", L"Master EQ / Gain", L"Master Dynamique"};
static constexpr std::array<const wchar_t*, int(lab::MasterControl::Count)> masterControlLabels{
    L"Gain d'entrée", L"Graves · 120 Hz", L"Médiums", L"Fréquence médiums", L"Aigus · 8 kHz",
    L"Seuil",         L"Ratio",           L"Attaque", L"Relâchement",       L"Gain du limiteur",
    L"Plafond",       L"Relâchement"};
static constexpr std::array<const wchar_t*, 4> masterStageLabels{L"Gain d'entrée", L"EQ", L"Compresseur",
                                                                 L"Limiteur"};

int lpdMasterControl(int page, int knob) const {
    if (page == 6)
        return knob < 5 ? knob : -1;
    return knob < 7 ? 5 + knob : -1;
}

lab::QLinkTarget lpdPageTarget(const lab::Snapshot& snapshot, int page, int knob) const {
    using Parameter = lab::QLinkParameter;
    if (page < 2)
        return {Parameter::TrackLevel, page * 8 + knob};
    if (page < 4) {
        const int slot = (page - 2) * 2 + knob / 4, parameter = knob % 4;
        const auto effect = snapshot.edits[selected].inserts[slot].effect;
        if (parameter < lab::insertParameterCount(effect))
            return {Parameter::Insert, selected, slot, parameter, effect};
        return {};
    }
    const auto& target = snapshot.performanceMacros[(page - 4) * 8 + knob];
    if (page != 4 || target.parameter != Parameter::None)
        return target;
    const auto& legacy = legacyMacroTargets[knob];
    return effectMacroTarget(snapshot, legacy.pad, legacy.slot, legacy.parameter);
}

lab::QLinkTarget effectMacroTarget(const lab::Snapshot& snapshot, int pad, int slot, int parameter) const {
    if (pad < 0 || pad >= lab::Pads || slot < 0 || slot >= lab::InsertSlots || parameter < 0)
        return {};
    const auto effect = snapshot.edits[pad].inserts[slot].effect;
    if (parameter >= lab::insertParameterCount(effect))
        return {};
    return {lab::QLinkParameter::Insert, pad, slot, parameter, effect};
}

bool setLpdMacroTarget(const lab::Snapshot& snapshot, int knob, const lab::QLinkTarget& target) {
    if (lpdPage < 4 || lpdPage > 5)
        return false;
    if (!engine.setPerformanceMacroTarget((lpdPage - 4) * 8 + knob, target, snapshot.program))
        return false;
    selectedMacro = knob;
    markProjectDirty();
    paintSnapshotDirty = true;
    status = L"M" + number(knob + 1) + L" · " + qLinkName(target);
    if (lpdPage == 4 && target.parameter == lab::QLinkParameter::None && legacyMacroTargets[knob].pad >= 0) {
        legacyMacroTargets[knob] = {};
        if (!saveLpdProfile())
            status += L" · profil LPD8 non enregistré";
    }
    return true;
}

double lpdPageValue(const lab::Snapshot& snapshot, int page, int knob) const {
    if (page < 6)
        return lab::qLinkValue(snapshot, lpdPageTarget(snapshot, page, knob));
    const int control = lpdMasterControl(page, knob);
    return control < 0 ? -1. : snapshot.masterFx.values[control];
}

double lpdKnobValue(const lab::Snapshot& snapshot, int knob) const {
    const double value = lpdPageValue(snapshot, lpdPage, knob);
    return value >= 0 ? value : lpdKnobPositions[knob];
}

std::wstring lpdValueText(int knob, double value) const {
    if (value < 0)
        return L"—";
    if (lpdPage < 6)
        return number(int(std::lround(100. * value))) + L" %";
    const auto control = lab::MasterControl(lpdMasterControl(lpdPage, knob));
    const double units = lab::masterControlUnits(control, value);
    switch (control) {
        case lab::MasterControl::MidFrequency:
            return number(int(std::lround(units))) + L" Hz";
        case lab::MasterControl::Attack:
        case lab::MasterControl::Release:
        case lab::MasterControl::LimiterRelease:
            return decimal(units, 1) + L" ms";
        case lab::MasterControl::Ratio:
            return decimal(units, 1) + L" : 1";
        case lab::MasterControl::Ceiling:
            return decimal(units, 1) + L" dBFS";
        default:
            return decimal(units, 1) + L" dB";
    }
}

void selectLpdPage(int page) {
    lpdPage = page;
}

void openLpdPage(int page) {
    if (page < 0 || page >= 8)
        return;
    selectLpdPage(page);
    for (int display = 0; display < 2; ++display)
        surface.bindDisplay(display, lab::DisplayModule::LpdPage, 0, 0, display);
    status = L"LPD8 · " + std::wstring(lpdPageNames[page]);
}

void setLpdPageControl(const lab::Snapshot& snapshot, int knob, double value) {
    value = std::clamp(value, 0., 1.);
    selectedMacro = knob;
    lpdKnobPositions[knob] = value;
    paintSnapshotDirty = true;
    using Parameter = lab::QLinkParameter;
    if (lpdPage < 2) {
        const int track = lpdPage * 8 + knob;
        engine.setTrackLevel(track, value);
        if (automationWrite) {
            const int step = snapshot.playing
                                 ? snapshot.playBar * lab::Steps + std::max(0, snapshot.step)
                                 : snapshot.viewBar * lab::Steps + std::clamp(eventStep, 0, lab::Steps - 1);
            engine.setTrackAutomationPoint(track, step, lab::TrackAutomationParameter::Level, value);
        }
    } else if (lpdPage < 6) {
        const int index = (lpdPage - 4) * 8 + knob;
        if (lpdPage >= 4 && snapshot.performanceMacros[index].parameter != Parameter::None) {
            if (!engine.setPerformanceMacro(index, value, false,
                                            automationWrite ? std::clamp(eventStep, 0, lab::Steps - 1) : -1))
                return;
        } else {
            const auto target = lpdPageTarget(snapshot, lpdPage, knob);
            if (target.parameter != Parameter::Insert)
                return;
            engine.setInsertParameter(target.pad, target.slot, target.control, value);
            writeEffectAutomationPoint(target.pad, target.slot, target.control, value);
        }
    } else {
        const int control = lpdMasterControl(lpdPage, knob);
        if (control < 0)
            return;
        engine.setMasterControl(lab::MasterControl(control), value);
    }
    markProjectDirty();
}

void moveLpdPageControl(int knob, double change) {
    const auto snapshot = engine.snapshot();
    setLpdPageControl(snapshot, knob, lpdKnobValue(snapshot, knob) + change);
}

void receiveLpdKnob(int knob, int data) {
    setLpdPageControl(engine.snapshot(), knob,
                      lpdPage < 2 ? std::round(data * 100. / 127.) / 100. : data / 127.);
}

void clearMidiLearn() {
    lpdLearnKnob = lpdLearnPad = lpdLearnPage = -1;
    midiLearnTarget = midiLearnPad = midiLearnCommand = -1;
    ribbonLearn = false;
}

void startLpdNoteLearn(int pad) {
    clearMidiLearn();
    lpdLearnPad = pad;
    status = L"LPD8 · mode Note, frappe le pad pour le bloc " + std::wstring(1, wchar_t(L'A' + pad)) + L".";
}

void startLpdPageLearn(int page, bool toggle) {
    clearMidiLearn();
    lpdLearnPage = page;
    lpdLearnToggle = toggle;
    status = L"LPD8 · mode CC, frappe le pad pour " + std::wstring(lpdPageNames[page]) + L".";
}

void chooseLpdPageLearn(int page) {
    HMENU menu = CreatePopupMenu();
    if (!menu)
        return;
    AppendMenuW(menu, MF_STRING, 1, L"Apprendre le CC · appui / relâchement");
    AppendMenuW(menu, MF_STRING, 2, L"Apprendre le CC · bouton 0 / 127 alterné");
    POINT point{};
    GetCursorPos(&point);
    const UINT choice =
        TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, point.x, point.y, 0, window, nullptr);
    DestroyMenu(menu);
    if (choice)
        startLpdPageLearn(page, choice == 2);
}

std::wstring activeLpdPortName() const {
    const auto port = std::find_if(midiPorts.begin(), midiPorts.end(), [](const auto& input) {
        return input.handle && input.role == MidiRole::Extension;
    });
    return port == midiPorts.end() ? std::wstring{} : port->name;
}

Box lpdMidiBindingBox(int display, int index) const {
    auto box = surfaceMidiBindingBox(display, index / 2);
    box.w = (box.w - 10) / 2;
    box.x += (index % 2) * (box.w + 10);
    return box;
}

void lpdMidiBindingMenu(int page, int index) {
    HMENU menu = CreatePopupMenu();
    if (!menu)
        return;
    AppendMenuW(menu, MF_STRING, 1, L"Effacer l'assignation");
    const bool toggled =
        lpdPages[index].buttonMode == lab::MidiButtonMode::Toggle && lpdPages[index].number >= 0;
    if (page == 1) {
        AppendMenuW(menu, MF_STRING | (toggled ? 0 : MF_CHECKED), 2, L"Appui / relâchement");
        AppendMenuW(menu, MF_STRING | (toggled ? MF_CHECKED : 0), 3, L"Appuis 0 / 127 alternés");
    }
    POINT point{};
    GetCursorPos(&point);
    const auto choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, point.x, point.y,
                                       0, window, nullptr);
    DestroyMenu(menu);
    if (!choice)
        return;
    clearMidiLearn();
    if (choice == 1) {
        if (page == 0)
            lpdPads[index] = {};
        else if (page == 1)
            lpdPages[index] = {};
        else
            lpdKnobs[index] = {};
    } else if (lpdPages[index].number < 0) {
        startLpdPageLearn(index, choice == 3);
        return;
    } else {
        auto& binding = lpdPages[index];
        binding.buttonMode = choice == 3 ? lab::MidiButtonMode::Toggle : lab::MidiButtonMode::Momentary;
        binding.lastValue = -1;
    }
    status = saveLpdProfile() ? L"Profil LPD8 sauvegardé." : L"Impossible de sauvegarder le profil LPD8.";
}

void clickLpdMidiBinding(int display, int page, int x, int y, bool right) {
    for (int index = 0; index < 8; ++index) {
        if (!lpdMidiBindingBox(display, index).contains(x, y))
            continue;
        if (right)
            lpdMidiBindingMenu(page, index);
        else if (page == 0)
            startLpdNoteLearn(index);
        else if (page == 1)
            startLpdPageLearn(index, lpdPages[index].number >= 0 &&
                                         lpdPages[index].buttonMode == lab::MidiButtonMode::Toggle);
        else
            startMacroLearn(index);
        return;
    }
}

void paintLpdMidiBindings(HDC dc, int display, int page, const lab::Snapshot&) {
    const auto box = surfaceDisplayBox(display);
    const int learning = page == 0 ? lpdLearnPad : page == 1 ? lpdLearnPage : lpdLearnKnob;
    constexpr std::array<const wchar_t*, 3> descriptions{L"NOTE · Sélection des blocs",
                                                         L"CC · Sélection des pages", L"CC · Potards M1–M8"};
    std::wstring hint = descriptions[page];
    if (learning >= 0)
        hint = status;
    else if (page == 2)
        hint = L"CC · M1–M8 · Cibles dans MACROS ou par clic droit sur un potard";
    text(dc, {box.x + 14, box.y + 114, box.w - 28, 22}, hint, 10, learning >= 0 ? RGB(241, 184, 88) : ink,
         FW_SEMIBOLD);
    for (int index = 0; index < 8; ++index) {
        const auto row = lpdMidiBindingBox(display, index);
        const bool armed = learning == index;
        round(dc, row, armed ? RGB(64, 49, 25) : RGB(18, 31, 35), armed ? RGB(241, 184, 88) : line);
        std::wstring label =
            page == 2 ? L"M" + number(index + 1) : L"Pad " + std::wstring(1, wchar_t(L'A' + index));
        if (page == 1)
            label += L" · " + std::wstring(lpdPageNames[index]);
        const int channel = page == 0   ? lpdPads[index].channel
                            : page == 1 ? lpdPages[index].channel
                                        : lpdKnobs[index].channel;
        const int value = page == 0   ? lpdPads[index].note
                          : page == 1 ? lpdPages[index].number
                                      : lpdKnobs[index].cc;
        std::wstring mapping = L"Non assigné";
        if (value >= 0)
            mapping = (page == 0 ? L"Note " : L"CC ") + number(value) + L" · ch " + number(channel + 1);
        if (page == 1 && value >= 0 && lpdPages[index].buttonMode == lab::MidiButtonMode::Toggle)
            mapping += L" · Alt.";
        text(dc, {row.x + 8, row.y, 156, row.h}, label, 9, armed ? RGB(241, 184, 88) : accent, FW_SEMIBOLD);
        text(dc, {row.x + 157, row.y, row.w - 164, row.h}, mapping, 9, value < 0 ? muted : ink, FW_NORMAL,
             DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
}

Box masterFxToggleBox(int display) const {
    const auto box = surfaceDisplayBox(display);
    return {box.x + 14, box.y + 258, 140, 26};
}

void paintLpdPage(HDC dc, int display, const lab::Snapshot& snapshot) {
    const auto box = surfaceDisplayBox(display);
    text(dc, {box.x + 14, box.y + 8, box.w - 28, 28}, L"LPD8 · " + std::wstring(lpdPageNames[lpdPage]), 14,
         accent, FW_SEMIBOLD);
    for (int row = 0; row < 4; ++row) {
        const int knob = display * 4 + row;
        const auto item = surfaceMixerTrackBox(display, row);
        const double value = lpdPageValue(snapshot, lpdPage, knob);
        std::wstring name;
        if (lpdPage < 6)
            name = qLinkName(lpdPageTarget(snapshot, lpdPage, knob));
        else {
            const int control = lpdMasterControl(lpdPage, knob);
            name = control >= 0 ? masterControlLabels[control] : L"—";
        }
        round(dc, item, RGB(18, 31, 35));
        text(dc, {item.x + 8, item.y, 42, item.h}, L"M" + number(knob + 1), 10, accent, FW_SEMIBOLD);
        text(dc, {item.x + 56, item.y, item.w - 176, item.h}, name, 11, ink);
        text(dc, {item.x + item.w - 100, item.y, 90, item.h}, lpdValueText(knob, value), 11, accent,
             FW_NORMAL, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }
    if (lpdPage >= 6) {
        const int stage = (lpdPage - 6) * 2 + display;
        button(dc, masterFxToggleBox(display), masterStageLabels[stage], snapshot.masterFx.enabled[stage]);
        if (lpdPage == 7) {
            const float reduction =
                display ? snapshot.masterLimiterReductionDb : snapshot.compressorReductionDb;
            text(dc, {box.x + 169, box.y + 258, 210, 26}, L"Réduction " + decimal(reduction, 1) + L" dB", 11,
                 accent);
        }
    } else if (lpdPage >= 4) {
        text(dc, {box.x + 14, box.y + 258, box.w - 28, 24},
             L"Clic droit sur M1–M8 ou une ligne pour choisir sa cible.", 10, muted);
    }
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
