// SPDX-License-Identifier: AGPL-3.0-or-later
// Tests automatiques de l’interface Windows (--smoke-test). Aucun code de production ici.
// Fichier inclus dans la classe App de windows.cpp (fonctions membres uniquement).

void smokeClick(int designX, int designY) {
    const int clientX = std::clamp(designX * std::max(1, width) / DesignWidth, 0, std::max(0, width - 1));
    const int clientY = std::clamp(designY * std::max(1, height) / DesignHeight, 0, std::max(0, height - 1));
    PostMessageW(window, WM_LBUTTONDOWN, 0, MAKELPARAM(clientX, clientY));
}

void smokeDoubleClick(int designX, int designY) {
    const int clientX = std::clamp(designX * std::max(1, width) / DesignWidth, 0, std::max(0, width - 1));
    const int clientY = std::clamp(designY * std::max(1, height) / DesignHeight, 0, std::max(0, height - 1));
    PostMessageW(window, WM_LBUTTONDBLCLK, MK_LBUTTON, MAKELPARAM(clientX, clientY));
}

void smokeTestMaschineMixerKnobs() {
    App fixture;
    fixture.midiQlinks = {};
    fixture.midiCommands = {};
    fixture.ribbonMidi = {};
    const auto send = [&](unsigned cc, unsigned value) {
        fixture.midiData(0xb0u | (cc << 8) | (value << 16));
    };
    fixture.showSurfaceMixer(0);
    for (int index = 0; index < 16; ++index) {
        const int cc = index < 8 ? 70 + index : 108 + index - 8;
        auto& binding = fixture.midiQlinks[index];
        const auto expectLevel = [&](int expected, const char* context) {
            const double level = fixture.engine.trackData(index).level;
            if (std::abs(level - expected / 100.) > 1e-8) {
                smokeTrace << "Maschine potard " << index + 1 << " · " << context << " · " << level << " vs "
                           << expected << std::endl;
                smokeFailed = true;
            }
        };
        binding = {0, cc, index % 2 ? lab::MidiCcMode::Auto : lab::MidiCcMode::Absolute};
        fixture.engine.setTrackLevel(index, .23);
        send(cc, 37);
        expectLevel(23, "first CC kept the current level");
        for (int step = 1; step <= 77; ++step) {
            send(cc, 37 + step);
            expectLevel(23 + step, "one point per clockwise CC");
        }
        for (int step = 1; step <= 100; ++step) {
            send(cc, 114 - step);
            expectLevel(100 - step, "one point per counterclockwise CC");
        }
        send(cc, 2);
        expectLevel(0, "held at the minimum");
        send(cc, 126);
        expectLevel(1, "skipped CC values did not snap or reverse");

        binding = {0, cc, lab::MidiCcMode::Auto};
        const int up = index % 2 ? 1 : 65, down = index % 2 ? 127 : 63;
        fixture.engine.setTrackLevel(index, .98);
        for (int tick = 0; tick < 4; ++tick)
            send(cc, up);
        expectLevel(100, "relative maximum");
        for (int step = 1; step <= 100; ++step) {
            send(cc, down);
            expectLevel(100 - step, "one point per relative tick");
        }
    }
    fixture.showSurfaceMixer(0);
    const auto column = fixture.trackMixerChannelBox(0, 1);
    fixture.surfaceClick(column.x + 5, column.y + 100, false);
    if (fixture.stepTrack != 1)
        smokeFailed = true;

    fixture.midiQlinks[0] = {0, 70, lab::MidiCcMode::Relative1};
    fixture.mixerParameter = 1;
    fixture.engine.setTrackPan(0, .69);
    send(70, 1);
    if (std::abs(fixture.engine.trackData(0).pan - .70) > 1e-8)
        smokeFailed = true;
    fixture.showSurfacePadMixer(0);
    fixture.engine.setPadLevel(0, .69);
    send(70, 1);
    if (std::abs(fixture.engine.padEdit(0).gain - .70) > 1e-8)
        smokeFailed = true;
    fixture.surface.bindDisplay(0, lab::DisplayModule::Sample, 0);
    send(70, 1);
    if (std::abs(fixture.engine.padEdit(0).gain - .71) > 1e-8)
        smokeFailed = true;

    fixture.midiQlinks[4] = {0, 74, lab::MidiCcMode::Auto};
    fixture.midiQlinks[5] = {0, 75, lab::MidiCcMode::Relative65};
    fixture.engine.setInsertEffect(2, 0, lab::InsertEffect::Lowpass);
    fixture.surface.bindDisplay(1, lab::DisplayModule::Inserts, 2, 0);
    const auto parameter = [&](int index) {
        return fixture.engine.padEdit(2).inserts[0].parameters[index];
    };
    fixture.engine.setInsertParameter(2, 0, 0, .69);
    for (int cc : {80, 81, 80})
        send(74, cc);
    if (std::abs(parameter(0) - .69) > 1e-8)
        smokeFailed = true;
    send(74, 81);
    if (std::abs(parameter(0) - .70) > 1e-8)
        smokeFailed = true;
    fixture.engine.setInsertParameter(2, 0, 1, .15);
    for (int position = 31; position <= 200; ++position) {
        send(75, 65);
        if (std::abs(parameter(1) - position / 200.) > 1e-8)
            smokeFailed = true;
    }
    for (int position = 199; position >= 0; --position) {
        send(75, 63);
        if (std::abs(parameter(1) - position / 200.) > 1e-8)
            smokeFailed = true;
    }
}

