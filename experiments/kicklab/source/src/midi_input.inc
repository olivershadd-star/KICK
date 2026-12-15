// SPDX-License-Identifier: AGPL-3.0-or-later
// MIDI · entrées/sorties Windows, Maschine+, profils KICKMIDI, MIDI Learn et routage des messages.
// Fichier inclus dans la classe App de windows.cpp (fonctions membres uniquement).

void closeMidiPort(MidiPort& port) {
    if (!port.handle)
        return;
    midiInput.stop(port.handle);
    midiInput.reset(port.handle);
    midiInput.close(port.handle);
    port.handle = nullptr;
    port.deviceId = -1;
    port.name.clear();
}

void closeMidi() {
    for (auto& port : midiPorts)
        closeMidiPort(port);
}

bool anyMidiInput() const {
    return std::any_of(midiPorts.begin(), midiPorts.end(),
                       [](const auto& port) { return port.handle != nullptr; });
}

static void CALLBACK midiCallback(HMIDIIN, UINT message, DWORD_PTR instance, DWORD_PTR packed, DWORD_PTR) {
    if (message != MIM_DATA)
        return;
    auto* port = reinterpret_cast<MidiPort*>(instance);
    if (port && port->owner)
        PostMessageW(port->owner->window, MidiMessage, static_cast<WPARAM>(packed & 0xffffff),
                     static_cast<LPARAM>(port->index));
}

std::wstring midiDeviceName(UINT id) const {
    MIDIINCAPSW caps{};
    return midiInput.caps(id, &caps, sizeof(caps)) == MMSYSERR_NOERROR ? std::wstring(caps.szPname)
                                                                       : std::wstring();
}

static std::wstring lowerMidiName(std::wstring name) {
    std::transform(name.begin(), name.end(), name.begin(),
                   [](wchar_t c) { return wchar_t(std::towlower(c)); });
    return name;
}

static MidiRole midiRoleFor(const std::wstring& name) {
    const auto lower = lowerMidiName(name);
    if (lower.find(L"lpd8") != std::wstring::npos)
        return MidiRole::Extension;
    if (lower.find(L"mpk mini") != std::wstring::npos || lower.find(L"mpkmini") != std::wstring::npos)
        return MidiRole::Keyboard;
    return MidiRole::Surface;
}

static const wchar_t* midiRoleLabel(MidiRole role) {
    switch (role) {
        case MidiRole::Extension:
            return L"extension LPD8";
        case MidiRole::Keyboard:
            return L"clavier mélodique";
        default:
            return L"surface principale";
    }
}

static std::wstring midiInputError(MMRESULT result) {
    if (result == MMSYSERR_ALLOCATED)
        return L"Ce port est déjà utilisé. Ferme l’application qui l’utilise, puis réessaie.";
    wchar_t message[256]{};
    if (midiInGetErrorTextW(result, message, DWORD(std::size(message))) == MMSYSERR_NOERROR && message[0])
        return message;
    return L"Erreur MIDI Windows " + number(int(result)) + L".";
}

void loadMidiDevicePreference() {
    std::ifstream file(midiDeviceSettings.u8string());
    std::string name;
    if (std::getline(file, name))
        preferredMidiDevice = wide(name);
    if (std::getline(file, name))
        preferredMidiOutput = wide(name);
}

bool saveMidiDevicePreference() {
    std::error_code ec;
    std::filesystem::create_directories(midiDeviceSettings.parent_path(), ec);
    if (ec)
        return false;
    std::ofstream file(midiDeviceSettings.u8string(), std::ios::trunc);
    if (!file)
        return false;
    file << utf8(preferredMidiDevice) << '\n' << utf8(preferredMidiOutput) << '\n';
    return bool(file);
}

std::wstring midiOutputName(UINT id) const {
    MIDIOUTCAPSW caps{};
    if (midiOutGetDevCapsW(id, &caps, sizeof(caps)) != MMSYSERR_NOERROR)
        return {};
    return caps.szPname;
}

void closeMidiOutput() {
    if (!midiOutput)
        return;
    midiOutReset(midiOutput);
    midiOutClose(midiOutput);
    midiOutput = nullptr;
}

void drainMidiOutput() {
    if (host)
        return;
    std::array<uint32_t, 1024> messages{};
    const int count = engine.readMidiOutput(messages.data(), int(messages.size()));
    for (int i = 0; midiOutput && i < count; ++i) {
        if (midiOutShortMsg(midiOutput, messages[i]) != MMSYSERR_NOERROR) {
            closeMidiOutput();
            status = L"Sortie MIDI déconnectée. Choisis un port dans Settings.";
        }
    }
}

bool openMidiOutput(UINT id) {
    HMIDIOUT replacement{};
    if (midiOutOpen(&replacement, id, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
        status = L"Impossible d'ouvrir cette sortie MIDI.";
        return false;
    }
    drainMidiOutput();
    closeMidiOutput();
    midiOutput = replacement;
    preferredMidiOutput = midiOutputName(id);
    status = L"Sortie MIDI : " + preferredMidiOutput;
    return true;
}

void autoConnectMidiOutput() {
    if (preferredMidiOutput.empty() || smoke)
        return;
    for (UINT id = 0; id < midiOutGetNumDevs(); ++id)
        if (midiOutputName(id) == preferredMidiOutput) {
            openMidiOutput(id);
            return;
        }
}

void midiOutputMenu() {
    if (host) {
        status = L"Sortie MIDI fournie par la piste VST3 de l’hôte.";
        return;
    }
    HMENU menu = CreatePopupMenu();
    if (!menu)
        return;
    AppendMenuW(menu, MF_STRING | (midiOutput ? 0 : MF_CHECKED), 1, L"Désactiver la sortie MIDI");
    for (UINT id = 0; id < midiOutGetNumDevs(); ++id) {
        const auto name = midiOutputName(id);
        if (!name.empty())
            AppendMenuW(menu, MF_STRING | (midiOutput && name == preferredMidiOutput ? MF_CHECKED : 0),
                        2 + id, name.c_str());
    }
    POINT point;
    GetCursorPos(&point);
    const UINT choice =
        TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, point.x, point.y, 0, window, nullptr);
    DestroyMenu(menu);
    if (choice == 1) {
        closeMidiOutput();
        preferredMidiOutput.clear();
        saveMidiDevicePreference();
        status = L"Sortie MIDI désactivée.";
    } else if (choice > 1 && openMidiOutput(choice - 2))
        saveMidiDevicePreference();
}

