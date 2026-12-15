// SPDX-License-Identifier: AGPL-3.0-or-later
// Jeu : PAD PERFORM, KEYBOARD, CHORDS, NOTE REPEAT, FIXED VEL, SWING, LOOPER, SAMPLER (entrée audio).
// Fichier inclus dans la classe App de windows.cpp (fonctions membres uniquement).

void enterKeyboardMode() {
    if (surface.shift) {
        chooseRoutingNotesTrack();
        return;
    }
    const auto snapshot = engine.snapshot();
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    padMode = 1;
    if (sequence.editMelodyTrack < 0) {
        selectTrack(selected);
        engine.setTrackProgram(stepTrack, lab::ProgramType::Keygroup);
        engine.setMelodicSourcePad(selected);
    }
    engine.setPerformanceMode(lab::PerformanceMode::Chromatic);
    markProjectDirty();
    status = sequence.editMelodyTrack < 0
                 ? L"Keyboard · joue une hauteur, puis ouvre STEP pour la placer."
                 : L"Keyboard · piste " + number(sequence.editMelodyTrack + 1) + L".";
}

void showSurfacePadPerform(int display) {
    display = std::clamp(display, 0, 1);
    padMode = 1;
    auto snapshot = engine.snapshot();
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    const bool changed = sequence.sourcePad != selected || sequence.mode == lab::PerformanceMode::Drum;
    engine.setMelodicSourcePad(selected);
    if (sequence.mode == lab::PerformanceMode::Drum)
        engine.setPerformanceMode(lab::PerformanceMode::Chromatic);
    surface.bindDisplay(display, lab::DisplayModule::PadPerform, selected);
    surface.focusDisplay(display);
    if (changed)
        markProjectDirty();
    status = L"Pad Notes — les 16 pads jouent le sample source à des hauteurs différentes.";
}

void showSurfaceChords(int display) {
    const auto snapshot = engine.snapshot();
    if (snapshot.sequences[snapshot.sequence].mode == lab::PerformanceMode::Drum) {
        engine.setMelodicSourcePad(selected);
        engine.setPerformanceMode(lab::PerformanceMode::Major);
        markProjectDirty();
    }
    if (padMode != 2)
        engine.setNoteRepeat(false);
    padMode = 2;
    sequencerView = false;
    surface.bindDisplay(display, lab::DisplayModule::Chords);
    surface.focusDisplay(display);
    status = L"Chords — joue les pads. REC enregistre les accords avec NOTE REPEAT coupé.";
}

bool freeChordBank(const lab::SequenceData& sequence) const {
    return sequence.chords.bank == lab::ChordBank::Free;
}

double chordRatio(const lab::SequenceData& sequence, int knob) const {
    const auto& settings = sequence.chords;
    if (knob == 0)
        return int(settings.bank) / 2.;
    const bool free = freeChordBank(sequence);
    if (knob == 1)
        return free ? sequence.rootNote / 101. : (std::clamp(settings.tonic, 12, 84) - 12) / 72.;
    if (knob == 2)
        return (free ? sequence.mode == lab::PerformanceMode::Minor : settings.minor) ? 1. : 0.;
    return !free && settings.sevenths ? 1. : 0.;
}

void setChordRatio(int knob, double ratio) {
    const auto snapshot = engine.snapshot();
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    auto settings = sequence.chords;
    ratio = std::clamp(ratio, 0., 1.);
    if (knob == 0) {
        const auto bank = lab::ChordBank(int(std::lround(ratio * 2)));
        if (bank == settings.bank)
            return;
        if (settings.isDefault()) {
            settings.tonic = std::clamp(sequence.rootNote, 12, 84);
            settings.minor = sequence.mode == lab::PerformanceMode::Minor;
        }
        settings.bank = bank;
    } else if (freeChordBank(sequence)) {
        if (knob == 1)
            engine.setRootNote(int(std::lround(ratio * 101)));
        else if (knob == 2)
            engine.setPerformanceMode(ratio >= .5 ? lab::PerformanceMode::Minor
                                                  : lab::PerformanceMode::Major);
        else
            return;
    } else if (knob == 1)
        settings.tonic = 12 + int(std::lround(ratio * 72));
    else if (knob == 2)
        settings.minor = ratio >= .5;
    else
        settings.sevenths = ratio >= .5;
    engine.setChordSettings(settings);
    markProjectDirty();
}

