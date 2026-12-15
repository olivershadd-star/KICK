// SPDX-License-Identifier: AGPL-3.0-or-later
// MIDI · Akai LPD8 : profil, pads, potentiomètres et pages LPD8.
// Fichier inclus dans la classe App de windows.cpp (fonctions membres uniquement).

bool writeLpdProfile(const std::filesystem::path& destination) {
    std::error_code error;
    std::filesystem::create_directories(destination.parent_path(), error);
    if (error)
        return false;
    const auto temporary = lab::midi_files::sidecar(destination, L".tmp");
    std::ofstream file(temporary.u8string(), std::ios::trunc);
    if (!file)
        return false;
    file << std::setprecision(17) << "KICKLPD8 2\n";
    for (int i = 0; i < 8; ++i)
        file << "P " << i << ' ' << lpdPads[i].channel << ' ' << lpdPads[i].note << '\n';
    for (int i = 0; i < 8; ++i)
        file << "K " << i << ' ' << lpdKnobs[i].channel << ' ' << lpdKnobs[i].cc << ' '
             << legacyMacroTargets[i].pad << ' ' << legacyMacroTargets[i].slot << ' '
             << legacyMacroTargets[i].parameter << ' ' << legacyMacroTargets[i].value << '\n';
    for (int i = 0; i < 8; ++i)
        file << "C " << i << ' ' << lpdPages[i].channel << ' ' << lpdPages[i].number << ' '
             << int(lpdPages[i].buttonMode) << '\n';
    file.close();
    return file && lab::midi_files::install(temporary, destination);
}

bool saveLpdProfile() {
    const bool portable = writeLpdProfile(lpdProfile);
    const bool persistent = lpdProfile == lpdBackupProfile ? portable : writeLpdProfile(lpdBackupProfile);
    if (portable || persistent)
        lpdProfileSource = portable ? lpdProfile : lpdBackupProfile;
    return portable || persistent;
}

bool loadLpdProfileFile(const std::filesystem::path& source) {
    const auto contents = lab::midi_files::read(source);
    if (!lab::midi_files::hasSettings(contents))
        return false;
    std::istringstream file(contents);
    std::string signature;
    int version = 0;
    if (!(file >> signature >> version) || signature != "KICKLPD8" || (version != 1 && version != 2))
        return false;
    auto pads = lpdPads;
    auto knobs = lpdKnobs;
    auto targets = legacyMacroTargets;
    for (int expected = 0; expected < 8; ++expected) {
        char record = 0;
        int index = -1, channel = -1, note = -1;
        if (!(file >> record >> index >> channel >> note) || record != 'P' || index != expected ||
            channel < -1 || channel > 15 || note < -1 || note > 127)
            return false;
        pads[index] = {channel, note};
    }
    for (int expected = 0; expected < 8; ++expected) {
        char record = 0;
        int index = -1, channel = -1, cc = -1, pad = -1, slot = -1, parameter = -1;
        double value = .5;
        if (!(file >> record >> index >> channel >> cc >> pad >> slot >> parameter >> value) ||
            record != 'K' || index != expected || channel < -1 || channel > 15 || cc < -1 || cc > 127 ||
            pad < -1 || pad >= lab::Pads || slot < -1 || slot >= lab::InsertSlots || parameter < -1 ||
            parameter >= lab::InsertParameters || !std::isfinite(value))
            return false;
        knobs[index].channel = channel;
        knobs[index].cc = cc;
        knobs[index].mode = lab::MidiCcMode::Absolute;
        targets[index] = {pad, slot, parameter, std::clamp(value, 0., 1.)};
    }
    decltype(lpdPages) pages{};
    if (version == 2)
        for (int expected = 0; expected < 8; ++expected) {
            char record = 0;
            int index = -1, channel = -1, cc = -1, mode = 0;
            if (!(file >> record >> index >> channel >> cc >> mode) || record != 'C' || index != expected ||
                channel < -1 || channel > 15 || cc < -1 || cc > 127 || mode < 0 || mode > 1)
                return false;
            pages[index] = {lab::MidiMessageKind::ControlChange, channel, cc, lab::MidiCcMode::Absolute,
                            lab::MidiButtonMode(mode)};
        }
    lpdPads = pads;
    lpdKnobs = knobs;
    legacyMacroTargets = targets;
    lpdPages = pages;
    lpdProfileSource = source;
    return true;
}