MMRESULT startMidiInput(MidiPort& port, UINT id, bool& failedAtStart) {
    auto start = [&](DWORD mode, DWORD_PTR callback, DWORD_PTR context) {
        failedAtStart = false;
        HMIDIIN opened{};
        const MMRESULT result = midiInput.open(&opened, id, callback, context, mode);
        if (result != MMSYSERR_NOERROR)
            return result;
        const MMRESULT started = midiInput.start(opened);
        if (started != MMSYSERR_NOERROR) {
            failedAtStart = true;
            midiInput.close(opened);
        } else
            port.handle = opened;
        return started;
    };
    // Keep the original callback path and try WinMM's window delivery if
    // the driver fails to initialise it. Busy ports need to be released.
    MMRESULT result = start(CALLBACK_FUNCTION, reinterpret_cast<DWORD_PTR>(&midiCallback),
                            reinterpret_cast<DWORD_PTR>(&port));
    if (result != MMSYSERR_NOERROR && result != MMSYSERR_ALLOCATED && window)
        result = start(CALLBACK_WINDOW, reinterpret_cast<DWORD_PTR>(window), 0);
    return result;
}

bool openMidiDevice(UINT id, MidiRole role, bool remember = false) {
    if (host)
        return false;
    const auto name = midiDeviceName(id);
    if (name.empty()) {
        status = L"Ce port MIDI a disparu. Rouvre la liste des entrées.";
        return false;
    }
    auto previous = midiPorts.end();
    for (auto it = midiPorts.begin(); it != midiPorts.end(); ++it)
        if (it->handle) {
            if (it->deviceId == int(id)) {
                status = L"MIDI connecté : " + it->name + L" · " + midiRoleLabel(it->role) + L".";
                return true;
            }
            if (role == MidiRole::Surface && it->role == role)
                previous = it;
        }
    auto target = previous;
    const int previousId = previous != midiPorts.end() ? previous->deviceId : -1;
    const std::wstring previousName = previous != midiPorts.end() ? previous->name : L"";
    if (target == midiPorts.end())
        target =
            std::find_if(midiPorts.begin(), midiPorts.end(), [](const auto& port) { return !port.handle; });
    if (target == midiPorts.end()) {
        status = L"Nombre maximal d’entrées MIDI atteint.";
        return false;
    }
    // Maschine's DIN and Virtual endpoints can share driver resources.
    // Release only the old surface before opening its replacement.
    closeMidiPort(*target);
    bool failedAtStart = false;
    const MMRESULT result = startMidiInput(*target, id, failedAtStart);
    if (result != MMSYSERR_NOERROR) {
        status = name + (failedAtStart ? L" — démarrage du port : " : L" — ouverture du port : ") +
                 midiInputError(result) + L" (WinMM " + number(int(result)) + L")";
        bool restoreFailedAtStart = false;
        if (previousId >= 0 && midiDeviceName(UINT(previousId)) == previousName &&
            startMidiInput(*target, UINT(previousId), restoreFailedAtStart) == MMSYSERR_NOERROR) {
            target->deviceId = previousId;
            target->name = previousName;
            status += L"\nEntrée précédente reconnectée : " + previousName + L".";
        }
        return false;
    }
    target->name = name;
    target->deviceId = int(id);
    target->role = role;
    if (role == MidiRole::Surface) {
        for (auto& binding : midiQlinks)
            binding = {binding.channel, binding.cc, binding.mode};
        for (auto& binding : midiCommands)
            binding.lastValue = -1;
        if (remember) {
            preferredMidiDevice = name;
            saveMidiDevicePreference();
        }
    }
    status = L"MIDI connecté : " + name + L" · " + midiRoleLabel(role) + L".";
    return true;
}

bool autoConnectMidi() {
    int preferred = -1, virtualMaschine = -1, onlyMaschine = -1, maschineCount = 0;
    std::vector<std::pair<UINT, MidiRole>> otherInputs;
    for (UINT id = 0, count = midiInput.count(); id < count; ++id) {
        const auto name = midiDeviceName(id);
        if (name.empty())
            continue;
        const auto role = midiRoleFor(name);
        if (role != MidiRole::Surface) {
            otherInputs.emplace_back(id, role);
            continue;
        }
        if (!preferredMidiDevice.empty() &&
            CompareStringOrdinal(name.c_str(), -1, preferredMidiDevice.c_str(), -1, TRUE) == CSTR_EQUAL)
            preferred = int(id);
        const auto lower = lowerMidiName(name);
        if (lower.find(L"maschine") != std::wstring::npos) {
            onlyMaschine = int(id);
            ++maschineCount;
            if (lower.find(L"virtual") != std::wstring::npos)
                virtualMaschine = int(id);
        }
    }
    bool opened = preferred >= 0 && openMidiDevice(UINT(preferred), MidiRole::Surface, true);
    const int fallback = virtualMaschine >= 0 ? virtualMaschine : maschineCount == 1 ? onlyMaschine : -1;
    if (!opened && fallback >= 0 && fallback != preferred)
        opened = openMidiDevice(UINT(fallback), MidiRole::Surface, true);
    for (const auto& input : otherInputs)
        opened = openMidiDevice(input.first, input.second) || opened;
    return opened;
}

