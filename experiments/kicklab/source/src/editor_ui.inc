// SPDX-License-Identifier: AGPL-3.0-or-later
// App member functions; coordinates share the same scalable canvas as the pads.
enum EditorParameter {
    EditorVolume = 1,
    EditorTune,
    EditorFade
};
static constexpr int InsertKnobBase = 10;
static constexpr int EditorOffsetX = 200;
int editorDrag = 0, editorDragStartY = 0, selectedInsert = 0, editorInsertPage = 0;
double editorDragStartRatio = 0;
int chopProgram = -1, chopPad = -1;
std::string chopSource;
std::vector<double> chopMarkers;
static constexpr int SampleEditorActions = 7;
Box sampleEditorActionBox(int index) const {
    return {28 + index * 165, 752, 157, 42};
}
Box sampleProcessBox() const {
    return {922, 690, 250, 42};
}
bool manualChop(const lab::Snapshot& snapshot) const {
    return chopProgram == snapshot.program && chopPad == selected && !chopSource.empty() &&
           chopSource == snapshot.paths[selected];
}
void clearManualChop() {
    chopProgram = chopPad = -1;
    chopSource.clear();
    chopMarkers.clear();
}
void openSampleEditor() {
    tab = 1;
    status = L"Couche principale : place les marqueurs sur la forme d'onde, puis choisis une action.";
}
void runSampleEditorAction(int index) {
    if (index == 6) {
        auto snapshot = std::make_unique<lab::Snapshot>();
        engine.snapshotInto(*snapshot);
        const int sourceProgram = snapshot->program, sourceSequence = snapshot->sequence,
                  sourcePad = selected;
        const auto sourcePath = snapshot->paths[sourcePad];
        const bool manual = manualChop(*snapshot);
        const bool canWrite = manual && !chopMarkers.empty();
        HMENU menu = CreatePopupMenu();
        if (!menu)
            return;
        for (int offset : {0, 1000}) {
            HMENU submenu = CreatePopupMenu();
            if (!submenu)
                continue;
            for (int count : {4, 8, 16})
                AppendMenuW(submenu, MF_STRING, offset + count,
                            (number(count) + L" tranches égales").c_str());
            AppendMenuW(submenu, MF_SEPARATOR, 0, nullptr);
            for (int division : {4, 8, 16})
                AppendMenuW(submenu, MF_STRING, offset + 100 + division,
                            (L"Au tempo source · 1/" + number(division)).c_str());
            AppendMenuW(submenu, MF_SEPARATOR, 0, nullptr);
            for (int threshold : {12, 24, 36})
                AppendMenuW(submenu, MF_STRING, offset + 200 + threshold,
                            (L"Attaques · −" + number(threshold) + L" dBFS").c_str());
            AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(submenu),
                        offset ? L"Nouveau Program depuis les tranches" : L"Créer des WAV");
        }
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, 300,
                    manual ? L"Quitter la découpe manuelle" : L"Poser des marqueurs de coupe");
        if (manual) {
            AppendMenuW(menu, MF_STRING | (canWrite ? 0 : MF_GRAYED), 301,
                        L"Exporter les tranches manuelles");
            AppendMenuW(menu, MF_STRING | (canWrite ? 0 : MF_GRAYED), 1301,
                        L"Assigner les tranches manuelles à un Program");
        }
        POINT point;
        GetCursorPos(&point);
        const int choice =
            TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, point.x, point.y, 0, window, nullptr);
        DestroyMenu(menu);
        if (!choice)
            return;
        engine.snapshotInto(*snapshot);
        if (snapshot->program != sourceProgram || snapshot->sequence != sourceSequence ||
            selected != sourcePad || snapshot->paths[sourcePad] != sourcePath) {
            status = L"Le pad ou le Program a changé pendant la sélection. Rouvre le menu de découpe.";
            return;
        }
        if (choice == 300) {
            clearManualChop();
            if (!manual) {
                chopProgram = sourceProgram;
                chopPad = sourcePad;
                chopSource = sourcePath;
                status =
                    L"Clic sur l’onde pour poser un marqueur. Clic droit près d’un marqueur pour le retirer.";
            } else
                status = L"Les poignées de début et de fin sont de nouveau actives.";
            return;
        }
        const bool assign = choice >= 1000;
        const int operation = choice % 1000;
        const auto mode = operation >= 200   ? lab::SampleSplitMode::Threshold
                          : operation >= 100 ? lab::SampleSplitMode::Beat
                                             : lab::SampleSplitMode::Equal;
        const auto previousCursor = SetCursor(LoadCursor(nullptr, IDC_WAIT));
        std::string error;
        const auto folder = (library / L"Editions" / L"Tranches").u8string();
        int program = -1;
        int count = 0;
        if (operation == 301)
            count = engine.splitSampleAtMarkers(selected, chopMarkers, folder, assign ? &program : nullptr,
                                                error);
        else if (assign)
            count = engine.assignSampleSlices(selected, mode, operation % 100, folder, program, error);
        else
            count = engine.splitSampleRegion(selected, mode, operation % 100, folder, error);
        SetCursor(previousCursor);
        if (!count) {
            status = wide(error);
            return;
        }
        if (!assign) {
            status = number(count) + L" WAV créés dans samples / Editions / Tranches.";
            return;
        }
        engine.assignProgramToSequence(sourceSequence, program);
        clearManualChop();
        tab = 0;
        showSurfacePrograms();
        status = number(count) + L" tranches sur les premiers pads du Program " + number(program + 1) +
                 (snapshot->playing ? L" · activation à la fin de la boucle." : L".");
        markProjectDirty();
        return;
    }
    if (index == 4) {
        engine.trigger(selected);
        return;
    }
    using Action = lab::SampleEditAction;
    constexpr Action regionActions[] = {Action::KeepRegion, Action::Reverse, Action::FadeIn, Action::FadeOut};
    constexpr Action processes[] = {Action::DeleteRegion, Action::Silence, Action::Normalize,
                                    Action::StereoToMono, Action::StretchToTempo};
    Action action = Action::KeepRegion;
    if (index >= 7) {
        HMENU menu = CreatePopupMenu();
        if (!menu)
            return;
        const auto snapshot = engine.snapshot();
        const auto& edit = snapshot.edits[selected];
        const std::wstring stretch =
            L"Étirement " + decimal(edit.sourceBpm, 1) + L" → " +
            decimal(snapshot.tempoAtBar(snapshot.sequence,
                                        snapshot.playing ? snapshot.playBar : snapshot.viewBar),
                    1) +
            L" BPM (hauteur préservée)";
        const wchar_t* labels[] = {L"Supprimer la région", L"Silencer la région", L"Normaliser la région",
                                   L"Convertir la région en mono", stretch.c_str()};
        for (int item = 0; item < 5; ++item)
            AppendMenuW(menu, MF_STRING, item + 1, labels[item]);
        POINT point;
        GetCursorPos(&point);
        const int choice =
            TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, point.x, point.y, 0, window, nullptr);
        DestroyMenu(menu);
        if (!choice)
            return;
        action = processes[choice - 1];
    } else if (index < 4)
        action = regionActions[index];
    const auto previousCursor = SetCursor(LoadCursor(nullptr, IDC_WAIT));
    std::string error;
    const bool undo = index == 5;
    const bool success = undo
                             ? engine.undoSampleEdit(selected, error)
                             : engine.editSample(selected, action, (library / L"Editions").u8string(), error);
    SetCursor(previousCursor);
    if (success) {
        markProjectDirty();
        paintSnapshotDirty = true;
        status = undo ? L"Édition annulée. Le sample précédent est de nouveau sur ce pad."
                      : L"WAV créé dans samples / Editions et chargé sur le pad " + padName(selected) + L".";
    } else {
        status = wide(error);
    }
}
Box editorKnob(int id) const {
    if (id <= EditorFade)
        return {40 + (id - 1) * 180, 474, 172, 158};
    return {622 + ((id - InsertKnobBase) % 3) * 176, 556, 172, 104};
}
Box insertSlotBox(int slot) const {
    return {622 + slot * 132, 476, 126, 34};
}
Box insertEffectBox() const {
    return {622, 516, 226, 34};
}
Box insertBypassBox() const {
    return {858, 516, 140, 34};
}
Box insertsBypassBox() const {
    return {1008, 516, 142, 34};
}
Box editorInsertPreviousBox() const {
    return {1036, 440, 46, 26};
}
Box editorInsertNextBox() const {
    return {1090, 440, 46, 26};
}
double editorRatio(const lab::PadEdit& edit, int id) const {
    if (id == EditorVolume)
        return edit.gain / 2;
    if (id == EditorTune)
        return (edit.semitones + 24) / 48;
    return edit.fadeMs / 20;
}
void setEditorRatio(lab::PadEdit& edit, int id, double ratio) {
    ratio = std::clamp(ratio, 0., 1.);
    if (id == EditorVolume)
        edit.gain = ratio * 2;
    else if (id == EditorTune)
        edit.semitones = std::round(ratio * 48) - 24;
    else if (id == EditorFade)
        edit.fadeMs = ratio * 20;
}
std::wstring insertName(lab::InsertEffect effect) const {
    return wide(lab::insertEffectName(effect));
}
std::wstring insertSlotName(int slot, const lab::InsertState& insert) const {
    std::wstring name = insert.effect == lab::InsertEffect::None ? L"Vide" : insertName(insert.effect);
    return number(slot + 1) + L"  " + name +
           (insert.bypass && insert.effect != lab::InsertEffect::None ? L"  B" : L"");
}
bool insertUsesBipolarPercent(lab::InsertEffect effect, int parameter) const {
    return parameter == 1 && (effect == lab::InsertEffect::Lowpass || effect == lab::InsertEffect::Highpass);
}
std::wstring insertValue(lab::InsertEffect effect, int parameter, double value) const {
    if (insertUsesBipolarPercent(effect, parameter))
        return decimal(value * 200 - 100, 0) + L" %";
    return decimal(value * 100, 0) + L" %";
}
int chooseInsertEffect() {
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, 800, L"Aucun effet");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    std::vector<std::string> categories;
    for (const auto& info : lab::insertEffectCatalog())
        if (std::find(categories.begin(), categories.end(), info.category) == categories.end())
            categories.emplace_back(info.category);
    for (const auto& category : categories) {
        HMENU submenu = CreatePopupMenu();
        for (const auto& info : lab::insertEffectCatalog())
            if (category == info.category)
                AppendMenuW(submenu, MF_STRING, 800 + int(info.effect), wide(info.name).c_str());
        AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(submenu), wide(category).c_str());
    }
    POINT p;
    GetCursorPos(&p);
    const int choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, p.x, p.y, 0, window, nullptr);
    DestroyMenu(menu);
    return choice >= 800 && choice < 800 + int(lab::InsertEffect::Count) ? choice - 800 : -1;
}
void insertMenu() {
    const int effect = chooseInsertEffect();
    if (effect < 0)
        return;
    engine.setInsertEffect(selected, selectedInsert, lab::InsertEffect(effect));
    markProjectDirty();
    arrangeSurfaceInsertPages(selected, selectedInsert, surface.focusedDisplay);
}
void editorPointer(int x, int y) {
    x -= EditorOffsetX;
    auto s = engine.snapshot();
    auto edit = s.edits[selected];
    if (editorDrag == 6 || editorDrag == 7) {
        double p = std::clamp((x - 52) / 1096., 0., 1.);
        if (editorDrag == 6)
            edit.start = std::min(p, edit.end - .001);
        else
            edit.end = std::max(p, edit.start + .001);
        engine.setEdit(selected, edit);
        markProjectDirty();
    } else if (editorDrag >= EditorVolume && editorDrag <= EditorFade) {
        setEditorRatio(edit, editorDrag, editorDragStartRatio + (editorDragStartY - y) / 140.);
        engine.setEdit(selected, edit);
        markProjectDirty();
    } else if (editorDrag >= InsertKnobBase) {
        engine.setInsertParameter(selected, selectedInsert, editorDrag - InsertKnobBase,
                                  editorDragStartRatio + (editorDragStartY - y) / 120.);
        markProjectDirty();
    }
}
bool editorWheel(int x, int y, int delta) {
    if (tab != 1)
        return false;
    x -= EditorOffsetX;
    auto s = engine.snapshot();
    auto edit = s.edits[selected];
    for (int id = EditorVolume; id <= EditorFade; ++id)
        if (editorKnob(id).contains(x, y)) {
            double step = id == EditorTune ? 1. / 48. : .01;
            setEditorRatio(edit, id, editorRatio(edit, id) + (delta > 0 ? step : -step));
            engine.setEdit(selected, edit);
            markProjectDirty();
            return true;
        }
    auto effect = edit.inserts[selectedInsert].effect;
    int count = lab::insertParameterCount(effect), first = editorInsertPage * 3;
    for (int parameter = first; parameter < std::min(count, first + 3); ++parameter)
        if (editorKnob(InsertKnobBase + parameter).contains(x, y)) {
            engine.setInsertParameter(selected, selectedInsert, parameter,
                                      edit.inserts[selectedInsert].parameters[parameter] +
                                          (delta > 0 ? .01 : -.01));
            markProjectDirty();
            return true;
        }
    return false;
}
void editorClick(int x, int y, bool right) {
    x -= EditorOffsetX;
    for (int p = 0; p < 16; ++p)
        if (Box{28 + p * 71, 110, 65, 42}.contains(x, y)) {
            selectPad(p);
            if (right)
                sampleMenu();
            else
                dispatch({lab::SurfaceAction::PadPress, p});
            return;
        }
    for (int index = 0; index < SampleEditorActions; ++index) {
        if (sampleEditorActionBox(index).contains(x, y)) {
            if (!right)
                runSampleEditorAction(index);
            return;
        }
    }
    const auto snapshot = engine.snapshot();
    const auto& edit = snapshot.edits[selected];
    if (sampleProcessBox().contains(x, y)) {
        if (!right && snapshot.layers[selected][0].loaded)
            runSampleEditorAction(7);
        return;
    }
    for (int slot = 0; slot < lab::InsertSlots; ++slot)
        if (insertSlotBox(slot).contains(x, y)) {
            selectedInsert = slot;
            editorInsertPage = 0;
            return;
        }
    if (insertEffectBox().contains(x, y)) {
        insertMenu();
        editorInsertPage = 0;
        return;
    }
    if (insertBypassBox().contains(x, y) && edit.inserts[selectedInsert].effect != lab::InsertEffect::None) {
        engine.setInsertBypass(selected, selectedInsert, !edit.inserts[selectedInsert].bypass);
        markProjectDirty();
        return;
    }
    if (insertsBypassBox().contains(x, y)) {
        engine.setInsertsBypass(selected, !edit.insertsBypass);
        markProjectDirty();
        return;
    }
    if (Box{44, 226, 1112, 150}.contains(x, y)) {
        const double point = (x - 52) / 1096.;
        if (manualChop(snapshot)) {
            constexpr double hit = 7. / 1096.;
            const auto existing = std::find_if(chopMarkers.begin(), chopMarkers.end(),
                                               [&](double marker) { return std::abs(marker - point) < hit; });
            if (right) {
                if (existing != chopMarkers.end())
                    chopMarkers.erase(existing);
            } else if (existing == chopMarkers.end() && point > edit.start + hit && point < edit.end - hit) {
                chopMarkers.insert(std::lower_bound(chopMarkers.begin(), chopMarkers.end(), point), point);
            }
            status =
                number(int(chopMarkers.size())) + L" marqueur(s) · ouvre Découper pour exporter ou assigner.";
            return;
        }
        editorDrag = std::abs(point - edit.start) <= std::abs(point - edit.end) ? 6 : 7;
    } else
        for (int id = EditorVolume; id <= EditorFade; ++id)
            if (editorKnob(id).contains(x, y)) {
                editorDrag = id;
                editorDragStartY = y;
                editorDragStartRatio = editorRatio(edit, id);
                break;
            }
    const int effectPages =
        std::max(1, (lab::insertParameterCount(edit.inserts[selectedInsert].effect) + 2) / 3);
    if (editorInsertPreviousBox().contains(x, y)) {
        editorInsertPage = std::max(0, editorInsertPage - 1);
        return;
    }
    if (editorInsertNextBox().contains(x, y)) {
        editorInsertPage = std::min(effectPages - 1, editorInsertPage + 1);
        return;
    }
    if (!editorDrag) {
        int count = lab::insertParameterCount(edit.inserts[selectedInsert].effect),
            first = editorInsertPage * 3;
        for (int parameter = first; parameter < std::min(count, first + 3); ++parameter)
            if (editorKnob(InsertKnobBase + parameter).contains(x, y)) {
                editorDrag = InsertKnobBase + parameter;
                editorDragStartY = y;
                editorDragStartRatio = edit.inserts[selectedInsert].parameters[parameter];
                break;
            }
    }
    if (editorDrag) {
        SetCapture(window);
        if (editorDrag == 6 || editorDrag == 7)
            editorPointer(x + EditorOffsetX, y);
        return;
    }
    if (Box{28, 690, 200, 42}.contains(x, y)) {
        engine.setEdit(selected, {});
        markProjectDirty();
    } else if (Box{244, 690, 180, 42}.contains(x, y))
        sampleMenu();
    else if (Box{440, 690, 200, 42}.contains(x, y))
        project(true);
    else if (Box{656, 690, 250, 42}.contains(x, y))
        savePadToLibrary();
}
std::wstring decimal(double value, int precision = 2) const {
    wchar_t buffer[64];
    std::swprintf(buffer, 64, L"%.*f", precision, value);
    return buffer;
}
void paintEditorKnob(HDC dc, int id, const std::wstring& name, const std::wstring& value, double ratio) {
    auto b = editorKnob(id);
    bool compact = id >= InsertKnobBase;
    ratio = std::clamp(ratio, 0., 1.);
    text(dc, {b.x, b.y, b.w, 20}, name, compact ? 11 : 13, ink, FW_SEMIBOLD,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    int cx = b.x + b.w / 2, cy = b.y + (compact ? 48 : 69), r = compact ? 25 : 35;
    HBRUSH brush = CreateSolidBrush(RGB(31, 38, 50));
    HPEN edge = CreatePen(PS_SOLID, 2, line);
    auto oldB = SelectObject(dc, brush), oldP = SelectObject(dc, edge);
    Ellipse(dc, cx - r, cy - r, cx + r, cy + r);
    SelectObject(dc, oldB);
    SelectObject(dc, oldP);
    DeleteObject(brush);
    DeleteObject(edge);
    constexpr double pi = 3.14159265358979323846;
    double angle = (135. + 270. * ratio) * pi / 180.;
    int x2 = cx + int(std::cos(angle) * (r - 8)), y2 = cy + int(std::sin(angle) * (r - 8));
    HPEN mark = CreatePen(PS_SOLID, compact ? 3 : 4, accent);
    oldP = SelectObject(dc, mark);
    MoveToEx(dc, cx, cy, nullptr);
    LineTo(dc, x2, y2);
    SelectObject(dc, oldP);
    DeleteObject(mark);
    round(dc, {cx - 3, cy - 3, 6, 6}, ink, ink);
    text(dc, {b.x, b.y + (compact ? 76 : 112), b.w, 24}, value, compact ? 11 : 13, accent, FW_SEMIBOLD,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}
void paintEditor(HDC dc, const lab::Snapshot& s) {
    const auto& edit = s.edits[selected];
    for (int p = 0; p < 16; ++p)
        button(dc, {28 + p * 71, 110, 65, 42}, L"PAD " + padName(p), p == selected);
    round(dc, {28, 174, 1144, 240}, panel);
    text(dc, {48, 184, 810, 30}, L"PAD " + padName(selected) + L" / " + wide(s.names[selected]), 20,
         padColor(selected), FW_SEMIBOLD);
    text(dc, {914, 184, 232, 30}, decimal(s.durations[selected], 3) + L" s  ·  48 kHz", 13, muted, FW_NORMAL,
         DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    const int a = 52 + int(edit.start * 1096), b = 52 + int(edit.end * 1096);
    fill(dc, {52, 234, 1096, 132}, RGB(17, 22, 30));
    fill(dc, {a, 234, std::max(1, b - a), 132}, RGB(27, 50, 52));
    const auto& wave = s.waveforms[selected];
    if (wave.empty())
        text(dc, {70, 260, 1058, 64}, L"Charger un WAV pour régler sa zone de lecture", 18, muted, FW_NORMAL,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    else
        for (int i = 0; i < int(wave.size()); ++i) {
            int x = 52 + i * 1096 / int(wave.size());
            int h = std::max(1, int(wave[i] * 58));
            fill(dc, {x, 300 - h, 3, h * 2}, x >= a && x < b ? padColor(selected) : RGB(64, 77, 95));
        }
    fill(dc, {a, 230, 2, 140}, accent);
    fill(dc, {b - 2, 230, 2, 140}, accent);
    round(dc, {a - 7, 228, 14, 12}, accent, accent);
    round(dc, {b - 7, 360, 14, 12}, accent, accent);
    if (s.active[selected]) {
        int head = 52 + int(s.progress[selected] * 1096);
        fill(dc, {head, 236, 1, 128}, ink);
    }
    const bool manual = manualChop(s);
    if (manual) {
        const COLORREF marker = RGB(250, 177, 76);
        for (double point : chopMarkers) {
            const int position = 52 + int(point * 1096);
            fill(dc, {position, 234, 2, 132}, marker);
        }
    }
    text(dc, {52, 377, 510, 25},
         L"DÉBUT  " + decimal(edit.start * s.durations[selected], 3) + L" s  /  " +
             decimal(edit.start * 100, 1) + L" %",
         13, accent);
    text(dc, {650, 377, 498, 25},
         L"FIN  " + decimal(edit.end * s.durations[selected], 3) + L" s  /  " + decimal(edit.end * 100, 1) +
             L" %",
         13, accent, FW_NORMAL, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    round(dc, {28, 430, 560, 236}, panel);
    text(dc, {48, 441, 510, 24}, L"LECTURE DU PAD", 15, ink, FW_SEMIBOLD);
    paintEditorKnob(dc, EditorVolume, L"Volume", decimal(edit.gain * 100, 0) + L" %", edit.gain / 2);
    paintEditorKnob(dc, EditorTune, L"Accordage",
                    (edit.semitones >= 0 ? L"+" : L"") + decimal(edit.semitones, 0) + L" demi-tons",
                    (edit.semitones + 24) / 48);
    paintEditorKnob(dc, EditorFade, L"Fondus début / fin", decimal(edit.fadeMs, 1) + L" ms",
                    edit.fadeMs / 20);
    round(dc, {608, 430, 564, 236}, panel);
    text(dc, {628, 441, 300, 24}, L"EFFETS / 4 INSERTS KICK", 15, ink, FW_SEMIBOLD);
    for (int slot = 0; slot < lab::InsertSlots; ++slot)
        button(dc, insertSlotBox(slot), insertSlotName(slot, edit.inserts[slot]), slot == selectedInsert);
    auto selectedState = edit.inserts[selectedInsert];
    button(dc, insertEffectBox(),
           selectedState.effect == lab::InsertEffect::None ? L"Choisir un effet"
                                                           : L"Effet : " + insertName(selectedState.effect));
    button(dc, insertBypassBox(), selectedState.bypass ? L"Slot bypass" : L"Slot actif",
           selectedState.effect != lab::InsertEffect::None && !selectedState.bypass);
    button(dc, insertsBypassBox(), edit.insertsBypass ? L"Tout bypass" : L"Chaîne active",
           !edit.insertsBypass);
    int count = lab::insertParameterCount(selectedState.effect), pages = std::max(1, (count + 2) / 3);
    editorInsertPage = std::clamp(editorInsertPage, 0, pages - 1);
    button(dc, editorInsertPreviousBox(), L"<");
    button(dc, editorInsertNextBox(), L">");
    text(dc, {938, 441, 92, 24}, L"PAGE " + number(editorInsertPage + 1) + L"/" + number(pages), 9, muted,
         FW_NORMAL, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    int first = editorInsertPage * 3;
    for (int parameter = first; parameter < std::min(count, first + 3); ++parameter)
        paintEditorKnob(dc, InsertKnobBase + parameter,
                        wide(lab::insertParameterName(selectedState.effect, parameter)),
                        insertValue(selectedState.effect, parameter, selectedState.parameters[parameter]),
                        selectedState.parameters[parameter]);
    if (!count)
        text(dc, {630, 572, 512, 55}, L"Choisis une catégorie puis un effet pour ce slot.", 13, muted,
             FW_NORMAL, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    button(dc, {28, 690, 200, 42}, L"Réinitialiser ce pad");
    button(dc, {244, 690, 180, 42}, L"Charger un WAV");
    button(dc, {440, 690, 200, 42}, L"Enregistrer projet");
    button(dc, {656, 690, 250, 42}, L"Ajouter à la bibliothèque");
    constexpr const wchar_t* actions[] = {L"Garder la région",    L"Inverser",     L"Fondu entrant",
                                          L"Fondu sortant",       L"Jouer le pad", L"Annuler l’édition",
                                          L"Découper en tranches"};
    const bool hasSample = s.layers[selected][0].loaded;
    if (hasSample)
        button(dc, sampleProcessBox(), L"Traiter la région…");
    const bool canUndo = engine.canUndoSampleEdit(selected);
    for (int index = 0; index < SampleEditorActions; ++index) {
        auto box = sampleEditorActionBox(index);
        if (index == 5 ? canUndo : hasSample)
            button(dc, box, index == 6 && manual ? L"Découpe manuelle…" : actions[index],
                   index == 6 && manual);
        else {
            round(dc, box, panel, line);
            text(dc, box, actions[index], 14, muted, FW_SEMIBOLD, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    }
    text(dc, {28, 807, 1144, 36}, status, 14, ink);
}