void smokeTestLpdMidiControl() {
    App fixture;
    fixture.lpdProfile = base / L"smoke-lpd-midi-control" / L"LPD8.kickmidi";
    fixture.lpdBackupProfile = fixture.lpdProfile;
    fixture.midiPorts[0].role = MidiRole::Surface;
    fixture.midiPorts[1].role = MidiRole::Extension;
    fixture.lpdPages = {};
    fixture.showSurfaceMidiControl(0);
    const auto akai = fixture.surfaceMidiControllerBox(0, 1);
    const auto next = fixture.surfaceMidiNextBox(0);
    const auto click = [&](Box box) {
        fixture.surfaceClick(box.x + 2, box.y + 2, false);
    };
    const auto expect = [&](bool result, const char* context) {
        if (!result) {
            smokeTrace << "LPD8: " << context << std::endl;
            smokeFailed = true;
        }
    };
    for (int index = 0; index < 8; ++index) {
        const auto pad = fixture.brandPushBox(index);
        const auto knob = fixture.brandMacroBox(index);
        const auto mapping = fixture.lpdMidiBindingBox(0, index);
        const bool right = index % 2 != 0;
        expect((pad.x > fixture.brandPushBox(0).x) == right &&
                   (knob.x > fixture.brandMacroBox(0).x) == right &&
                   (mapping.x > fixture.lpdMidiBindingBox(0, 0).x) == right &&
                   pad.y == fixture.brandPushBox(index - index % 2).y &&
                   knob.y == fixture.brandMacroBox(index - index % 2).y &&
                   (index < 2 || (pad.y > fixture.brandPushBox(index - 2).y &&
                                  knob.y > fixture.brandMacroBox(index - 2).y)) &&
                   mapping.y == fixture.surfaceMidiBindingBox(0, index / 2).y,
               "pads and knobs appear in consecutive pairs");
    }
    click(akai);
    expect(fixture.surface.displays[0].module == lab::DisplayModule::LpdMidiControl && fixture.lpdPage == 0,
           "open controller tab");
    click(fixture.lpdMidiBindingBox(0, 2));
    fixture.midiData(0x90u | (51u << 8) | (90u << 16), 0);
    expect(fixture.lpdLearnPad == 2 && fixture.lpdMessageCount == 0,
           "ignore Maschine notes during LPD8 learn");
    fixture.midiData(0x90u | (51u << 8) | (90u << 16), 1);
    expect(fixture.lpdLearnPad < 0 && fixture.lpdPads[2].matches(0, 51) && fixture.lpdMessageCount == 1,
           "learn LPD8 note");

    click(next);
    click(fixture.lpdMidiBindingBox(0, 1));
    fixture.midiData(0xb0u | (47u << 8) | (127u << 16), 1);
    expect(fixture.lpdPage == 1 && fixture.lpdPages[1].number == 47 &&
               fixture.surface.displays[0].module == lab::DisplayModule::LpdMidiControl,
           "learn LPD8 page without closing the editor");

    click(next);
    click(fixture.lpdMidiBindingBox(0, 0));
    fixture.midiData(0xb0u | (19u << 8) | (64u << 16), 0);
    expect(fixture.lpdLearnKnob == 0 && fixture.lpdKnobs[0].cc != 19, "ignore Maschine CC during LPD8 learn");
    fixture.midiData(0xb0u | (19u << 8) | (60u << 16), 1);
    expect(fixture.lpdLearnKnob < 0 && fixture.lpdKnobs[0].cc == 19 &&
               fixture.midiLastPacked == (0xb0u | (19u << 8) | (64u << 16)),
           "learn LPD8 knob and retain separate monitor");
    fixture.engine.setTrackLevel(8, .5);
    fixture.midiData(0xb0u | (19u << 8) | (64u << 16), 1);
    fixture.midiData(0xb0u | (19u << 8) | (100u << 16), 0);
    expect(std::abs(fixture.engine.snapshot().sequences[0].tracks[8].level - .5) < .001,
           "ignore identical Maschine CC while moving the mixer");
    fixture.midiData(0xb0u | (19u << 8) | (100u << 16), 1);
    expect(std::abs(fixture.engine.snapshot().sequences[0].tracks[8].level - .79) < .001,
           "apply LPD8 mixer level");
    fixture.lpdKnobs[0] = {};
    expect(fixture.loadLpdProfileFile(fixture.lpdProfile) && fixture.lpdKnobs[0].cc == 19 &&
               fixture.lpdPages[1].number == 47 && fixture.lpdPads[2].matches(0, 51),
           "reload the three LPD8 binding types");
    const auto temporary = lab::midi_files::sidecar(fixture.lpdProfile, L".tmp");
    fixture.lpdKnobs[0].cc = 21;
    if (fixture.writeLpdProfile(temporary)) {
        std::error_code error;
        const auto time = std::filesystem::last_write_time(fixture.lpdProfile, error);
        if (!error)
            std::filesystem::last_write_time(temporary, time + std::chrono::seconds(60), error);
        expect(!error && fixture.loadLpdProfile() && fixture.lpdKnobs[0].cc == 21,
               "recover a newer staged LPD8 binding");
    } else
        expect(false, "stage a newer LPD8 binding");
}

void smokeTestLpdPages() {
    App fixture;
    const auto folder = base / L"smoke-performance";
    fixture.lpdProfile = folder / L"LPD8.kickmidi";
    fixture.lpdBackupProfile = fixture.lpdProfile;
    fixture.lpdPages = {};
    fixture.lpdKnobs[0] = {0, 1, lab::MidiCcMode::Absolute};
    fixture.startLpdPageLearn(0, false);
    fixture.midiExtensionData(0xb0, 0, 40, 127);
    fixture.midiExtensionData(0xb0, 0, 40, 0);
    if (fixture.lpdPage != 0 || !fixture.loadLpdProfileFile(fixture.lpdProfile))
        smokeFailed = true;
    fixture.engine.setTrackLevel(0, .3);
    fixture.midiExtensionData(0xb0, 0, 1, 115);
    if (std::abs(fixture.engine.snapshot().sequences[0].tracks[0].level - .91) > .001)
        smokeFailed = true;
    fixture.midiExtensionData(0xb0, 0, 1, 64);
    if (std::abs(fixture.engine.snapshot().sequences[0].tracks[0].level - .5) > .001)
        smokeFailed = true;
    fixture.lpdPads[2] = {0, 38};
    fixture.midiExtensionData(0x90, 0, 38, 100);
    if (fixture.lpdPage != 0 || fixture.engine.snapshot().group != 2)
        smokeFailed = true;
    fixture.startLpdPageLearn(7, true);
    fixture.midiExtensionData(0xb0, 0, 47, 0);
    fixture.openLpdPage(1);
    fixture.midiExtensionData(0xb0, 0, 47, 127);
    if (fixture.lpdPage != 7 || fixture.engine.snapshot().group != 2)
        smokeFailed = true;
    const auto control = fixture.masterFxToggleBox(0);
    fixture.surfaceClick(control.x + 3, control.y + 3, false);
    if (!fixture.engine.snapshot().masterFx.enabled[int(lab::MasterStage::Compressor)])
        smokeFailed = true;

    fixture.midiPorts[1].role = MidiRole::Extension;
    fixture.showMacros(0);
    using Parameter = lab::QLinkParameter;
    for (int knob = 0; knob < 8; ++knob) {
        const auto box = fixture.brandMacroBox(knob);
        const int x = box.x + box.w / 2, y = box.y + box.h / 2;
        const unsigned cc = 80 + knob;
        const auto send = [&](unsigned tick) {
            fixture.midiData(0xb0u | (cc << 8) | (tick << 16), 1);
        };
        fixture.startMacroLearn(knob);
        send(30);
        if (fixture.lpdKnobs[knob].cc != int(cc))
            smokeFailed = true;
        send(100);
        const auto value = [&]() {
            return fixture.lpdKnobValue(fixture.engine.snapshot(), knob);
        };
        if (std::abs(value() - 100. / 127.) > .001)
            smokeFailed = true;
        if (!fixture.setLpdMacroTarget(fixture.engine.snapshot(), knob, {Parameter::TrackLevel, knob}))
            smokeFailed = true;
        const auto level = [&](int track) {
            return fixture.engine.snapshot()
                .sequences[fixture.engine.snapshot().sequence]
                .tracks[track]
                .level;
        };
        send(0);
        if (level(knob) != 0. || value() != 0.)
            smokeFailed = true;
        fixture.click(x, y, false);
        if (fixture.macroDrag != knob)
            smokeFailed = true;
        fixture.moveMacroDrag(y - 75);
        fixture.macroDrag = -1;
        if (std::abs(level(knob) - .25) > .001 || std::abs(value() - .25) > .001)
            smokeFailed = true;
        send(127);
        if (level(knob) != 1. || value() != 1.)
            smokeFailed = true;

        fixture.openLpdPage(5);
        if (!fixture.setLpdMacroTarget(fixture.engine.snapshot(), knob, {Parameter::TrackLevel, knob + 8}))
            smokeFailed = true;
        send(0);
        if (level(knob + 8) != 0. || level(knob) != 1.)
            smokeFailed = true;
        fixture.openLpdPage(4);
    }
    fixture.engine.setInsertEffect(0, 0, lab::InsertEffect::PurestDrive);
    fixture.legacyMacroTargets[0] = {0, 0, 0, .5};
    fixture.engine.setPerformanceMacroTarget(0, {});
    fixture.midiData(0xb0u | (80u << 8) | (64u << 16), 1);
    if (std::abs(fixture.engine.snapshot().edits[0].inserts[0].parameters[0] - 64. / 127.) > .001)
        smokeFailed = true;
}