bool loadMidiProfileFile(const std::filesystem::path& source, bool requireMappings = false,
                         bool currentProfile = false) {
    const auto contents = lab::midi_files::read(source);
    const bool hasMappings = lab::midi_files::hasSettings(contents);
    if (requireMappings && !hasMappings &&
        !(currentProfile && contents.find("# Saved explicitly by KICK Lab") != std::string::npos))
        return false;
    std::istringstream file(contents);
    std::string signature;
    int version = 0;
    file >> signature >> version;
    if (signature != "KICKMIDI" || (version < 1 || version > 8))
        return false;
    std::array<lab::MidiCcBinding, lab::SurfaceMidiQLinks> loadedQlinks{};
    std::array<lab::MidiPadBinding, lab::SurfaceMidiPads> loadedPads{};
    std::array<lab::MidiCommandBinding, lab::MidiCommandCount> loadedCommands{};
    for (auto& binding : loadedQlinks)
        binding.mode = lab::MidiCcMode::Auto;
    const int storedQlinks = version >= 4 ? lab::SurfaceMidiQLinks : 8;
    for (int expected = 0; expected < storedQlinks; ++expected) {
        char record = 'Q';
        int index = -1, channel = -1, cc = -1, mode = 0;
        if (version >= 2)
            file >> record;
        if (!(file >> index >> channel >> cc >> mode) || record != 'Q' || index != expected || channel < -1 ||
            channel > 15 || cc < -1 || cc > 127 || mode < 0 || mode > (version >= 7 ? 3 : 2))
            return false;
        const auto protocol = version < 7 && mode == 0 ? lab::MidiCcMode::Auto : lab::MidiCcMode(mode);
        loadedQlinks[index] = {channel, cc, protocol};
    }
    const int storedPads = version >= 4 ? lab::SurfaceMidiPads : version == 3 ? lab::SurfacePads : 0;
    for (int expected = 0; expected < storedPads; ++expected) {
        char record = 0;
        int index = -1, channel = -1, note = -1;
        if (!(file >> record >> index >> channel >> note) || record != 'P' || index != expected ||
            channel < -1 || channel > 15 || note < -1 || note > 127)
            return false;
        loadedPads[index] = {channel, note};
    }
    if (version >= 2) {
        const int storedCommands = version < 3   ? int(lab::MidiCommandTarget::Turn) + 1
                                   : version < 4 ? int(lab::MidiCommandTarget::Back) + 1
                                   : version < 5 ? int(lab::MidiCommandTarget::Soft9)
                                   : version < 8 ? int(lab::MidiCommandTarget::Slide)
                                                 : lab::MidiCommandCount;
        for (int expected = 0; expected < storedCommands; ++expected) {
            char record = 0;
            int index = -1, kind = 0, channel = -1, numberValue = -1, mode = 0,
                buttonMode = int(lab::midiDefaultButtonMode(static_cast<lab::MidiCommandTarget>(expected)));
            if (!(file >> record >> index >> kind >> channel >> numberValue >> mode) || record != 'C' ||
                index != expected || kind < 0 || kind > 2 || channel < -1 || channel > 15 ||
                numberValue < -1 || numberValue > 127 || mode < 0 || mode > 2)
                return false;
            if (version >= 6 && (!(file >> buttonMode) || buttonMode < 0 || buttonMode > 2))
                return false;
            auto& binding = loadedCommands[index];
            binding.kind = static_cast<lab::MidiMessageKind>(kind);
            binding.channel = channel;
            binding.number = numberValue;
            binding.mode = static_cast<lab::MidiCcMode>(mode);
            binding.buttonMode = static_cast<lab::MidiButtonMode>(buttonMode);
        }
    }
    auto& turn = loadedCommands[int(lab::MidiCommandTarget::Turn)];
    if (turn.kind != lab::MidiMessageKind::None) {
        std::wstring lower = preferredMidiDevice;
        std::transform(lower.begin(), lower.end(), lower.begin(),
                       [](wchar_t c) { return wchar_t(std::towlower(c)); });
        if (lower.find(L"maschine") != std::wstring::npos)
            turn.mode = lab::MidiCcMode::Absolute;
        else if (version < 4)
            turn.mode = lab::MidiCcMode::Relative1;
        // A legacy Learn could assign the encoder CC to Left/Right as well.
        // One physical tick then both moved the cursor and left the current
        // browser folder. Rotation owns its CC exclusively.
        if (turn.kind == lab::MidiMessageKind::ControlChange)
            for (int target = 0; target < lab::MidiCommandCount; ++target) {
                if (target == int(lab::MidiCommandTarget::Turn))
                    continue;
                auto& other = loadedCommands[target];
                if (other.kind == turn.kind && other.channel == turn.channel && other.number == turn.number)
                    other = {};
            }
    }
    lab::MidiCommandBinding ribbon;
    std::string line;
    while (std::getline(file, line)) {
        std::istringstream row(line);
        char tag = 0;
        int channel = -1, number = -1, kind = 0;
        if (!(row >> tag) || tag != 'R')
            continue;
        if (!(row >> channel >> number >> kind) || channel < 0 || channel > 15 || number < 0 ||
            number > 127 || kind < int(lab::MidiMessageKind::ControlChange) ||
            kind > int(lab::MidiMessageKind::PitchBend))
            return false;
        ribbon = {lab::MidiMessageKind(kind), channel, number};
    }
    midiQlinks = loadedQlinks;
    midiPads = loadedPads;
    midiCommands = loadedCommands;
    ribbonMidi = ribbon;
    midiProfileLoaded = hasMappings;
    midiProfileSource = source;
    return true;
}

