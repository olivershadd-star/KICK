// SPDX-License-Identifier: AGPL-3.0-or-later
// Écran MIDI CONTROL (affichage et réglage des assignations MIDI).
// Fichier inclus dans la classe App de windows.cpp (fonctions membres uniquement).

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

void moveMidiControlMenu(int dx, const lab::DisplayModule& module) {
    auto& binding = surface.displays[surface.focusedDisplay];
    binding.page = std::clamp(binding.page + (dx > 0 ? 1 : -1), 0,
                              midiControlPages(module == lab::DisplayModule::LpdMidiControl) - 1);
    return;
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