void smokeTestMidiInputSelection() {
    static constexpr const wchar_t* names[] = {L"LPD8 MK2", L"Maschine Plus MIDI", L"Maschine Plus Virtual"};
    static std::array<bool, 3> openPorts{};
    static bool midiBusy = false, midiStartFails = false, usedWindowDelivery = false;
    App fixture;
    fixture.window = window;
    fixture.preferredMidiDevice.clear();
    fixture.midiProfileLoaded = false;
    fixture.midiDeviceSettings = base / L"smoke-midi-device.txt";
    fixture.lpdProfile = base / L"smoke-lpd.kickmidi";
    openPorts = {};
    fixture.midiInput = {[]() -> UINT { return 3; },
                         [](UINT_PTR id, LPMIDIINCAPSW caps, UINT) -> MMRESULT {
                             if (id >= std::size(names))
                                 return MMSYSERR_BADDEVICEID;
                             std::copy_n(names[id], std::wcslen(names[id]) + 1, caps->szPname);
                             return MMSYSERR_NOERROR;
                         },
                         [](LPHMIDIIN handle, UINT id, DWORD_PTR, DWORD_PTR, DWORD mode) -> MMRESULT {
                             if (id >= openPorts.size())
                                 return MMSYSERR_BADDEVICEID;
                             if (openPorts[id] || (id == 1 && midiBusy))
                                 return MMSYSERR_ALLOCATED;
                             if (id == 1 && openPorts[2])
                                 return MMSYSERR_NOMEM;
                             if (id == 2 && (openPorts[1] || mode == CALLBACK_FUNCTION))
                                 return MMSYSERR_ERROR;
                             if (id == 2 && mode == CALLBACK_WINDOW)
                                 usedWindowDelivery = true;
                             openPorts[id] = true;
                             *handle = reinterpret_cast<HMIDIIN>(UINT_PTR(id + 1));
                             return MMSYSERR_NOERROR;
                         },
                         [](HMIDIIN handle) -> MMRESULT {
                             return UINT_PTR(handle) == 2 && midiStartFails ? MMSYSERR_ERROR
                                                                            : MMSYSERR_NOERROR;
                         },
                         [](HMIDIIN) -> MMRESULT { return MMSYSERR_NOERROR; },
                         [](HMIDIIN) -> MMRESULT { return MMSYSERR_NOERROR; },
                         [](HMIDIIN handle) -> MMRESULT {
                             openPorts[UINT_PTR(handle) - 1] = false;
                             return MMSYSERR_NOERROR;
                         }};
    auto menu = fixture.createMidiInputMenu();
    if (!menu || GetMenuItemID(menu, 0) != MidiFirstDevice ||
        !(GetMenuState(menu, MidiDisableAll, MF_BYCOMMAND) & MF_GRAYED))
        smokeFailed = true;
    if (menu)
        DestroyMenu(menu);
    fixture.midiPads[0] = {0, 12};
    if (!fixture.applyMidiInputChoice(MidiFirstDevice) || !fixture.anyMidiInput())
        smokeFailed = true;
    menu = fixture.createMidiInputMenu();
    if (!menu || !(GetMenuState(menu, MidiFirstDevice, MF_BYCOMMAND) & MF_CHECKED) ||
        (GetMenuState(menu, MidiDisableAll, MF_BYCOMMAND) & (MF_CHECKED | MF_GRAYED)))
        smokeFailed = true;
    if (menu)
        DestroyMenu(menu);
    if (!fixture.applyMidiInputChoice(MidiFirstDevice + 2) || !openPorts[0] || !openPorts[2] ||
        !usedWindowDelivery)
        smokeFailed = true;
    fixture.midiWindowData(reinterpret_cast<HMIDIIN>(UINT_PTR(3)), 0x90u | (12u << 8) | (90u << 16));
    if (fixture.midiMessageCount != 1)
        smokeFailed = true;
    midiBusy = true;
    if (fixture.applyMidiInputChoice(MidiFirstDevice + 1) || !openPorts[2] ||
        fixture.status.find(L"déjà utilisé") == std::wstring::npos)
        smokeFailed = true;
    midiBusy = false;
    midiStartFails = true;
    if (fixture.applyMidiInputChoice(MidiFirstDevice + 1) || openPorts[1] || !openPorts[2])
        smokeFailed = true;
    midiStartFails = false;
    if (!fixture.applyMidiInputChoice(MidiFirstDevice + 1) || !openPorts[0] || !openPorts[1] ||
        openPorts[2] || !fixture.midiPads[0].matches(0, 12))
        smokeFailed = true;
    fixture.applyMidiInputChoice(MidiDisableAll);
    if (fixture.anyMidiInput())
        smokeFailed = true;
    fixture.preferredMidiDevice = L"Ancien port absent";
    if (!fixture.autoConnectMidi() || !openPorts[0] || openPorts[1] || !openPorts[2] ||
        fixture.preferredMidiDevice != names[2])
        smokeFailed = true;
    fixture.closeMidi();
    std::error_code error;
    std::filesystem::remove(fixture.midiDeviceSettings, error);
}