bool writeMidiProfile(const std::filesystem::path& destination) {
    std::error_code ec;
    std::filesystem::create_directories(destination.parent_path(), ec);
    if (ec)
        return false;
    auto temporary = destination;
    temporary += L".tmp";
    std::ofstream file(temporary.u8string(), std::ios::trunc);
    if (!file)
        return false;
    file << "KICKMIDI 8\n";
    for (int index = 0; index < int(midiQlinks.size()); ++index) {
        const auto& binding = midiQlinks[index];
        file << "Q " << index << ' ' << binding.channel << ' ' << binding.cc << ' ' << int(binding.mode)
             << '\n';
    }
    for (int index = 0; index < int(midiPads.size()); ++index) {
        const auto& binding = midiPads[index];
        file << "P " << index << ' ' << binding.channel << ' ' << binding.note << '\n';
    }
    for (int index = 0; index < lab::MidiCommandCount; ++index) {
        const auto& binding = midiCommands[index];
        file << "C " << index << ' ' << int(binding.kind) << ' ' << binding.channel << ' ' << binding.number
             << ' ' << int(binding.mode) << ' ' << int(binding.buttonMode) << '\n';
    }
    if (ribbonMidi.kind != lab::MidiMessageKind::None)
        file << "R " << ribbonMidi.channel << ' ' << ribbonMidi.number << ' ' << int(ribbonMidi.kind) << '\n';
    file << "# Saved explicitly by KICK Lab\n";
    file.close();
    if (!file)
        return false;
    return lab::midi_files::install(temporary, destination);
}

bool saveMidiProfile() {
    const bool portable = writeMidiProfile(portableMidiProfile);
    const bool persistent = midiProfile == portableMidiProfile ? portable : writeMidiProfile(midiProfile);
    if (portable || persistent) {
        midiProfileSource = portable ? portableMidiProfile : midiProfile;
        midiProfileLoaded = lab::midi_files::hasSettings(lab::midi_files::read(midiProfileSource));
    }
    return portable || persistent;
}

std::vector<std::filesystem::path> midiProfileCandidates(bool extended) const {
    using lab::midi_files::Candidates;
    Candidates candidates;
    candidates.addProfiles(portableMidiProfile.parent_path());
    candidates.addProfiles(midiProfile.parent_path());
    candidates.addPortableFolders(base.parent_path(), 2);
    if (extended) {
        candidates.addPortableFolders(Candidates::knownFolder(FOLDERID_Downloads), 2);
        candidates.addPortableFolders(Candidates::knownFolder(FOLDERID_Desktop), 2);
        candidates.addDeletedProfiles();
    }
    return candidates.newestFirst();
}

bool loadMidiProfile() {
    if (loadMidiProfileFile(portableMidiProfile, true, true) || loadMidiProfileFile(midiProfile, true, true))
        return true;
    const auto candidates = midiProfileCandidates(false);
    return std::any_of(candidates.begin(), candidates.end(),
                       [this](const auto& source) { return loadMidiProfileFile(source, true); });
}

void recoverMidiProfiles() {
    const auto candidates = midiProfileCandidates(true);
    std::wstring report;
    if (!midiProfileLoaded) {
        for (const auto& source : candidates)
            if (loadMidiProfileFile(source, true)) {
                const bool saved = saveMidiProfile();
                report += L"Maschine+ : " + source.wstring() +
                          (saved ? L"\nCopié dans les profils KICK.\n" : L"\nChargé pour cette session.\n");
                break;
            }
    }
    const bool hasLpdSettings =
        !lpdProfileSource.empty() && lab::midi_files::hasSettings(lab::midi_files::read(lpdProfileSource));
    if (!hasLpdSettings) {
        for (const auto& source : candidates)
            if (loadLpdProfileFile(source)) {
                const bool saved = saveLpdProfile();
                report += L"\nLPD8 : " + source.wstring() +
                          (saved ? L"\nCopié dans les profils KICK.\n" : L"\nChargé pour cette session.\n");
                break;
            }
    }
    if (report.empty())
        report =
            midiProfileLoaded || hasLpdSettings
                ? L"Les profils déjà chargés sont conservés. Aucune autre sauvegarde utilisable trouvée."
                : L"Aucun profil avec des assignations n’a été trouvé dans les sauvegardes, les dossiers KICK ou la Corbeille.";
    MessageBoxW(window, report.c_str(), L"Récupération des profils MIDI", MB_OK | MB_ICONINFORMATION);
}

void midiKeyboardData(int type, int note, int velocity, unsigned sourceKey) {
    if (type != 0x90 || velocity == 0)
        return;
    const auto snapshot = engine.snapshot();
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    int pad = sequence.melodySourceTrack();
    if (sequence.mode == lab::PerformanceMode::Drum) {
        if (sequence.editMelodyTrack < 0)
            pad = selected;
        engine.setPerformanceMode(lab::PerformanceMode::Chromatic);
        engine.setMelodicSourcePad(pad);
        markProjectDirty();
    }
    const lab::MelodyNotes notes{note, -1, -1, -1};
    if (snapshot.noteRepeat) {
        syncRepeatMode(true);
        startLiveArpeggio(midiMelody[sourceKey], pad, notes, inputVelocity(velocity));
    } else
        startLiveMelody(midiMelody[sourceKey], pad, notes, sequence.rootNote, inputVelocity(velocity));
}

