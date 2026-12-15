// SPDX-License-Identifier: AGPL-3.0-or-later
// Écrans PERFORM / FX : inserts des pads, catalogue d’effets.
// Fichier inclus dans la classe App de windows.cpp (fonctions membres uniquement).

Box surfaceInsertSlotBox(int display, int slot) const {
    return {surfaceX(display) + 14 + slot * 134, SurfaceY + 47, 124, 34};
}

Box surfaceInsertEffectBox(int display) const {
    return {surfaceX(display) + 14, SurfaceY + 94, 326, 36};
}

Box surfaceInsertBypassBox(int display) const {
    return {surfaceX(display) + 350, SurfaceY + 94, 188, 36};
}

void arrangeSurfaceInsertPages(int pad, int slot, int preferredDisplay) {
    fxPad = std::clamp(pad, 0, lab::Pads - 1);
    selectedInsert = std::clamp(slot, 0, lab::InsertSlots - 1);
    fxFirstPad = std::clamp(fxFirstPad, std::max(0, fxPad - 1), std::min(fxPad, lab::Pads - 2));
    surface.openSection(lab::DisplayModule::Inserts, lab::DisplayModule::Inserts, preferredDisplay);
    for (int display = 0; display < 2; ++display)
        surface.bindDisplay(display, lab::DisplayModule::Inserts, fxPad, selectedInsert, display);
    paintSnapshotDirty = true;
}

void showSurfaceInserts(int) {
    tab = 0;
    fxPad = fxFirstPad = selectedInsert = 0;
    showFxPads();
}

void moveInsertCatalogMenu(int dx, int dy) {
    if (dx < 0)
        showFxPads(true);
    else if (dy)
        moveFxCatalog(dy);
    return;
}

void moveInsertsMenu(int dx, int dy) {
    if (dy < 0 || dx < 0)
        showFxPads(true);
    else if (dx > 0)
        surface.focusDisplay(1);
    return;
}

void moveInsertPadsMenu(int dx, int dy) {
    if (dx)
        moveFxPad(dx);
    else if (dy > 0) {
        if (fxChoosingSlot)
            selectedInsert = std::min(selectedInsert + 1, lab::InsertSlots - 1);
        else
            showFxPads(true);
    } else if (dy < 0) {
        if (selectedInsert > 0)
            --selectedInsert;
        else
            showFxPads();
    }
    return;
}

void turnInsertPadsMenu(int delta) {
    if (fxChoosingSlot)
        selectedInsert = std::clamp(selectedInsert + (delta > 0 ? 1 : -1), 0, lab::InsertSlots - 1);
    else
        moveFxPad(delta > 0 ? 1 : -1);
    return;
}

void turnInsertsMenu(int delta) {
    const auto binding = surface.displays[surface.focusedDisplay];
    const int slot = (binding.slot + (delta > 0 ? 1 : -1) + lab::InsertSlots) % lab::InsertSlots;
    selectedInsert = slot;
    arrangeSurfaceInsertPages(binding.pad, slot, surface.focusedDisplay);
    status = L"FX — rotation : slot " + number(slot + 1) + L" sélectionné.";
    return;
}

void activateInsertPadsMenu() {
    if (fxChoosingSlot)
        openFxCatalog();
    else
        showFxPads(true);
    return;
}

bool clickInsertPadsDisplay(int x, int y, bool right, int& display) {
    fxPad = fxFirstPad + display;
    selectPad(fxPad);
    for (int slot = 0; slot < lab::InsertSlots; ++slot)
        if (surfaceBrowserFileBox(display, slot).contains(x, y)) {
            selectedInsert = slot;
            showFxPads(true);
            if (!right)
                openFxCatalog();
            return true;
        }
    showFxPads(fxChoosingSlot);
    return true;
}