void smokeTestMidiProfileRecovery() {
    const auto root = base / L"smoke-midi-recovery";
    const auto current = root / L"KICK-new" / L"profiles";
    const auto old = root / L"KICK-old" / L"KICK-portable" / L"profiles";
    const auto backup = root / L"AppData" / L"profiles";
    App fixture;
    fixture.base = current.parent_path();
    fixture.portableMidiProfile = current / L"MaschinePlus.kickmidi";
    fixture.midiProfile = backup / L"MaschinePlus.kickmidi";
    fixture.lpdProfile = current / L"LPD8.kickmidi";
    fixture.lpdBackupProfile = backup / L"LPD8.kickmidi";
    fixture.midiPads = {};
    fixture.midiQlinks = {};
    fixture.midiCommands = {};
    if (!fixture.writeMidiProfile(fixture.portableMidiProfile)) {
        smokeFailed = true;
        return;
    }
    auto legacyEmpty = lab::midi_files::read(fixture.portableMidiProfile);
    const auto marker = legacyEmpty.find("# Saved explicitly by KICK Lab");
    if (marker == std::string::npos) {
        smokeFailed = true;
        return;
    }
    legacyEmpty.erase(marker);
    std::ofstream(fixture.portableMidiProfile.u8string(), std::ios::binary) << legacyEmpty;
    fixture.midiPads[0] = {0, 12};
    if (!fixture.writeMidiProfile(fixture.midiProfile)) {
        smokeFailed = true;
        return;
    }
    const auto validProfile = lab::midi_files::read(fixture.midiProfile);
    fixture.midiPads = {};
    if (!fixture.loadMidiProfile() || !fixture.midiPads[0].matches(0, 12) ||
        lab::midi_files::read(fixture.midiProfile) != validProfile ||
        lab::midi_files::read(fixture.portableMidiProfile) != legacyEmpty)
        smokeFailed = true;
    fixture.midiPads[0] = {0, 13};
    if (!fixture.saveMidiProfile() ||
        lab::midi_files::read(lab::midi_files::sidecar(fixture.midiProfile, L".bak")) != validProfile)
        smokeFailed = true;
    fixture.lpdPads[0] = {2, 51};
    if (!fixture.writeLpdProfile(old / L"LPD8.kickmidi")) {
        smokeFailed = true;
        return;
    }
    fixture.lpdPads[0] = {0, 36};
    if (!fixture.loadLpdProfile() || !fixture.lpdPads[0].matches(2, 51) || !fixture.saveLpdProfile() ||
        !lab::midi_files::hasSettings(lab::midi_files::read(fixture.lpdBackupProfile)))
        smokeFailed = true;
}

void smokeTestMidiAutomation() {
    using T = lab::MidiCommandTarget;
    const auto savedCommands = midiCommands;
    const auto savedQlinks = midiQlinks;
    const auto savedCount = midiMessageCount;
    const auto savedPacked = midiLastPacked;
    midiCommands = {};
    midiQlinks = {};
    const auto sendCc = [this](unsigned cc, unsigned value) {
        SendMessageW(window, MidiMessage, 0xb0u | (cc << 8) | (value << 16), -1);
    };
    automationWrite = false;
    midiCommands[int(T::Auto)] = {lab::MidiMessageKind::ControlChange, 0, 101};
    sendCc(101, 0);
    if (!automationWrite)
        smokeFailed = true;
    sendCc(101, 127);
    if (automationWrite)
        smokeFailed = true;
    using Module = lab::DisplayModule;
    surface.focusDisplay(0);
    const auto midiButtonIs = [&](T command, Module module) {
        midiCommands[int(command)] = {lab::MidiMessageKind::ControlChange, 0, 102};
        sendCc(102, 0);
        if (surface.displays[0].module != module)
            smokeFailed = true;
        midiCommands[int(command)] = {};
    };
    midiButtonIs(T::Channel, Module::MidiControl);
    midiButtonIs(T::Macro, Module::LpdPage);
    midiButtonIs(T::Volume, Module::Volume);
    const auto initialVolume = engine.snapshot().volume;
    turnSurfaceQLink(0, 0, -1);
    if (std::abs(engine.snapshot().volume - std::max(0., initialVolume - .01)) > .001)
        smokeFailed = true;
    engine.setVolume(initialVolume);
    midiButtonIs(T::Mod, Module::Sample);
    if (surface.displays[0].page != 7)
        smokeFailed = true;
    midiButtonIs(T::Scene, Module::Song);
    midiButtonIs(T::NoteRepeat, Module::NoteRepeat);
    activateSurfaceSoft(0, 3, 0);
    if (engine.snapshot().repeatDivision != 32 || !engine.snapshot().noteRepeat)
        smokeFailed = true;
    engine.setNoteRepeat(false);
    engine.setRepeatDivision(16);
    midiButtonIs(T::FixedVelocity, Module::FixedVelocity);
    activateSurfaceSoft(0, 2, 0);
    if (inputVelocity(30) != 96)
        smokeFailed = true;
    fixedVelocity = 0;
    midiButtonIs(T::Swing, Module::Swing);
    midiButtonIs(T::Variation, Module::Variation);
    const int savedMacroPage = lpdPage;
    const auto savedTarget = engine.snapshot().performanceMacros[0];
    engine.stop();
    editBlock = -1;
    engine.selectSequence(14);
    engine.clearPattern();
    selectPad(0);
    engine.setInsertEffect(0, 0, lab::InsertEffect::PurestDrive);
    selectLpdPage(4);
    if (!setLpdMacroTarget(engine.snapshot(), 0,
                           {lab::QLinkParameter::Insert, 0, 0, 0, lab::InsertEffect::PurestDrive}))
        smokeFailed = true;
    automationWrite = true;
    eventStep = 2;
    setLpdPageControl(engine.snapshot(), 0, .3);
    eventStep = 3;
    setLpdPageControl(engine.snapshot(), 0, .7);
    const auto snapshot = engine.snapshot();
    const auto& lane = snapshot.sequences[14].macroAutomation[0];
    if (lane[2] != 300 || lane[3] != 700)
        smokeFailed = true;
    engine.setPerformanceMacroTarget(0, savedTarget);
    selectLpdPage(savedMacroPage);
    automationWrite = false;
    enterStepMode();
    dispatch({lab::SurfaceAction::StepToggle, 0, 2});
    const auto step = surfaceStepCell(1, 2);
    click(step.x + 2, step.y + 2, false);
    setSurfaceQLink(1, 0, .5);
    if (engine.snapshot().sequences[14].drumEvents[0][2].velocity != 64)
        smokeFailed = true;
    engine.setInsertEffect(0, 0, lab::InsertEffect::None);
    engine.clearPattern();
    engine.selectSequence(0);
    padMode = 0;
    showSurfaceHome();
    midiCommands = savedCommands;
    midiQlinks = savedQlinks;
    midiMessageCount = savedCount;
    midiLastPacked = savedPacked;
}