std::wstring chordName(const lab::MelodyNotes& notes) const {
    if (notes[0] < 0)
        return L"—";
    std::wstring name = pitchName(notes[0]);
    if (notes[2] < 0)
        return name;
    const int third = notes[1] - notes[0], fifth = notes[2] - notes[0];
    if (fifth == 6)
        return name + (notes[3] >= 0 ? L"m7♭5" : L"dim");
    if (third == 3)
        name += L"m";
    if (notes[3] >= 0)
        name += notes[3] - notes[0] == 11 ? L"maj7" : L"7";
    return name;
}

std::wstring chordPitches(const lab::MelodyNotes& notes) const {
    std::wstring label;
    for (int note : notes)
        if (note >= 0) {
            if (!label.empty())
                label += L" ";
            label += noteName(note);
        }
    return label;
}

void openPerformancePage(lab::DisplayModule module) {
    const int display = surface.focusedDisplay;
    surface.bindDisplay(display, module);
    if (module == lab::DisplayModule::Swing)
        status = L"SWING · P1 règle la mesure du décalage. 50 % est droit.";
}

void showSampler() {
    surface.bindDisplay(surface.focusedDisplay, lab::DisplayModule::Sampler);
    status =
        L"SAMPLER · choisis une entrée audio, enregistre puis sauve la prise ou charge-la sur le pad actif.";
}

std::wstring inputDeviceName() const {
    WAVEINCAPSW caps{};
    return inputId != WAVE_MAPPER && waveInGetDevCapsW(inputId, &caps, sizeof(caps)) == MMSYSERR_NOERROR
               ? caps.szPname
               : L"Entrée Windows par défaut";
}

void runSamplerAction(int action) {
    if (host) {
        status =
            L"Le VST3 instrument reçoit le MIDI. Charge un WAV ou utilise le Looper pour capturer le mix.";
        return;
    }
    if (action == 0) {
        if (waveInput.recording()) {
            status = L"Arrête la prise avant de changer d'entrée.";
            return;
        }
        HMENU menu = CreatePopupMenu();
        if (!menu)
            return;
        AppendMenuW(menu, MF_STRING, 1, L"Entrée Windows par défaut");
        for (UINT index = 0; index < waveInGetNumDevs(); ++index) {
            WAVEINCAPSW caps{};
            if (waveInGetDevCapsW(index, &caps, sizeof(caps)) == MMSYSERR_NOERROR)
                AppendMenuW(menu, MF_STRING, index + 2, caps.szPname);
        }
        POINT point;
        GetCursorPos(&point);
        const int choice =
            TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, point.x, point.y, 0, window, nullptr);
        DestroyMenu(menu);
        if (choice)
            inputId = choice == 1 ? WAVE_MAPPER : UINT(choice - 2);
        return;
    }
    if (action == 1) {
        if (waveInput.recording()) {
            waveInput.stop(window);
            status = L"Prise terminée. Sauve le WAV ou charge-le sur un pad.";
            return;
        }
        if (waveInput.frames() > 0 && MessageBoxW(window, L"Remplacer la prise en mémoire ?", L"Sampler",
                                                  MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) != IDYES)
            return;
        const auto result = waveInput.start(window, inputId);
        if (result == MMSYSERR_NOERROR)
            status = L"Enregistrement audio en cours.";
        else {
            wchar_t message[256]{};
            waveInGetErrorTextW(result, message, UINT(std::size(message)));
            status = L"Entrée audio indisponible : " + std::wstring(message);
        }
        return;
    }
    if (waveInput.recording()) {
        status = L"Arrête la prise avant de la sauvegarder.";
        return;
    }
    std::string error;
    const auto file = engine.saveInputCapture(waveInput.data(), waveInput.channelCount(),
                                              (library / L"Enregistrements").u8string(), error);
    if (file.empty()) {
        status = wide(error);
        return;
    }
    if (action == 3) {
        if (!engine.load(selected, file, error, true)) {
            status = wide(error);
            return;
        }
        markProjectDirty();
        status = L"Prise chargée sur le pad " + padName(selected) + L".";
    } else
        status = L"WAV enregistré dans samples / Enregistrements.";
}