bool clickInsertCatalogDisplay(int x, int y, int& display) {
    if (display == 0)
        return true;
    const int start = std::clamp(fxCatalogCursor - 2, 0, int(lab::InsertEffect::Count) - 5);
    for (int row = 0; row < 5; ++row)
        if (surfaceBrowserFileBox(1, row).contains(x, y)) {
            fxCatalogCursor = start + row;
            confirmFxCatalog();
            return true;
        }
    return true;
}

bool clickInsertsDisplay(int x, int y, int& display, lab::DisplayBinding& binding) {
    const auto current = workspaceSnapshot();
    if (surfacePagePreviousBox(display).contains(x, y)) {
        showFxPads(true);
        return true;
    }
    if (surfacePageNextBox(display).contains(x, y)) {
        openFxCatalog();
        return true;
    }
    for (int slot = 0; slot < lab::InsertSlots; ++slot)
        if (surfaceInsertSlotBox(display, slot).contains(x, y)) {
            selectedInsert = slot;
            arrangeSurfaceInsertPages(binding.pad, slot, display);
            return true;
        }
    if (surfaceInsertEffectBox(display).contains(x, y)) {
        selectedInsert = binding.slot;
        openFxCatalog();
        return true;
    }
    if (surfaceInsertBypassBox(display).contains(x, y)) {
        auto edit = engine.padEdit(binding.pad, current.program);
        auto& insert = edit.inserts[binding.slot];
        if (insert.effect != lab::InsertEffect::None) {
            insert.bypass = !insert.bypass;
            engine.setEdit(binding.pad, edit, current.program);
            markProjectDirty();
        }
        return true;
    }
    return true;
}

void paintInsertPadsDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box) {
    const int pad = fxFirstPad + display;
    text(dc, {box.x + 14, box.y + 9, 520, 24},
         L"FX · PAD " + padName(pad) + L" · " + wide(snapshot.names[pad]), 12, pad == fxPad ? accent : muted,
         FW_SEMIBOLD);
    for (int slot = 0; slot < lab::InsertSlots; ++slot) {
        const auto& effect = snapshot.edits[pad].inserts[slot];
        button(dc, surfaceBrowserFileBox(display, slot),
               std::wstring(1, wchar_t(L'A' + slot)) + L"  " + insertName(effect.effect),
               pad == fxPad && fxChoosingSlot && selectedInsert == slot);
    }
    text(dc, {box.x + 14, box.y + 255, 520, 24},
         fxChoosingSlot ? L"4D · tourner pour choisir un slot · appuyer pour le catalogue"
                        : L"4D · gauche / droite pour choisir le pad · bas pour les slots",
         10, muted);
    return;
}

void paintInsertCatalogDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box) {
    text(dc, {box.x + 14, box.y + 9, 520, 24},
         display == 0
             ? L"FX · PAD " + padName(fxPad) + L" · SLOT " + std::wstring(1, wchar_t(L'A' + selectedInsert))
             : L"CATALOGUE FX",
         12, accent, FW_SEMIBOLD);
    if (display == 0) {
        for (int slot = 0; slot < lab::InsertSlots; ++slot)
            button(dc, surfaceBrowserFileBox(0, slot),
                   std::wstring(1, wchar_t(L'A' + slot)) + L"  " +
                       insertName(snapshot.edits[fxPad].inserts[slot].effect),
                   slot == selectedInsert);
    } else {
        const int start = std::clamp(fxCatalogCursor - 2, 0, int(lab::InsertEffect::Count) - 5);
        for (int row = 0; row < 5; ++row) {
            const int item = start + row;
            const auto type = lab::InsertEffect(item);
            button(dc, surfaceBrowserFileBox(1, row), insertName(type), fxCatalogCursor == item);
        }
        text(dc, {box.x + 14, box.y + 254, 520, 24}, L"4D · tourner pour parcourir · appuyer pour charger",
             10, muted);
    }
    return;
}