void smokeTestMelodyDuration() {
    audio.stop();
    engine.stop();
    engine.selectSequence(15);
    engine.clearPattern();
    engine.setPerformanceMode(lab::PerformanceMode::Chromatic);
    engine.setMelodicSourcePad(0);
    engine.setRootNote(60);
    engine.setTempo(120);
    tab = 0;
    padMode = 1;
    sequencerView = false;
    showSurfaceHome();
    recordArmed = true;
    recordQuantize = 16;
    engine.setPlaying(true);
    float buffer[lab::Block * 2];
    const auto render = [&](int blocks) {
        for (int i = 0; i < blocks; ++i)
            engine.render(buffer);
    };

    // Use the actual Windows message paths and a simulated MPK input.
    auto& port = midiPorts.back();
    const auto savedRole = port.role;
    const auto savedCount = midiMessageCount;
    const auto savedPacked = midiLastPacked;
    port.role = MidiRole::Keyboard;
    render(1);
    SendMessageW(window, MidiMessage, 0x90 | (60 << 8) | (91 << 16), port.index);
    SendMessageW(window, MidiMessage, 0x90 | (64 << 8) | (81 << 16), port.index);
    render(24);
    SendMessageW(window, MidiMessage, 0x80 | (64 << 8), port.index);
    render(46);
    SendMessageW(window, MidiMessage, 0x90 | (60 << 8), port.index); // zero-velocity Note Off
    port.role = savedRole;
    midiMessageCount = savedCount;
    midiLastPacked = savedPacked;

    SendMessageW(window, WM_KEYDOWN, 'Z', 0);
    render(47);
    SendMessageW(window, WM_KEYUP, 'Z', 0);

    const auto pad = padBox(2);
    const auto coordinates =
        MAKELPARAM((pad.x + pad.w / 2) * width / DesignWidth, (pad.y + pad.h / 2) * height / DesignHeight);
    SendMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, coordinates);
    render(70);
    SendMessageW(window, WM_LBUTTONUP, 0, coordinates);
    const auto state = engine.snapshot();
    const auto& sequence = state.sequences[15];
    const auto* harmony = sequence.melodyEvent(0, 64);
    if (sequence.melody[0] != 60 || sequence.melodyEvents[0].length != 3 ||
        sequence.melodyEvents[0].velocity != 91 || !harmony || harmony->length != 1 ||
        harmony->velocity != 81 || sequence.melody[3] != 61 || sequence.melodyEvents[3].length != 2 ||
        sequence.melody[5] != 62 || sequence.melodyEvents[5].length != 3) {
        for (int step = 0; step < lab::Steps; ++step)
            sequence.forMelodyNotes(step, [&](int note, const lab::StepEvent& event) {
                smokeTrace << "Recorded note " << note << " at step " << step << ", length " << event.length
                           << ", velocity " << event.velocity << std::endl;
            });
        smokeFailed = true;
    }
    engine.stop();
    recordArmed = false;
}

void smokeTestKeygroup() {
    showSurfacePrograms();
    const auto create = surfaceSoftButtonBox(1, 3);
    click(create.x + create.w / 2, create.y + create.h / 2, false);
    auto state = engine.snapshot();
    if (!state.programs[state.program].keyZones || padMode != 1 ||
        surface.displays[0].module != lab::DisplayModule::Keygroups ||
        surface.displays[1].module != lab::DisplayModule::Sample) {
        smokeFailed = true;
        return;
    }
    const auto browserLoad = [&] {
        activateSurfaceSoft(0, 1);
        refreshBrowserTree(library / L"DoubleClick");
        activateSurfaceSoft(1, 2);
        closeSurfaceModule();
    };
    browserLoad();
    dispatch({lab::SurfaceAction::QLinkSet, 3, 63, 0});
    const auto secondZone = surfaceDisplayItemBox(0, 1);
    click(secondZone.x + secondZone.w / 2, secondZone.y + secondZone.h / 2, false);
    if (selected != 1 || surface.displays[1].pad != 1)
        smokeFailed = true;
    browserLoad();
    dispatch({lab::SurfaceAction::QLinkSet, 1, 64, 0});
    dispatch({lab::SurfaceAction::QLinkSet, 2, 64, 0});
    state = engine.snapshot();
    if (state.paths[0].empty() || state.paths[1].empty() || state.keyZones[0].high != 63 ||
        state.keyZones[1].root != 64 || state.keyZones[1].low != 64)
        smokeFailed = true;

    const auto savedCommands = midiCommands;
    const auto savedPad = midiPads[padGroup * lab::SurfacePads];
    auto& port = midiPorts.back();
    const auto savedRole = port.role;
    midiCommands = {};
    midiPads[padGroup * lab::SurfacePads] = {0, 12};
    port.role = MidiRole::Keyboard;
    recordArmed = true;
    engine.setPlaying(true);
    float buffer[lab::Block * 2]{};
    engine.render(buffer);
    midiData(0x90 | (12 << 8) | (96 << 16));
    SendMessageW(window, MidiMessage, 0x90 | (64 << 8) | (84 << 16), port.index);
    engine.render(buffer);
    state = engine.snapshot();
    if (!state.active[0] || !state.active[1] || !state.sequences[state.sequence].melodyEvent(0, 60) ||
        !state.sequences[state.sequence].melodyEvent(0, 64))
        smokeFailed = true;
    midiData(0x80 | (12 << 8));
    SendMessageW(window, MidiMessage, 0x80 | (64 << 8), port.index);
    engine.stop();
    recordArmed = false;
    port.role = savedRole;
    midiPads[padGroup * lab::SurfacePads] = savedPad;
    midiCommands = savedCommands;
}

void smokeTestProgression() {
    engine.stop();
    engine.clearPattern();
    showSurfaceHome();
    const auto chords = modeBox(2);
    click(chords.x + chords.w / 2, chords.y + chords.h / 2, false);
    if (padMode != 2 || surface.displays[0].module != lab::DisplayModule::Chords) {
        smokeFailed = true;
        return;
    }
    const auto progression = surfaceSoftButtonBox(0, 2);
    click(progression.x + progression.w / 2, progression.y + progression.h / 2, false);
    dispatch({lab::SurfaceAction::QLinkSet, 3, 127, 0});
    auto state = engine.snapshot();
    const int index = state.sequence;
    if (state.sequences[index].chords.bank != lab::ChordBank::Progressions ||
        !state.sequences[index].chords.sevenths) {
        smokeFailed = true;
        return;
    }
    const auto savedMappings = midiPads;
    const auto savedCommands = midiCommands;
    midiCommands = {};
    midiPads = {};
    midiPads[padGroup * lab::SurfacePads] = {0, 12};
    recordArmed = true;
    engine.setPlaying(true);
    float buffer[lab::Block * 2]{};
    engine.render(buffer);
    midiData(0x90 | (12 << 8) | (93 << 16));
    for (int i = 0; i < 47; ++i)
        engine.render(buffer);
    midiData(0x80 | (12 << 8));
    SendMessageW(window, WM_KEYDOWN, 'Z', 0);
    engine.render(buffer);
    SendMessageW(window, WM_KEYUP, 'Z', 0);
    engine.stop();
    recordArmed = false;
    midiPads = savedMappings;
    midiCommands = savedCommands;
    state = engine.snapshot();
    const auto& sequence = state.sequences[index];
    for (int note : {60, 64, 67, 71}) {
        const auto* event = sequence.melodyEvent(0, note);
        if (!event || event->length != 2 || event->velocity != 93)
            smokeFailed = true;
    }
    for (int note : {67, 71, 74, 77})
        if (!sequence.melodyEvent(2, note))
            smokeFailed = true;
}