void dispatchMidiCommand(int target, bool pressed) {
    using T = lab::MidiCommandTarget;
    switch (static_cast<T>(target)) {
        case T::PlayPause:
            if (pressed)
                dispatch({lab::SurfaceAction::PlayPause});
            break;
        case T::Stop:
            if (pressed)
                dispatch({lab::SurfaceAction::Stop});
            break;
        case T::Shift:
            dispatch({lab::SurfaceAction::Shift, 0, 0, 0, pressed});
            break;
        case T::Enter:
            if (pressed)
                dispatch({lab::SurfaceAction::CenterPush});
            break;
        case T::Up:
            if (pressed)
                dispatch({lab::SurfaceAction::CenterUp});
            break;
        case T::Down:
            if (pressed)
                dispatch({lab::SurfaceAction::CenterDown});
            break;
        case T::Left:
            if (pressed)
                dispatch({lab::SurfaceAction::CenterLeft});
            break;
        case T::Right:
            if (pressed)
                dispatch({lab::SurfaceAction::CenterRight});
            break;
        case T::ScreenA:
            if (pressed)
                dispatch({lab::SurfaceAction::PagePrevious});
            break;
        case T::ScreenB:
            if (pressed)
                dispatch({lab::SurfaceAction::PageNext});
            break;
        case T::Back:
            if (pressed)
                dispatch({lab::SurfaceAction::Back});
            break;
        case T::Soft1:
        case T::Soft2:
        case T::Soft3:
        case T::Soft4:
        case T::Soft5:
        case T::Soft6:
        case T::Soft7:
        case T::Soft8:
            if (pressed) {
                const int soft = target - int(T::Soft1);
                activateSurfaceSoft(soft / 4, soft % 4, 0);
            }
            break;
        case T::Soft9:
        case T::Soft10:
        case T::Soft11:
        case T::Soft12:
        case T::Soft13:
        case T::Soft14:
        case T::Soft15:
        case T::Soft16:
            if (pressed) {
                const int soft = target - int(T::Soft9);
                activateSurfaceSoft(soft / 4, soft % 4, 1);
            }
            break;
        case T::GroupA:
        case T::GroupB:
        case T::GroupC:
        case T::GroupD:
        case T::GroupE:
        case T::GroupF:
        case T::GroupG:
        case T::GroupH:
            if (pressed)
                selectGroupBlock(target - int(T::GroupA));
            break;
        case T::PadMode:
            if (pressed)
                openPadWorkspace();
            break;
        case T::Keyboard:
            if (pressed)
                enterKeyboardMode();
            break;
        case T::Chords:
            if (pressed)
                showSurfaceChords(surface.focusedDisplay);
            break;
        case T::Step:
            if (pressed)
                enterStepMode();
            break;
        case T::Pattern:
            if (pressed) {
                if (surface.shift)
                    showSurfaceLoopPoints();
                else
                    showSurfaceNextSequence(surface.focusedDisplay);
            }
            break;
        case T::Events:
            if (pressed) {
                if (surface.shift)
                    showSurfaceListEdit();
                else
                    showSurfaceEvents(surface.focusedDisplay);
            }
            break;
        case T::Duplicate:
            if (pressed) {
                if (surface.shift)
                    toggleEditOperations();
                else
                    toggleDuplicate();
            }
            break;
        case T::Select:
            selectLatch = pressed;
            if (pressed) {
                soloLatch = muteLatch = false;
                selectTrack(selected);
                status = L"MIDI — Select maintenu ; frappe un pad pour choisir la piste Step.";
            }
            break;
        case T::Solo:
            if (pressed) {
                soloLatch = !soloLatch;
                muteLatch = selectLatch = false;
                status = soloLatch ? L"MIDI — Solo actif ; frappe un pad pour isoler une piste."
                                   : L"MIDI — Solo relâché.";
            }
            break;
        case T::Mute:
            if (surface.shift) {
                if (pressed)
                    showSurfacePadMute();
            } else if (pressed) {
                muteLatch = !muteLatch;
                soloLatch = selectLatch = false;
                status = muteLatch ? L"MIDI — Mute actif ; frappe un pad pour couper une piste."
                                   : L"MIDI — Mute relâché.";
            }
            break;
        case T::Perform:
            if (pressed)
                showSurfaceInserts(surface.focusedDisplay);
            break;
        case T::Notes:
            if (pressed) {
                padMode = 1;
                showSurfacePadPerform(surface.focusedDisplay);
            }
            break;
        case T::Channel:
            if (pressed)
                showSurfaceMidiControl(surface.focusedDisplay);
            break;
        case T::Plugin:
            if (pressed)
                showSurfacePrograms(surface.focusedDisplay);
            break;
        case T::Ideas:
            if (pressed)
                showSurfaceSong(surface.focusedDisplay);
            break;
        case T::Mixer:
            if (pressed) {
                if (surface.shift)
                    showSurfacePadMixer(0);
                else
                    showSurfaceMixer(0);
            }
            break;
        case T::Browser:
            if (pressed)
                showSurfaceBrowser(surface.focusedDisplay);
            break;
        case T::Sampling:
            if (pressed)
                openSampleEditor();
            break;
        case T::FileSave:
            if (pressed) {
                if (surface.shift)
                    project(true);
                else
                    fileMenu();
            }
            break;
        case T::Settings:
            if (pressed)
                openSettings();
            break;
        case T::Follow:
            if (pressed) {
                if (padMode == 3 && !surface.shift)
                    toggleStepFollow();
                else
                    cycleRecordQuantize();
            }
            break;
        case T::Record:
            if (pressed) {
                if (surface.shift)
                    showSurfaceMetronome();
                else
                    toggleRecord();
            }
            break;
        case T::Pitch:
            if (pressed)
                showSurfaceProgram(surface.focusedDisplay, surface.shift);
            break;
        case T::Tempo:
            if (pressed)
                showSurfaceTempo(surface.focusedDisplay);
            break;
        case T::NoteRepeat:
            if (pressed)
                openNoteRepeat();
            break;
        case T::Erase:
            if (pressed)
                dispatch({lab::SurfaceAction::Erase});
            break;
        case T::Copy:
            if (pressed)
                dispatch({lab::SurfaceAction::Copy});
            break;
        case T::Paste:
            if (pressed)
                dispatch({lab::SurfaceAction::Paste});
            break;
        case T::Slide:
            break; // The continuous MIDI value is routed by receiveRibbonMidi.
        case T::FixedVelocity:
            if (pressed)
                openFixedVelocity();
            break;
        case T::Scene:
            if (pressed) {
                if (surface.shift)
                    showSurfaceRouting();
                else
                    showSurfaceSong(surface.focusedDisplay);
            }
            break;
        case T::Variation:
            if (pressed)
                showVariation();
            break;
        case T::Swing:
            if (pressed)
                openPerformancePage(lab::DisplayModule::Swing);
            break;
        case T::Restart:
            if (pressed)
                restartPattern();
            break;
        case T::Tap:
            if (pressed) {
                if (surface.shift)
                    showSurfaceMetronome();
                else
                    tapTempo();
            }
            break;
        case T::Mod:
            if (pressed)
                showSurfaceEnvelopes();
            break;
        case T::Volume:
            if (pressed)
                openVolume(surface.shift);
            break;
        case T::Lock:
            if (pressed)
                captureRibbonScene(surface.shift ? 1 : 0);
            break;
        case T::Auto:
            if (pressed)
                handleAutomationCommand(surface.shift);
            break;
        case T::Macro:
            if (pressed)
                showMacros(surface.focusedDisplay);
            break;
        default:
            break;
    }
}

