// SPDX-License-Identifier: AGPL-3.0-or-later
// Macros M1–M8, Macro Motion et Q-Links personnalisés.
// Fichier inclus dans la classe App de windows.cpp (fonctions membres uniquement).

bool useCustomQLinks(int display) {
    const auto module = surface.displays[display].module;
    if (module == lab::DisplayModule::LpdPage || module == lab::DisplayModule::Volume)
        return false;
    return module == lab::DisplayModule::QLinks || engine.customQLinksEnabled();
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

Box brandMacroBox(int macro) const {
    return {1427 + (macro % 2) * 76, 340 + (macro / 2) * 67, 66, 58};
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

void turnMacroMotionKnob(int display, int knob, int delta) {
    if (display == 0)
        setMacroMotionRatio(knob, macroMotionRatio(engine.snapshot().macroMotion[motionIndex()], knob) +
                                      delta * (knob == 0 ? .25 : .01));
    return;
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