void smokeTestExternalBrowser() {
    App fixture;
    const auto directory = base / L"demo-kit";
    fixture.libraryRoots[1] = directory;
    fixture.showSurfaceBrowser(0);
    fixture.activateSurfaceSoft(0, 1);
    if (fixture.libraryPage != 1 || fixture.browsers[0].directory != directory ||
        fixture.browsers[1].entries.size() != 16)
        smokeFailed = true;
    fixture.selectPad(3);
    fixture.moveSurfaceMenu(1, 0);
    fixture.loadSurfaceBrowserSelection(1);
    const auto loaded = std::filesystem::u8path(fixture.engine.snapshot().paths[3]);
    if (loaded.parent_path() != directory || loaded.filename() != L"01-Kick.wav")
        smokeFailed = true;
    fixture.moveSurfaceMenu(-1, 0);
    if (fixture.surface.focusedDisplay != 0)
        smokeFailed = true;
    fixture.showSurfaceBrowser(1);
    if (fixture.libraryPage != 0 || fixture.surface.focusedDisplay != 0)
        smokeFailed = true;
}

void smokeTestBrowserPreview() {
    App fixture;
    const auto directory = base / L"smoke-preview";
    std::filesystem::create_directories(directory);
    const auto kick = directory / L"A - Kick.wav", snare = directory / L"B - Snare.wav";
    std::filesystem::copy_file(base / L"demo-kit" / L"01-Kick.wav", kick,
                               std::filesystem::copy_options::overwrite_existing);
    std::filesystem::copy_file(base / L"demo-kit" / L"02-Snare.wav", snare,
                               std::filesystem::copy_options::overwrite_existing);
    const auto broken = directory / L"C - Broken.wav";
    std::ofstream(broken.u8string()) << "Not a WAV";
    const auto expect = [&](bool ok, const char* context) {
        if (!ok) {
            smokeTrace << "Browser preview: " << context << std::endl;
            smokeFailed = true;
        }
    };
    const auto finish = [&]() {
        // At most an obsolete selection and the latest queued selection.
        for (int i = 0; i < 2 && fixture.browserPreview.valid(); ++i) {
            if (fixture.browserPreview.wait_for(std::chrono::seconds(1)) != std::future_status::ready) {
                expect(false, "worker did not finish in time");
                return;
            }
            fixture.pollBrowserPreview();
        }
    };
    const auto audio = [&]() {
        std::array<float, lab::Block * 2> output{};
        fixture.engine.render(output.data());
        return output;
    };
    const auto expectWave = [&](const std::filesystem::path& path, const char* context) {
        lab::Engine reference;
        std::string error;
        std::array<float, lab::Block * 2> expected{};
        reference.render(expected.data());
        expect(reference.preview(path.u8string(), error), "reference WAV did not decode");
        reference.render(expected.data());
        const auto heard = audio();
        float peak = 0, expectedPeak = 0, difference = 0;
        for (size_t i = 0; i < heard.size(); ++i) {
            peak = std::max(peak, std::abs(heard[i]));
            expectedPeak = std::max(expectedPeak, std::abs(expected[i]));
            difference = std::max(difference, std::abs(heard[i] - expected[i]));
        }
        const bool matches = peak > 1e-5f && difference < 1e-6f;
        if (!matches)
            smokeTrace << "Actual peak " << peak << ", expected " << expectedPeak << ", difference "
                       << difference << std::endl;
        expect(matches, context);
    };
    const auto expectSilence = [&](const char* context) {
        const auto heard = audio();
        expect(std::none_of(heard.begin(), heard.end(), [](float v) { return std::abs(v) > 1e-6f; }),
               context);
    };
    audio();
    fixture.libraryRoots[0] = directory;
    fixture.showSurfaceBrowser(0);
    fixture.moveSurfaceMenu(1, 0);
    finish();
    expectWave(kick, "AUTO must audition the first WAV when entering screen B");

    const auto first = fixture.surfaceBrowserFileBox(1, 0);
    fixture.surfaceClick(first.x + 4, first.y + 4, false);
    fixture.surfaceWheel(first.x + 4, first.y + 4, -WHEEL_DELTA);
    finish();
    expectWave(snare, "wheel movement must replace an obsolete click preview");
    fixture.surfaceClick(first.x + 4, first.y + 4, false);
    finish();
    expectWave(kick, "single click must audition without loading the pad");

    const auto rotate = int(lab::MidiCommandTarget::Turn);
    fixture.midiCommands[rotate] = {lab::MidiMessageKind::ControlChange, 0, 8, lab::MidiCcMode::Absolute};
    fixture.midiData(0xb0u | (8u << 8) | (35u << 16));
    fixture.midiData(0xb0u | (8u << 8) | (36u << 16));
    finish();
    expectWave(snare, "4D encoder must audition the newly selected WAV");
    fixture.midiData(0xb0u | (8u << 8) | (37u << 16));
    finish();
    expectSilence("broken selection must stop the previous sample");
    expect(!fixture.browsers[1].previewError.empty(), "decode failure must be visible");

    const auto mode = fixture.surfaceBrowserModeBox(1);
    fixture.surfaceClick(mode.x + 4, mode.y + 4, false); // AUTO -> MAN
    fixture.surfaceClick(first.x + 4, first.y + 4, false);
    finish();
    expectSilence("MAN must wait for Écouter");
    fixture.activateSurfaceSoft(1, 1);
    finish();
    expectWave(kick, "Écouter must preview in MAN");
    const auto listen = fixture.surfaceBrowserAuditionBox(1);
    fixture.surfaceClick(listen.x + 4, listen.y + 4, false);
    fixture.surfaceClick(mode.x + 4, mode.y + 4, false); // MAN -> OFF while decoding
    fixture.activateSurfaceSoft(1, 1);
    finish();
    expectSilence("OFF must cancel unfinished previews and block manual audition");
    expect(fixture.engine.snapshot().paths[0].empty(), "preview changed the pad sample");
}

void smokeTestLibraryManagement() {
    const auto files = lab::SampleLibrary(library);
    const auto folder = files.createFolder(library, L"Library smoke " + std::to_wstring(GetTickCount64()));
    const auto source = files.copyWave(base / L"demo-kit" / L"13-Bass-C.wav", folder);
    editBlock = -1;
    showSurfaceBrowser(0);
    refreshBrowserTree(folder);
    focusBrowserFiles();
    loadSurfaceBrowserSelection(1);
    if (engine.snapshot().paths[selected] != source.u8string())
        smokeFailed = true;
    const auto renamed = folder / L"Bass édition.wav";
    finishBrowserPreviewRead();
    files.move(source, renamed, false);
    libraryMoved(1, source, renamed, false, true);
    if (browsers[1].entries.size() != 1 || browsers[1].entries.front().path != renamed ||
        engine.snapshot().paths[selected] != renamed.u8string())
        smokeFailed = true;
    finishBrowserPreviewRead();
    const auto removed = files.trashWave(renamed);
    libraryMoved(1, renamed, removed, false, false);
    if (!browsers[1].entries.empty() || engine.snapshot().paths[selected] != removed.u8string())
        smokeFailed = true;
    auto restore = lab::SampleLibrary(library);
    const auto restored = restore.restoreLastWave();
    if (restored.second != renamed) {
        smokeFailed = true;
        return;
    }
    libraryMoved(1, restored.first, restored.second, false, true);
    if (browsers[1].entries.size() != 1 || engine.snapshot().paths[selected] != renamed.u8string())
        smokeFailed = true;
}