void dispatchLearnedButton(int target, lab::MidiCommandBinding& binding, int value, bool noteOff) {
    const auto mode = binding.buttonMode;
    bool pressed = false;
    if (!(noteOff && mode == lab::MidiButtonMode::Toggle) &&
        lab::midiCommandTransition(mode, binding.lastValue, value, pressed)) {
        if (mode == lab::MidiButtonMode::Toggle) {
            if (target == int(lab::MidiCommandTarget::Shift))
                pressed = !surface.shift;
            else if (target == int(lab::MidiCommandTarget::Select))
                pressed = !selectLatch;
            else
                pressed = true;
        }
        dispatchMidiCommand(target, pressed);
    }
    binding.lastValue = value;
}

void dispatchMidiKnob(int target, lab::MidiCcBinding& binding, int data) {
    const int bank = target / 8, logical = target % 8, display = logical / 4, knob = logical % 4;
    if (useCustomQLinks(display))
        qLinkBank = bank;
    else if (surface.displays[display].module == lab::DisplayModule::Mixer && mixerBank != bank)
        showSurfaceMixer(bank);
    else if (surface.displays[display].module == lab::DisplayModule::PadMixer && padMixerBank != bank)
        showSurfacePadMixer(bank);
    if (const int delta = lab::midiDisplayKnobDelta(binding, data)) {
        dispatch({lab::SurfaceAction::QLinkTurn, knob, delta, display});
    }
}