void showLooper() {
    const int display = surface.focusedDisplay;
    surface.bindDisplay(display, lab::DisplayModule::Looper);
    status = L"LOOPER · P1 choisit 1–16 mesures. REC démarre au prochain début de mesure.";
}

void runLooperAction(int action) {
    using Capture = lab::LoopCaptureState;
    const auto info = engine.loopCaptureInfo();
    if (action == 0 || action == 1) {
        if (info.state == Capture::Ready && action == 0 &&
            MessageBoxW(window, L"Remplacer la prise en mémoire ?", L"Looper",
                        MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) != IDYES)
            return;
        if (info.state == Capture::Armed || info.state == Capture::Recording) {
            engine.cancelLoopCapture();
            status = L"Capture annulée.";
            return;
        }
        if (!audio.running) {
            status = L"Active la sortie audio avant d'enregistrer le Looper.";
            return;
        }
        std::string error;
        if (!engine.armLoopCapture(looperBars, action == 1, error)) {
            status = wide(error);
            return;
        }
        if (!engine.snapshot().playing)
            engine.setPlaying(true);
        status = L"Capture armée pour le prochain début de mesure.";
    } else if (action == 2) {
        looperReverse = !looperReverse;
    } else {
        std::string error;
        const auto file =
            engine.saveLoopCapture((library / L"Enregistrements").u8string(), looperReverse, error);
        if (file.empty()) {
            status = wide(error);
            return;
        }
        status = L"Boucle WAV enregistrée dans samples / Enregistrements.";
    }
}

bool isSurfacePerformancePage(lab::DisplayModule module) const {
    return module == lab::DisplayModule::NoteRepeat || module == lab::DisplayModule::FixedVelocity ||
           module == lab::DisplayModule::Swing || module == lab::DisplayModule::Variation ||
           module == lab::DisplayModule::Looper || module == lab::DisplayModule::Sampler ||
           module == lab::DisplayModule::Metronome || module == lab::DisplayModule::LoopPoints ||
           module == lab::DisplayModule::Volume;
}

void setSwingKnob(int knob, double ratio) {
    if (knob == 0) {
        engine.setSequenceSwing(50 + int(std::lround(ratio * 25)));
        markProjectDirty();
    }
    return;
}

void setPadPerformKnob(int knob, double ratio) {
    auto snapshot = engine.snapshot();
    if (knob == 0)
        engine.setPerformanceMode(lab::PerformanceMode(std::clamp(int(std::lround(ratio * 3)), 0, 3)));
    else if (knob == 1) {
        const int source = std::clamp(int(std::lround(ratio * 15)), 0, 15);
        if (snapshot.sequences[snapshot.sequence].editMelodyTrack >= 0)
            engine.selectMelodyTrack(source);
        else
            engine.setMelodicSourcePad(source);
    } else if (knob == 2)
        engine.setRootNote(24 + std::clamp(int(std::lround(ratio * 60)), 0, 60));
    else
        engine.setViewBar(
            std::clamp(int(std::lround(ratio * (snapshot.sequences[snapshot.sequence].bars - 1))), 0,
                       snapshot.sequences[snapshot.sequence].bars - 1));
    if (knob < 3)
        markProjectDirty();
    return;
}

void turnSwingKnob(int knob, int delta) {
    if (knob == 0) {
        const auto snapshot = engine.snapshot();
        engine.setSequenceSwing(snapshot.sequences[snapshot.sequence].swing + delta);
        markProjectDirty();
    }
    return;
}

void turnNoteRepeatKnob(int knob, int delta) {
    if (knob == 0)
        engine.setRepeatDivision(delta > 0 ? engine.snapshot().repeatDivision * 2
                                           : std::max(4, engine.snapshot().repeatDivision / 2));
    return;
}