void paintInsertsDisplay(HDC dc, int display, const lab::Snapshot& snapshot, Box& box, bool& focused,
                         const lab::DisplayBinding& binding) {
    const int pad = std::clamp(binding.pad, 0, lab::Pads - 1),
              slot = std::clamp(binding.slot, 0, lab::InsertSlots - 1);
    const auto& edit = snapshot.edits[pad];
    const auto& insert = edit.inserts[slot];
    const int count = lab::insertParameterCount(insert.effect);
    const int pages = std::max(1, (count + lab::SurfaceQLinks - 1) / lab::SurfaceQLinks);
    text(dc, {box.x + 14, box.y + 9, 300, 24},
         L"ÉCRAN " + std::wstring(display ? L"B" : L"A") + L"  ·  INSERTS  ·  PAD " + padName(pad), 12,
         focused ? accent : muted, FW_SEMIBOLD);
    text(dc, {box.x + 318, box.y + 9, 48, 24}, number(binding.page + 1) + L"/" + number(pages), 9, muted,
         FW_NORMAL, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    button(dc, surfacePagePreviousBox(display), L"<");
    button(dc, surfacePageNextBox(display), L">");
    fill(dc, {box.x + 14, box.y + 39, box.w - 28, 1}, RGB(34, 48, 57));
    for (int s = 0; s < lab::InsertSlots; ++s)
        button(dc, surfaceInsertSlotBox(display, s),
               number(s + 1) + L"  " + insertName(edit.inserts[s].effect), s == slot);
    button(dc, surfaceInsertEffectBox(display),
           insert.effect == lab::InsertEffect::None ? L"Choisir un effet"
                                                    : L"Effet : " + insertName(insert.effect));
    button(dc, surfaceInsertBypassBox(display), insert.bypass ? L"Slot bypass" : L"Slot actif",
           insert.effect != lab::InsertEffect::None && !insert.bypass);
    for (int knob = 0; knob < lab::SurfaceQLinks; ++knob) {
        const int parameter = binding.parameterForKnob(knob), y = box.y + 142 + knob * 34;
        const bool valid = parameter >= 0 && parameter < count;
        fill(dc, {box.x + 14, y, box.w - 28, 28}, knob % 2 ? RGB(18, 31, 35) : RGB(17, 28, 33));
        text(dc, {box.x + 24, y, 42, 28}, L"P" + number(display * lab::SurfaceQLinks + knob + 1), 10,
             valid ? accent : muted, FW_SEMIBOLD);
        text(dc, {box.x + 68, y, 220, 28},
             valid ? wide(lab::insertParameterName(insert.effect, parameter)) : L"—", 10,
             valid ? ink : muted);
        int points = 0;
        if (valid)
            for (const auto& lane : snapshot.sequences[snapshot.sequence].effectAutomation)
                if (lane.pad == pad && lane.slot == slot && lane.parameter == parameter)
                    points += lane.values.count();
        text(dc, {box.x + 300, y, 126, 28},
             valid ? insertValue(insert.effect, parameter, insert.parameters[parameter]) +
                         (points ? L" · A" + number(points) : L"")
                   : L"Non assigné",
             10, points ? RGB(255, 133, 103) : (valid ? accent : muted), FW_SEMIBOLD,
             DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }
    text(dc, {box.x + 14, box.y + 270, box.w - 28, 16},
         automationWrite ? L"AUTO WRITE FX · paramètres et macros enregistrés au step"
                         : L"HAUT/BAS : SLOT · GAUCHE/DROITE : PAGE · ENTER : EFFET",
         8, automationWrite ? RGB(255, 133, 103) : muted, FW_SEMIBOLD,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    return;
}

void activateInsertPadsSoft(int display, int soft) {
    fxPad = fxFirstPad + display;
    selectedInsert = soft;
    showFxPads(true);
    return;
}

void activateInsertCatalogSoft(int display, int soft) {
    if (display == 0 && soft == 0)
        showFxPads(true);
    if (display == 1 && soft == 3)
        confirmFxCatalog();
    return;
}