void midiData(unsigned packed, int portIndex = -1) {
    const int midiStatus = packed & 255, type = midiStatus & 0xf0, channel = midiStatus & 15,
              data1 = (packed >> 8) & 127, data2 = (packed >> 16) & 127;
    const MidiRole role =
        portIndex >= 0 && portIndex < int(midiPorts.size()) ? midiPorts[portIndex].role : MidiRole::Surface;
    if (role == MidiRole::Extension) {
        lpdLastPacked = packed & 0xffffff;
        ++lpdMessageCount;
        midiExtensionData(type, channel, data1, data2);
        return;
    }
    if (role == MidiRole::Surface) {
        midiLastPacked = packed & 0xffffff;
        ++midiMessageCount;
    }
    const unsigned sourceKey = (unsigned(portIndex + 1) << 11) | (unsigned(channel) << 7) | unsigned(data1);
    if (type == 0x80 || (type == 0x90 && data2 == 0)) {
        const auto held = midiMelody.find(sourceKey);
        if (held != midiMelody.end()) {
            endLiveMelody(held->second);
            midiMelody.erase(held);
            return;
        }
    }
    if (role == MidiRole::Keyboard) {
        midiKeyboardData(type, data1, data2, sourceKey);
        return;
    }
    if (receiveRibbonMidi(type, channel, data1, data2))
        return;
    if (midiLearnCommand >= 0 && midiLearnCommand < lab::MidiCommandCount) {
        const bool note = type == 0x90 && data2 > 0, cc = type == 0xb0;
        if (note || cc) {
            if (midiLearnCommand == int(lab::MidiCommandTarget::Turn) && !cc) {
                status = L"MIDI Learn rotation : utilise un encodeur envoyant un CC.";
                return;
            }
            auto& binding = midiCommands[midiLearnCommand];
            binding.kind = cc ? lab::MidiMessageKind::ControlChange : lab::MidiMessageKind::Note;
            binding.channel = channel;
            binding.number = data1;
            binding.lastValue = -1;
            binding.buttonMode =
                lab::midiDefaultButtonMode(static_cast<lab::MidiCommandTarget>(midiLearnCommand));
            if (midiLearnCommand == int(lab::MidiCommandTarget::Turn))
                binding.mode = lab::MidiCcMode::Absolute;
            const int learned = midiLearnCommand;
            midiLearnCommand = -1;
            const bool saved = saveMidiProfile();
            status = L"MIDI Learn : commande " + number(learned + 1) + L" assignée à " +
                     (cc ? L"CC " : L"note ") + number(data1) +
                     (saved ? L" · profil sauvegardé." : L" · sauvegarde impossible.");
            return;
        }
    }
    if (type == 0x90 && data2 > 0 && midiLearnPad >= 0 && midiLearnPad < int(midiPads.size())) {
        const int learned = midiLearnPad;
        lab::learnMidiPad(midiPads, learned, channel, data1);
        midiLearnPad = -1;
        const bool saved = saveMidiProfile();
        const std::wstring padLabel = std::wstring(1, wchar_t(L'A' + learned / lab::SurfacePads)) +
                                      number(learned % lab::SurfacePads + 1);
        status = L"MIDI Learn : note " + number(data1) + L" canal " + number(channel + 1) +
                 L" assignée au pad " + padLabel +
                 (saved ? L" · profil sauvegardé." : L" · sauvegarde impossible.");
        return;
    }
    if (type == 0xb0 && midiLearnTarget >= 0 && midiLearnTarget < int(midiQlinks.size())) {
        auto& binding = midiQlinks[midiLearnTarget];
        binding = {channel, data1, binding.mode};
        const bool saved = saveMidiProfile();
        status = L"MIDI Learn : CC " + number(data1) + L" canal " + number(channel + 1) + L" assigné à P" +
                 number(midiLearnTarget + 1) +
                 (saved ? L" · profil Maschine+ sauvegardé." : L" · impossible de sauvegarder le profil.");
        midiLearnTarget = -1;
        return;
    }
    if (type == 0x90 || type == 0x80) {
        const bool pressed = type == 0x90 && data2 > 0;
        const auto snapshot = engine.snapshot();
        const int activeBank = snapshot.group;
        const int activePad = lab::midiPadInBank(midiPads, activeBank, channel, data1);
        const bool commandNoteMatched =
            activePad < 0 && std::any_of(midiCommands.begin(), midiCommands.end(), [&](const auto& binding) {
                return binding.kind == lab::MidiMessageKind::Note && binding.channel == channel &&
                       binding.number == data1;
            });
        bool matched = commandNoteMatched;
        const auto& sequence = snapshot.sequences[snapshot.sequence];
        if (!commandNoteMatched && tab != 1 && (padMode == 1 || padMode == 2) &&
            sequence.mode != lab::PerformanceMode::Drum) {
            const bool chordBank = padMode == 2 && sequence.chords.bank != lab::ChordBank::Free;
            const bool usePadMapping = chordBank || snapshot.programs[snapshot.program].keyZones;
            const int local = usePadMapping ? melodicMidiPad(channel, data1) : -1;
            if (pressed && (!chordBank || local >= 0)) {
                const int note = local >= 0 ? engine.performanceNote(local) : data1;
                const auto notes = padMode == 2 ? lab::chordForPad(sequence, local, note)
                                                : lab::MelodyNotes{note, -1, -1, -1};
                startPadMelody(midiMelody[sourceKey], snapshot, notes, data2);
                if (local >= 0) {
                    stepTrack = local;
                    flashed[local] = GetTickCount64() + 180;
                }
            }
            matched = true;
        } else if (activePad >= 0) {
            dispatch({lab::SurfaceAction::PadPress, activePad % lab::SurfacePads, data2, 0, pressed});
            matched = true;
        } else if (!commandNoteMatched && pressed && tab != 1 && padMode == 0 && !snapshot.songPlaying &&
                   duplicateSourceSequence < 0) {
            const int inferred = lab::inferMidiPadBank(midiPads, channel, data1);
            if (inferred >= 0) {
                const int bank = inferred / lab::SurfacePads;
                if (snapshot.queuedGroup != bank)
                    selectGroupBlock(bank);
                if (!snapshot.playing)
                    dispatch({lab::SurfaceAction::PadPress, inferred % lab::SurfacePads, data2, 0, true});
                matched = true;
            }
        }
        const int fallback = data1 - 36;
        if (!matched && fallback >= 0 && fallback < lab::SurfacePads &&
            midiPads[activeBank * lab::SurfacePads + fallback].note < 0)
            dispatch({lab::SurfaceAction::PadPress, fallback, data2, 0, pressed});
        if (!commandNoteMatched)
            return;
    }
    if (type == 0x90 || type == 0x80)
        for (int target = 0; target < lab::MidiCommandCount; ++target) {
            auto& binding = midiCommands[target];
            if (binding.kind != lab::MidiMessageKind::Note || binding.channel != channel ||
                binding.number != data1)
                continue;
            dispatchLearnedButton(target, binding, type == 0x90 ? data2 : 0, type == 0x80 || data2 == 0);
            return;
        }
    if (type == 0xb0) {
        auto& turn = midiCommands[int(lab::MidiCommandTarget::Turn)];
        const bool turnMatched = turn.kind == lab::MidiMessageKind::ControlChange &&
                                 turn.channel == channel && turn.number == data1;
        if (turnMatched) {
            const int delta = lab::midiEncoderDelta(turn.mode, turn.lastValue, data2);
            turn.lastValue = data2;
            if (delta)
                dispatch({lab::SurfaceAction::CenterTurn, 0, delta});
        } else
            for (int target = 0; target < lab::MidiCommandCount; ++target) {
                if (target == int(lab::MidiCommandTarget::Turn))
                    continue;
                auto& binding = midiCommands[target];
                if (binding.kind != lab::MidiMessageKind::ControlChange || binding.channel != channel ||
                    binding.number != data1)
                    continue;
                dispatchLearnedButton(target, binding, data2, false);
                return;
            }
        // Do not let a learned Q-Link or a stale directional binding execute
        // a second action from the same physical encoder tick.
        if (turnMatched)
            return;
    }
    if (type != 0xb0)
        return;
    for (int target = 0; target < int(midiQlinks.size()); ++target) {
        auto& binding = midiQlinks[target];
        if (binding.channel != channel || binding.cc != data1)
            continue;
        dispatchMidiKnob(target, binding, data2);
        return;
    }
    if (channel != 0 || portIndex < 0 || portIndex >= int(midiPorts.size()) ||
        lowerMidiName(midiPorts[portIndex].name).find(L"maschine") == std::wstring::npos)
        return;
    const int knob = lab::maschineTemplateKnob(data1);
    if (knob >= 0 && midiQlinks[knob].cc < 0)
        dispatchMidiKnob(knob, midiQlinks[knob], data2);
    const int soft = lab::maschineTemplateSoftButton(data1);
    if (soft < 0)
        return;
    using Command = lab::MidiCommandTarget;
    const int target = soft < 8 ? int(Command::Soft1) + soft : int(Command::Soft9) + soft - 8;
    if (midiCommands[target].kind != lab::MidiMessageKind::None)
        return;
    if (lab::midiToggleButtonPress(defaultMaschineSoft[soft], data2))
        dispatchMidiCommand(target, true);
    defaultMaschineSoft[soft] = data2;
}