void turnChordsKnob(int knob, int delta) {
    const auto snapshot = engine.snapshot();
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    const double step = knob == 0 ? .5 : knob == 1 ? 1. / (freeChordBank(sequence) ? 101. : 72.) : 1.;
    setChordRatio(knob, chordRatio(sequence, knob) + delta * step);
    return;
}

void turnPadPerformKnob(int knob, int delta) {
    auto snapshot = engine.snapshot();
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    if (knob == 0)
        engine.setPerformanceMode(
            lab::PerformanceMode(std::clamp(int(sequence.mode) + (delta > 0 ? 1 : -1), 0, 3)));
    else if (knob == 1) {
        const int source = std::clamp(sequence.melodySourceTrack() + (delta > 0 ? 1 : -1), 0, 15);
        if (sequence.editMelodyTrack >= 0)
            engine.selectMelodyTrack(source);
        else
            engine.setMelodicSourcePad(source);
    } else if (knob == 2)
        engine.setRootNote(sequence.rootNote + (delta > 0 ? 1 : -1));
    else
        engine.setViewBar(snapshot.viewBar + (delta > 0 ? 1 : -1));
    if (knob < 3)
        markProjectDirty();
    return;
}

void moveChordsMenu(int dx, int dy) {
    if (dx)
        turnSurfaceQLink(surface.focusedDisplay, 0, dx);
    if (dy)
        turnSurfaceQLink(surface.focusedDisplay, 1, -dy);
    return;
}

void movePadPerformMenu(int dx, int dy) {
    if (dx)
        turnSurfaceQLink(surface.focusedDisplay, 0, dx);
    if (dy)
        turnSurfaceQLink(surface.focusedDisplay, 2, -dy);
    return;
}