void smokeTestCustomQLinks() {
    showSurfaceHome();
    selectSurfaceMenu(14);
    activateSurfaceMenu();
    if (surface.displays[0].module != lab::DisplayModule::QLinks ||
        surface.displays[1].module != lab::DisplayModule::QLinks ||
        !engine.setQLinkTarget(8, {lab::QLinkParameter::Master})) {
        smokeFailed = true;
        return;
    }
    activateSurfaceSoft(0, 1);
    engine.setVolume(.6);
    const auto savedCommands = midiCommands;
    const auto savedKnobs = midiQlinks;
    midiCommands = {};
    midiQlinks = {};
    midiQlinks[8] = {0, 119, lab::MidiCcMode::Relative1};
    showSurfaceHome();
    SendMessageW(window, MidiMessage, 0xb0u | (119u << 8) | (1u << 16), -1);
    auto state = std::make_unique<lab::Snapshot>();
    engine.snapshotInto(*state);
    if (qLinkBank != 1 || std::abs(state->volume - .61) > .00001)
        smokeFailed = true;
    showQLinks();
    activateSurfaceSoft(0, 0);
    if (engine.customQLinksEnabled())
        smokeFailed = true;
    engine.setQLinkTarget(8, {});
    midiQlinks = savedKnobs;
    midiCommands = savedCommands;
}

void smokeTestTimingAndRouting() {
    tab = 0;
    surface.shift = true;
    const auto scene = sideCommandBox(1);
    click(scene.x + scene.w / 2, scene.y + scene.h / 2, false);
    surface.shift = false;
    if (surface.displays[0].module != lab::DisplayModule::Routing ||
        surface.displays[1].module != lab::DisplayModule::Routing) {
        smokeFailed = true;
        return;
    }
    selectTrack(0);
    setRoutingRatio(0, 0, .4);
    engine.setPerformanceMode(lab::PerformanceMode::Drum);
    showSurfaceEvents(0);
    activateSurfaceSoft(0, 3);
    setSurfaceEventRatio(0, 3, .25);
    auto state = std::make_unique<lab::Snapshot>();
    engine.snapshotInto(*state);
    const auto& sequence = state->sequences[state->sequence];
    if (sequence.tracks[0].sends[0] != .4 ||
        sequence.drumEvents[0][state->viewBar * lab::Steps + eventStep].timingOffset != -25)
        smokeFailed = true;
}

void smokeTestMelodyTracksAndReturnChain() {
    showSurfaceRouting();
    engine.setViewBar(0);
    const auto notes = routingNotesBox();
    selectTrack(0);
    click(notes.x + notes.w / 2, notes.y + notes.h / 2, false);
    if (!engine.insertStepEvent(60, 0, true))
        smokeFailed = true;
    selectTrack(1);
    click(notes.x + notes.w / 2, notes.y + notes.h / 2, false);
    if (!engine.insertStepEvent(64, 0, true))
        smokeFailed = true;

    routingBus = 0;
    engine.setReturnEffect(0, lab::InsertEffect::PurestGain, 3);
    const auto slot = returnInsertBox(3);
    click(slot.x + slot.w / 2, slot.y + slot.h / 2, true);
    auto state = std::make_unique<lab::Snapshot>();
    engine.snapshotInto(*state);
    const auto& sequence = state->sequences[state->sequence];
    const auto* first = sequence.melodyLane(0);
    const auto* second = sequence.melodyLane(1);
    if (sequence.editMelodyTrack != 1 || !first || !second || !first->melodyEvent(0, 60) ||
        !second->melodyEvent(0, 64) || routingSlot != 3 || !state->returns[0].inserts[3].bypass)
        smokeFailed = true;
}

void smokeTestPerformanceSettings() {
    using Module = lab::DisplayModule;
    tab = 0;
    surface.focusDisplay(0);
    engine.setSequenceBars(3);
    const auto pattern = sideCommandBox(2);
    click(pattern.x + pattern.w / 2, pattern.y + pattern.h / 2, true);
    if (surface.displays[0].module != Module::LoopPoints)
        smokeFailed = true;
    setSurfaceQLink(0, 0, .5);
    setSurfaceQLink(0, 1, .5);
    const auto tap = transportBox(2);
    click(tap.x + tap.w / 2, tap.y + tap.h / 2, true);
    if (surface.displays[0].module != Module::Metronome)
        smokeFailed = true;
    setSurfaceQLink(0, 3, .5);
    const auto mod = performanceButtonBox(1);
    click(mod.x + mod.w / 2, mod.y + mod.h / 2, false);
    if (surface.displays[0].module != Module::Sample || surface.displays[0].page != 7)
        smokeFailed = true;
    setSurfaceQLink(0, 0, .4);
    const auto next = surfacePageNextBox(0);
    for (int page = 8; page < ProgramEditPages; ++page) {
        click(next.x + next.w / 2, next.y + next.h / 2, false);
        if (surface.displays[0].page != page)
            smokeFailed = true;
    }
    dispatch({lab::SurfaceAction::CenterLeft});
    if (surface.displays[0].page != 9)
        smokeFailed = true;
    auto state = std::make_unique<lab::Snapshot>();
    engine.snapshotInto(*state);
    const auto& sequence = state->sequences[state->sequence];
    const int pad = surface.displays[0].pad;
    if (sequence.firstPlaybackBar() != 1 || sequence.endPlaybackBar() != 2 ||
        state->metronome.countInBars != 1 || std::abs(state->edits[pad].hold - .4) > .001)
        smokeFailed = true;
}

void smokeTestLongPattern() {
    engine.stop();
    engine.selectSequence(0);
    engine.setPerformanceMode(lab::PerformanceMode::Drum);
    engine.setTimeSignature(0);
    engine.clearPattern();
    enterStepMode();
    surface.focusDisplay(0);
    setSurfaceQLink(0, 2, 1.);
    setSurfaceQLink(0, 1, 1.);
    dispatch({lab::SurfaceAction::CenterLeft});
    if (engine.snapshot().viewBar != 98)
        smokeFailed = true;
    activateSurfaceSoft(0, 1, 0);
    showSequencerView();
    const auto cell = sequencerCellBox(0, 15);
    click(cell.x + cell.w / 2, cell.y + cell.h / 2, false);
    const auto state = engine.snapshot();
    if (state.viewBar != 99 || state.sequences[0].bars != 100 || !state.sequences[0].drum[0][1599])
        smokeFailed = true;
}