bool loadLpdProfile() {
    // An older build can leave a complete Learn in the staging file when
    // replacing its backup fails. Only prefer valid, newer staging data.
    for (const auto& profile : {lpdProfile, lpdBackupProfile}) {
        const auto temporary = lab::midi_files::sidecar(profile, L".tmp");
        std::error_code error;
        const auto stagedAt = std::filesystem::last_write_time(temporary, error);
        if (!error) {
            const auto savedAt = std::filesystem::last_write_time(profile, error);
            if ((error || stagedAt > savedAt) && loadLpdProfileFile(temporary))
                return true;
        }
        if (loadLpdProfileFile(profile))
            return true;
    }
    const auto candidates = midiProfileCandidates(false);
    return std::any_of(candidates.begin(), candidates.end(),
                       [this](const auto& source) { return loadLpdProfileFile(source); });
}

bool midiExtensionData(int type, int channel, int data1, int data2) {
    if (lpdLearnPad >= 0 && type != 0x90)
        return false;
    if ((lpdLearnPage >= 0 || lpdLearnKnob >= 0) && type != 0xb0)
        return false;
    if (type == 0x90 && data2 > 0) {
        if (lpdLearnPad >= 0) {
            const int learned = lpdLearnPad;
            for (auto& pad : lpdPads)
                if (pad.matches(channel, data1))
                    pad = {};
            lpdPads[learned] = {channel, data1};
            lpdLearnPad = -1;
            status = saveLpdProfile()
                         ? L"LPD8 · pad Note " + std::wstring(1, wchar_t(L'A' + learned)) + L" appris."
                         : L"Impossible de sauvegarder le profil LPD8.";
            return true;
        }
        for (int i = 0; i < 8; ++i)
            if (lpdPads[i].matches(channel, data1)) {
                selectGroupBlock(i);
                return true;
            }
    }
    if (type != 0xb0)
        return false;
    const auto knobMatches = [&](const auto& binding) {
        return binding.channel == channel && binding.cc == data1;
    };
    const auto pageMatches = [&](const auto& binding) {
        return binding.channel == channel && binding.number == data1;
    };
    if (lpdLearnPage >= 0) {
        if (std::any_of(lpdKnobs.begin(), lpdKnobs.end(), knobMatches)) {
            status = L"Ce CC pilote déjà un potentiomètre du LPD8. Choisis un autre CC pour le pad.";
            return true;
        }
        const int learned = lpdLearnPage;
        auto& target = lpdPages[learned];
        const auto mode = lpdLearnToggle ? lab::MidiButtonMode::Toggle : lab::MidiButtonMode::Momentary;
        if (data2 == 0 && mode == lab::MidiButtonMode::Momentary)
            return true;
        for (int i = 0; i < 8; ++i)
            if (i != learned && pageMatches(lpdPages[i]))
                lpdPages[i] = {};
        target = {lab::MidiMessageKind::ControlChange, channel, data1,
                  lab::MidiCcMode::Absolute,           mode,    data2};
        lpdLearnPage = -1;
        selectLpdPage(learned);
        status = saveLpdProfile() ? L"LPD8 · page " + std::wstring(lpdPageNames[learned]) + L" apprise."
                                  : L"Impossible de sauvegarder le profil LPD8.";
        return true;
    }
    if (lpdLearnKnob >= 0) {
        if (std::any_of(lpdPages.begin(), lpdPages.end(), pageMatches)) {
            status = L"Ce CC sélectionne déjà une page. Choisis un autre CC pour le potentiomètre.";
            return true;
        }
        const int learned = lpdLearnKnob;
        for (auto& knob : lpdKnobs)
            if (knobMatches(knob))
                knob = {};
        lpdKnobs[learned] = {channel, data1, lab::MidiCcMode::Absolute};
        lpdKnobPositions[learned] = data2 / 127.;
        lpdLearnKnob = -1;
        status =
            saveLpdProfile() ? L"LPD8 · potentiomètre appris." : L"Impossible de sauvegarder le profil LPD8.";
        return true;
    }
    for (int i = 0; i < 8; ++i) {
        auto& page = lpdPages[i];
        if (!pageMatches(page))
            continue;
        bool pressed = false;
        if (lab::midiCommandTransition(page.buttonMode, page.lastValue, data2, pressed) &&
            (pressed || page.buttonMode == lab::MidiButtonMode::Toggle)) {
            if (surface.displays[surface.focusedDisplay].module == lab::DisplayModule::LpdMidiControl) {
                selectLpdPage(i);
                status = L"LPD8 · page " + std::wstring(lpdPageNames[i]) + L" reçue.";
            } else
                openLpdPage(i);
        }
        page.lastValue = data2;
        return true;
    }
    for (int i = 0; i < 8; ++i)
        if (knobMatches(lpdKnobs[i])) {
            receiveLpdKnob(i, data2);
            return true;
        }
    return false;
}