HMENU createMidiInputMenu() const {
    HMENU menu = CreatePopupMenu();
    if (!menu)
        return nullptr;
    for (UINT id = 0, count = midiInput.count(); id < count; ++id) {
        const auto name = midiDeviceName(id);
        if (name.empty())
            continue;
        const bool connected = std::any_of(midiPorts.begin(), midiPorts.end(), [id](const auto& port) {
            return port.handle && port.deviceId == int(id);
        });
        const auto label = name + L" · " + midiRoleLabel(midiRoleFor(name));
        AppendMenuW(menu, MF_STRING | (connected ? MF_CHECKED : 0), MidiFirstDevice + id, label.c_str());
    }
    if (GetMenuItemCount(menu) == 0)
        AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, L"Aucune entrée MIDI détectée");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (anyMidiInput() ? 0 : MF_GRAYED), MidiDisableAll,
                L"Désactiver toutes les entrées");
    return menu;
}

bool applyMidiInputChoice(UINT choice) {
    if (choice == MidiDisableAll) {
        closeMidi();
        preferredMidiDevice.clear();
        saveMidiDevicePreference();
        status = L"MIDI désactivé.";
        return true;
    }
    if (choice < MidiFirstDevice)
        return false;
    const UINT id = choice - MidiFirstDevice;
    const auto role = midiRoleFor(midiDeviceName(id));
    return openMidiDevice(id, role, role == MidiRole::Surface);
}

void midiWindowData(HMIDIIN handle, unsigned packed) {
    const auto port = std::find_if(midiPorts.begin(), midiPorts.end(), [handle](const auto& input) {
        return input.handle && input.handle == handle;
    });
    if (port != midiPorts.end())
        midiData(packed, port->index);
}

void midiMenu() {
    if (host) {
        status = L"Entrée MIDI fournie par la piste VST3 de l’hôte.";
        return;
    }
    HMENU menu = createMidiInputMenu();
    if (!menu)
        return;
    POINT point{};
    GetCursorPos(&point);
    const UINT choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, point.x, point.y,
                                       0, window, nullptr);
    DestroyMenu(menu);
    if (choice && !applyMidiInputChoice(choice))
        MessageBoxW(window, status.c_str(), L"Entrée MIDI KICK", MB_OK | MB_ICONWARNING);
}

std::filesystem::path chooseMidiProfile() {
    std::vector<wchar_t> name(32768, 0);
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = window;
    dialog.lpstrFile = name.data();
    dialog.nMaxFile = DWORD(name.size());
    dialog.lpstrFilter = L"Profil MIDI KICK (*.kickmidi)\0*.kickmidi\0Tous les fichiers\0*.*\0\0";
    dialog.lpstrDefExt = L"kickmidi";
    dialog.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST;
    return GetOpenFileNameW(&dialog) ? std::filesystem::path(name.data()) : std::filesystem::path();
}

void importMidiProfile() {
    const auto source = chooseMidiProfile();
    if (source.empty())
        return;
    if (!loadMidiProfileFile(source)) {
        MessageBoxW(window, L"Ce fichier n'est pas un profil KICKMIDI valide (versions 1 à 7).",
                    L"Importer le profil MIDI", MB_OK | MB_ICONINFORMATION);
        return;
    }
    const bool saved = saveMidiProfile();
    status = L"Profil MIDI importé : " + source.filename().wstring() +
             (saved ? L" · conservé pour les prochains lancements."
                    : L" · chargé, mais copie permanente impossible.");
}

int melodicMidiPad(int channel, int note) const {
    const auto begin = midiPads.begin() + padGroup * lab::SurfacePads, end = begin + lab::SurfacePads;
    const auto mapped = std::find_if(begin, end, [&](const auto& pad) { return pad.matches(channel, note); });
    if (mapped != end)
        return int(mapped - begin);
    const int fallback = note - 36;
    return fallback >= 0 && fallback < lab::SurfacePads && begin[fallback].note < 0 ? fallback : -1;
}