void smokeTestKickProjectImport() {
    const auto source = base / L"smoke-native.kickPrj";
    const std::string xml =
        "<ROOT manufacturer=\"Musictribe\" version=\"0.1\" name=\"Smoke native\" bpm=\"124\" length=\"5\">"
        "<BUSES/><FILEMANAGER><ASSETS/><AUDIO/><EXPORTS/></FILEMANAGER></ROOT>";
    {
        std::ofstream file(source, std::ios::binary);
        file << xml;
        if (!file) {
            smokeFailed = true;
            return;
        }
    }
    std::string error;
    std::vector<std::string> warnings;
    if (!openProjectPath(source, warnings, error)) {
        smokeFailed = true;
        return;
    }
    const auto state = engine.snapshot();
    if (!projectDirty || !currentProject.empty() || importedProject != source || !warnings.empty() ||
        state.tempo != 124. || state.sequences[0].bars != 5 || state.sequences[0].name != "Smoke native")
        smokeFailed = true;
    std::ifstream file(source, std::ios::binary);
    std::string original;
    std::getline(file, original);
    if (original != xml)
        smokeFailed = true;
}

void advanceInteractionSmokeTest() {
    // Exercise the real Win32 mouse route rather than merely opening the
    // window. This catches regressions in hit testing, Pad/KICK switching,
    // Step context commands, and the graphical sequencer's shared data.
    if (smokeStep == 0)
        smokeTrace.open(base / L"smoke-trace.txt", std::ios::trunc);
    smokeTrace << "Step " << smokeStep << std::endl;
    const bool failedBefore = smokeFailed;
    switch (smokeStep++) {
        case 0:
            smokeClick(136, 345);
            break; // KICK
        case 1:
            smokeClick(832, 436);
            break; // Pad Mode
        case 2:
            smokeClick(832, 788);
            break; // pad 1
        case 3:
            smokeClick(1170, 436);
            break; // Step mode
        case 4:
            smokeClick(1281, 647);
            break; // Copy Bar context key
        case 5:
            smokeClick(1357, 729);
            break; // Track + context key
        case 6:
            smokeClick(1357, 811);
            break; // Menu context key
        case 7:
            smokeClick(216, 345);
            break; // SEQ
        case 8:
            smokeClick(873, 525);
            break; // drum step
        case 9:
            smokeClick(948, 436);
            break; // Keyboard
        case 10:
            smokeClick(895, 544);
            break; // melodic step
        case 11:
            smokeClick(128, 626);
            break; // pattern B
        case 12:
            smokeClick(136, 345);
            break; // KICK again
        case 13:
            smokeClick(948, 696);
            break; // another pad
        case 14:
            smokeClick(76, 153);
            break; // Browser hardware button
        case 15:
            refreshBrowserTree(library / L"DoubleClick");
            focusBrowserFiles();
            break;
        case 16: {
            const auto file = surfaceBrowserFileBox(1, 0);
            smokeDoubleClick(file.x + 4, file.y + 4);
            break;
        }
        case 17: {
            const auto file = std::filesystem::u8path(engine.snapshot().paths[selected]).filename().wstring();
            if (file != L"Smoke.wav")
                smokeFailed = true;
            break;
        }
        case 18:
            smokeTestMidiAutomation();
            break;
        case 19:
            // The MIDI test just returned from pattern B to Program A.
            // Track the WAV on the current pad rather than the earlier
            // Browser fixture, which was loaded into a different Program.
            smokeSampleBeforeEdit = engine.snapshot().paths[selected];
            smokeClick(184, 153);
            break;
        case 20:
            smokeClick(700, 300);
            break; // move the start marker
        case 21:
            SendMessageW(window, WM_LBUTTONUP, 0, 0);
            break;
        case 22: {
            const auto action = sampleEditorActionBox(0);
            smokeClick(EditorOffsetX + action.x + action.w / 2, action.y + action.h / 2);
            break;
        }
        case 23: {
            const auto sample = engine.snapshot().paths[selected];
            if (tab != 1 || std::filesystem::u8path(sample).parent_path() != library / L"Editions" ||
                !engine.canUndoSampleEdit(selected))
                smokeFailed = true;
            const auto undo = sampleEditorActionBox(5);
            smokeClick(EditorOffsetX + undo.x + undo.w / 2, undo.y + undo.h / 2);
            break;
        }
        case 24: {
            const auto sample = std::filesystem::u8path(engine.snapshot().paths[selected]);
            if (sample != std::filesystem::u8path(smokeSampleBeforeEdit) ||
                engine.canUndoSampleEdit(selected))
                smokeFailed = true;
            break;
        }
        case 25:
            smokeTestMelodyDuration();
            break;
        case 26:
            smokeTestKeygroup();
            break;
        case 27:
            smokeTestProgression();
            break;
        case 28:
            smokeTestLibraryManagement();
            break;
        case 29:
            smokeTestExternalBrowser();
            smokeTestBrowserPreview();
            break;
        case 30:
            smokeTestCustomQLinks();
            break;
        case 31:
            smokeTestTimingAndRouting();
            break;
        case 32:
            smokeTestMelodyTracksAndReturnChain();
            break;
        case 33:
            smokeTestPerformanceSettings();
            break;
        case 34:
            smokeTestLongPattern();
            break;
        case 35:
            smokeTestKickProjectImport();
            break;
        case 36: {
            engine.stop();
            engine.setGroup(0);
            editBlock = -1;
            openPadWorkspace();
            const int program = engine.createProgram("Clipboard destination", lab::ProgramType::Drum);
            std::string error;
            if (program < 0 || !engine.assignProgramToSequence(1, program) ||
                !engine.load(0, (base / L"demo-kit" / L"01-Kick.wav").u8string(), error) ||
                !engine.loadLayer(0, 1, (base / L"demo-kit" / L"02-Snare.wav").u8string(), error)) {
                smokeFailed = true;
                break;
            }
            engine.setPadLevel(0, .42);
            selectPad(0);
            break;
        }
        case 37:
            smokeClick(1281, 482);
            break; // COPY PAD from A1
        case 38:
            smokeClick(178, 627);
            break; // Group B
        case 39:
            smokeClick(948, 788);
            break; // Pad B2
        case 40:
            smokeClick(1357, 482);
            break; // PASTE PAD to B2
        case 41: {
            const auto state = engine.snapshot();
            if (state.group != 1 || state.layers[1][0].name != "01-Kick" ||
                state.layers[1][1].name != "02-Snare" || state.edits[1].gain != .42)
                smokeFailed = true;
            smokeClick(70, 627); // Return to A
            break;
        }
        case 42: {
            const auto state = engine.snapshot();
            if (state.group != 0 || state.layers[0][0].name != "01-Kick" ||
                state.layers[0][1].name != "02-Snare" || !state.paths[1].empty())
                smokeFailed = true;
            break;
        }
        case 43:
            smokeTestMidiInputSelection();
            break;
        case 44:
            smokeTestMidiProfileRecovery();
            break;
        case 45:
            smokeTestLpdPages();
            break;
        case 46:
            smokeTestLpdMidiControl();
            break;
        case 47:
            smokeTestMaschineMixerKnobs();
            break;
        default:
            break;
    }
    if (!failedBefore && smokeFailed)
        smokeTrace << "Assertion failed at step " << (smokeStep - 1) << std::endl;
}