void paintPerformancePageDisplay(HDC dc, const lab::Snapshot& snapshot, Box& box,
                                 const lab::DisplayBinding& binding) {
    std::wstring title, first, second, third;
    if (binding.module == lab::DisplayModule::NoteRepeat) {
        title = L"NOTE REPEAT / ARP";
        first = snapshot.noteRepeat ? (snapshot.arpeggiator ? L"ARP ACTIF" : L"REPEAT ACTIF") : L"DÉSACTIVÉ";
        second = L"DIVISION 1/" + number(snapshot.repeatDivision);
        third = L"Choisis une division, puis maintiens un pad ou une touche.";
    } else if (binding.module == lab::DisplayModule::FixedVelocity) {
        title = L"FIXED VELOCITY";
        first = fixedVelocity ? L"VÉLOCITÉ FIXE · " + number(fixedVelocity) : L"VÉLOCITÉ MIDI ACTIVE";
        second = L"P1 règle la valeur de 1 à 127. 0 rétablit la vélocité du jeu.";
        third = L"Les événements déjà enregistrés restent à leur valeur.";
    } else if (binding.module == lab::DisplayModule::Sampler) {
        title = L"SAMPLER · ENTRÉE AUDIO";
        first = waveInput.recording()    ? L"ENREGISTREMENT"
                : waveInput.frames() > 0 ? L"PRISE DISPONIBLE"
                                         : L"PRÊT";
        first += L" · " + number(waveInput.frames() / lab::Rate) + L" s";
        second = inputDeviceName();
        third =
            L"REC / STOP capture jusqu’à 60 secondes. SAUVER WAV et CHARGER PAD écrivent dans samples / Enregistrements.";
    } else if (binding.module == lab::DisplayModule::LoopPoints) {
        const auto& sequence = snapshot.sequences[snapshot.sequence];
        title = L"BOUCLE · PATTERN " + number(snapshot.sequence + 1);
        first = sequence.loopEnd ? L"MESURES " + number(sequence.firstPlaybackBar() + 1) + L"–" +
                                       number(sequence.endPlaybackBar())
                                 : L"PATTERN ENTIER";
        second = L"P1 · DÉBUT    P2 · FIN    P3 · MESURE " + number(snapshot.viewBar + 1);
        third = L"Début et fin limitent la lecture du pattern et son export WAV.";
    } else if (binding.module == lab::DisplayModule::Metronome) {
        const auto& met = snapshot.metronome;
        title = L"MÉTRONOME";
        first = snapshot.countInBeats ? L"DÉCOMPTE · " + number(snapshot.countInBeats)
                                      : std::array<const wchar_t*, 4>{L"COUPÉ", L"LECTURE", L"ENREGISTREMENT",
                                                                      L"LECTURE + REC"}[int(met.mode)];
        second =
            L"P1 · MODE    P2 · " + (met.division ? L"1/" + number(met.division) : L"TEMPS DE LA MESURE");
        third = L"P3 · NIVEAU " + decimal(met.level * 100, 0) + L" %     P4 · DÉCOMPTE " +
                number(met.countInBars) + L" mesure(s)";
    } else if (binding.module == lab::DisplayModule::Looper) {
        const auto capture = engine.loopCaptureInfo();
        title = L"LOOPER · SORTIE KICK";
        const std::array<const wchar_t*, 4> states = {L"PRÊT", L"ATTENTE DU DÉBUT DE MESURE",
                                                      L"ENREGISTREMENT", L"PRISE DISPONIBLE"};
        first = states[int(capture.state)];
        if (capture.total)
            first += L" · " + number(100 * capture.frames / capture.total) + L" %";
        second = L"P1 · " + number(looperBars) + L" mesure(s)     REVERSE " +
                 std::wstring(looperReverse ? L"ON" : L"OFF");
        third =
            (capture.canUndo || capture.canRedo)
                ? L"SHIFT affiche UNDO et REDO pour revenir aux prises précédentes."
                : L"REC prend le mix. OVERDUB ajoute une prise. SAUVER écrit le WAV dans les enregistrements.";
    } else if (binding.module == lab::DisplayModule::Swing) {
        title = L"SWING · PATTERN " + number(snapshot.sequence + 1);
        first = number(snapshot.sequences[snapshot.sequence].swing) + L" %";
        second = L"P1 · 50 % droit, jusqu’à 75 %";
        third = L"Décale une double croche sur deux et conserve la longueur de la boucle.";
    } else {
        title = L"VARIATION RYTHMIQUE";
        first =
            L"Source " + number(variationSource + 1) + L" → Destination " + number(variationDestination + 1);
        second = L"P2 · PISTE " + number(stepTrack + 1) + L"    P3 · " + number(variationFills) +
                 L" AJOUT(S) PAR MESURE";
        third = L"P1 choisit la destination. GÉNÉRER ajoute des coups légers sur des contretemps libres.";
    }
    text(dc, {box.x + 14, box.y + 9, 520, 24}, title, 12, accent, FW_SEMIBOLD);
    text(dc, {box.x + 14, box.y + 66, 520, 40}, first, 18, ink, FW_BOLD);
    text(dc, {box.x + 14, box.y + 117, 520, 37}, second, 11, ink);
    text(dc, {box.x + 14, box.y + 173, 520, 53}, third, 10, muted, FW_NORMAL, DT_LEFT | DT_WORDBREAK);
    return;
}

void paintChordsDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box, bool& focused) {
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    const auto& settings = sequence.chords;
    const bool free = freeChordBank(sequence);
    const bool minor = free ? sequence.mode == lab::PerformanceMode::Minor : settings.minor;
    static const std::array<const wchar_t*, 3> banks = {L"Triades libres", L"Degrés de la gamme",
                                                        L"Progressions"};
    text(dc, {box.x + 14, box.y + 9, 360, 24}, L"PAD PERFORM  ·  CHORDS", 12, focused ? accent : muted,
         FW_SEMIBOLD);
    fill(dc, {box.x + 14, box.y + 39, box.w - 28, 1}, line);
    const std::array<const wchar_t*, 4> labels = {L"Banque", L"Tonique", L"Gamme", L"Voix"};
    const std::array<std::wstring, 4> values = {
        banks[int(settings.bank)], noteName(free ? sequence.rootNote : settings.tonic),
        minor ? L"Mineure naturelle" : L"Majeure", !free && settings.sevenths ? L"Septième" : L"Triade"};
    for (int knob = 0; knob < 4; ++knob) {
        const int y = box.y + 48 + knob * 50;
        fill(dc, {box.x + 14, y, box.w - 28, 42}, knob % 2 ? RGB(18, 31, 35) : RGB(17, 28, 33));
        text(dc, {box.x + 24, y, 42, 42}, L"P" + number(display * 4 + knob + 1), 10, accent, FW_SEMIBOLD);
        text(dc, {box.x + 68, y, 175, 42}, labels[knob], 10, muted);
        text(dc, {box.x + 252, y, 262, 42}, values[knob], 11, ink, FW_SEMIBOLD,
             DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }
    if (settings.bank == lab::ChordBank::Progressions) {
        text(dc, {box.x + 14, box.y + 247, box.w - 28, 17}, L"PADS 1–4  I–V–VI–IV      5–8  VI–IV–I–V", 9,
             muted);
        text(dc, {box.x + 14, box.y + 265, box.w - 28, 17}, L"PADS 9–12  II–V–I–VI      13–16  I–VI–II–V", 9,
             muted);
    }
    return;
}

void paintPadPerformDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box, bool& focused) {
    const auto& sequence = snapshot.sequences[snapshot.sequence];
    text(dc, {box.x + 14, box.y + 9, 360, 24},
         L"ÉCRAN " + std::wstring(display ? L"B" : L"A") + L"  ·  PAD NOTES / KEYGROUP", 12,
         focused ? accent : muted, FW_SEMIBOLD);
    fill(dc, {box.x + 14, box.y + 39, box.w - 28, 1}, RGB(34, 48, 57));
    const std::array<std::wstring, 4> labels = {
        L"Type", sequence.editMelodyTrack >= 0 ? L"Piste notes" : L"Sample source", L"Note racine",
        L"Mesure affichée"};
    const std::array<std::wstring, 4> values = {
        performanceModeName(sequence.mode),
        sequence.editMelodyTrack >= 0
            ? number(sequence.editMelodyTrack + 1)
            : L"Pad " + padName(sequence.sourcePad) + L" · " + wide(snapshot.names[sequence.sourcePad]),
        noteName(sequence.rootNote), number(snapshot.viewBar + 1) + L" / " + number(sequence.bars)};
    for (int knob = 0; knob < 4; ++knob) {
        const int y = box.y + 48 + knob * 55;
        fill(dc, {box.x + 14, y, box.w - 28, 46}, knob % 2 ? RGB(18, 31, 35) : RGB(17, 28, 33));
        text(dc, {box.x + 24, y, 42, 46}, L"P" + number(display * 4 + knob + 1), 10, accent, FW_SEMIBOLD);
        text(dc, {box.x + 68, y, 144, 46}, labels[knob], 10, muted);
        text(dc, {box.x + 210, y, 216, 46}, values[knob], 11, ink, FW_SEMIBOLD,
             DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    return;
}

void activateChordsSoft(int soft) {
    if (soft < 3)
        setChordRatio(0, soft / 2.);
    else
        showSurfaceListEdit();
    return;
}

void activatePadPerformSoft(int display, int soft) {
    if (soft == 0)
        showSurfaceChords(display);
    else if (soft == 1)
        showSequencerView();
    else if (soft == 2)
        showSurfaceListEdit();
    else
        showSurfaceMenu(display);
    return;
}

void activateLooperSoft(int soft) {
    if (surface.shift && soft < 2) {
        const bool redo = soft == 1;
        const bool changed = engine.stepLoopHistory(redo);
        status = changed ? (redo ? L"Prise rétablie." : L"Prise annulée.")
                         : (redo ? L"Aucune prise à rétablir." : L"Aucune prise à annuler.");
    } else
        runLooperAction(soft);
    return;
}

void openNoteRepeat() {
    const auto snapshot = engine.snapshot();
    engine.setNoteRepeat(!snapshot.noteRepeat, melodicPadMode());
    openPerformancePage(lab::DisplayModule::NoteRepeat);
    status = L"NOTE REPEAT / ARP · choisis 1/4, 1/8, 1/16 ou 1/32, puis maintiens un pad ou une touche.";
}

void openFixedVelocity() {
    fixedVelocity = fixedVelocity ? 0 : 127;
    openPerformancePage(lab::DisplayModule::FixedVelocity);
}
