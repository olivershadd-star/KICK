// SPDX-License-Identifier: AGPL-3.0-or-later
// Écran SETTINGS, apparence (fond d’écran, couleurs) et menus Réglages / Audio.
// Fichier inclus dans la classe App de windows.cpp (fonctions membres uniquement).

void moveSettingsMenu(int dx, int dy) {
    if (dx)
        surface.focusDisplay(dx > 0 ? 1 : 0);
    if (dy)
        turnSurfaceMenu(dy);
    return;
}

void turnSettingsMenu(int delta) {
    if (surface.focusedDisplay == 0) {
        settingsCategory = std::clamp(settingsCategory + (delta > 0 ? 1 : -1), 0, 3);
        settingsChoice = 0;
    } else
        settingsChoice = std::clamp(settingsChoice + (delta > 0 ? 1 : -1), 0, 3);
    return;
}

void activateSettingsMenu() {
    if (surface.focusedDisplay == 0)
        surface.focusDisplay(1);
    else
        activateSettingsAction(settingsChoice);
    return;
}

bool clickSettingsDisplay(int x, int y, int& display) {
    for (int row = 0; row < 4; ++row)
        if (surfaceBrowserFileBox(display, row).contains(x, y)) {
            if (display == 0) {
                settingsCategory = row;
                settingsChoice = 0;
            } else
                activateSettingsAction(row);
            return true;
        }
    return true;
}

void paintSettingsDisplay(HDC dc, int display, Box& box, bool& focused) {
    text(dc, {box.x + 14, box.y + 9, 520, 24}, display == 0 ? L"SETTINGS" : L"RÉGLAGES", 12,
         focused ? accent : muted, FW_SEMIBOLD);
    const auto labels =
        display == 0 ? std::array<std::wstring, 4>{L"Audio", L"MIDI", L"Apparence", L"Bibliothèques externes"}
                     : sectionSettingsActions();
    for (int row = 0; row < 4; ++row)
        if (!labels[row].empty())
            button(dc, surfaceBrowserFileBox(display, row), labels[row],
                   row == (display == 0 ? settingsCategory : settingsChoice));
    return;
}

void activateSettingsSoft(int display, int soft) {
    if (display == 0) {
        settingsCategory = soft;
        settingsChoice = 0;
    } else
        activateSettingsAction(soft);
    return;
}

void audioMenu() {
    if (host) {
        status = L"Sortie audio fournie par l’hôte VST3.";
        return;
    }
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING | (audioId == WAVE_MAPPER ? MF_CHECKED : 0), 600,
                L"Sortie Windows par défaut");
    for (UINT i = 0; i < waveOutGetNumDevs(); ++i) {
        WAVEOUTCAPSW cap{};
        waveOutGetDevCapsW(i, &cap, sizeof(cap));
        AppendMenuW(menu, MF_STRING | (i == audioId ? MF_CHECKED : 0), 601 + i, cap.szPname);
    }
    POINT p;
    GetCursorPos(&p);
    int choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, p.x, p.y, 0, window, nullptr);
    DestroyMenu(menu);
    if (choice) {
        audioId = choice == 600 ? WAVE_MAPPER : UINT(choice - 601);
        audio.start(audioId);
        status = L"Changement de sortie audio...";
    }
}

void loadWallpaper(const std::filesystem::path& path) {
    if (scaledWallpaper) {
        DeleteObject(scaledWallpaper);
        scaledWallpaper = nullptr;
    }
    delete wallpaperImage;
    wallpaperImage = nullptr;
    wallpaperPath.clear();
    if (path.empty())
        return;
    auto* image = new Gdiplus::Image(path.c_str());
    if (image->GetLastStatus() != Gdiplus::Ok) {
        delete image;
        return;
    }
    wallpaperImage = image;
    wallpaperPath = path;
}

bool saveAppearance() {
    std::error_code ec;
    std::filesystem::create_directories(appearanceDirectory, ec);
    if (ec)
        return false;
    std::ofstream file(appearanceSettings.u8string(), std::ios::trunc);
    if (!file)
        return false;
    file << "KICKTHEME 1\n";
    file << "background " << int(GetRValue(themeBackground)) << ' ' << int(GetGValue(themeBackground)) << ' '
         << int(GetBValue(themeBackground)) << '\n';
    file << "buttons " << int(GetRValue(themeButtons)) << ' ' << int(GetGValue(themeButtons)) << ' '
         << int(GetBValue(themeButtons)) << '\n';
    file << "pads " << int(GetRValue(themePads)) << ' ' << int(GetGValue(themePads)) << ' '
         << int(GetBValue(themePads)) << '\n';
    file << "wallpaper "
         << std::quoted(wallpaperPath.empty() ? std::string() : wallpaperPath.filename().u8string()) << '\n';
    return bool(file);
}

void loadAppearance() {
    std::ifstream file(appearanceSettings.u8string());
    std::string signature;
    if (!file || !(file >> signature) || signature != "KICKTHEME")
        return;
    int version = 0;
    file >> version;
    std::string key;
    while (file >> key) {
        if (key == "background" || key == "buttons" || key == "pads") {
            int r = 0, g = 0, b = 0;
            if (!(file >> r >> g >> b))
                break;
            const auto color = RGB(std::clamp(r, 0, 255), std::clamp(g, 0, 255), std::clamp(b, 0, 255));
            if (key == "background")
                themeBackground = color;
            else if (key == "buttons")
                themeButtons = color;
            else
                themePads = color;
        } else if (key == "wallpaper") {
            std::string name;
            file >> std::quoted(name);
            if (!name.empty())
                loadWallpaper(appearanceDirectory / std::filesystem::u8path(name));
        } else {
            std::string ignored;
            std::getline(file, ignored);
        }
    }
}

bool chooseAppearanceColor(COLORREF& color) {
    static COLORREF custom[16] = {};
    CHOOSECOLORW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = window;
    dialog.rgbResult = color;
    dialog.lpCustColors = custom;
    dialog.Flags = CC_FULLOPEN | CC_RGBINIT;
    if (!ChooseColorW(&dialog))
        return false;
    color = dialog.rgbResult;
    saveAppearance();
    return true;
}

void chooseWallpaper() {
    std::vector<wchar_t> name(32768, 0);
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = window;
    dialog.lpstrFile = name.data();
    dialog.nMaxFile = DWORD(name.size());
    dialog.lpstrFilter =
        L"Images (*.png;*.jpg;*.jpeg;*.bmp)\0*.png;*.jpg;*.jpeg;*.bmp\0Toutes les images\0*.*\0\0";
    dialog.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST;
    if (!GetOpenFileNameW(&dialog))
        return;
    const std::filesystem::path source = name.data();
    auto extension = source.extension().wstring();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](wchar_t c) { return wchar_t(std::towlower(c)); });
    if (extension != L".png" && extension != L".jpg" && extension != L".jpeg" && extension != L".bmp") {
        MessageBoxW(window, L"Format non reconnu. Utilise une image PNG, JPG, JPEG ou BMP.",
                    L"Fond d’écran KICK", MB_OK | MB_ICONINFORMATION);
        return;
    }
    std::error_code ec;
    std::filesystem::create_directories(appearanceDirectory, ec);
    const auto destination = appearanceDirectory / (L"wallpaper" + extension);
    bool same = false;
    if (!ec && std::filesystem::exists(destination, ec)) {
        ec.clear();
        same = std::filesystem::equivalent(source, destination, ec);
    }
    ec.clear();
    if (!same)
        std::filesystem::copy_file(source, destination, std::filesystem::copy_options::overwrite_existing,
                                   ec);
    if (ec) {
        MessageBoxW(
            window,
            (L"Impossible de copier l’image dans le dossier portable : " + wide(ec.message())).c_str(),
            L"Fond d’écran KICK", MB_OK | MB_ICONINFORMATION);
        return;
    }
    loadWallpaper(destination);
    saveAppearance();
    status = L"Fond d’écran portable chargé : " + destination.filename().wstring();
}

void appearanceMenu() {
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, 920, L"Choisir une image de fond...");
    AppendMenuW(menu, MF_STRING | (wallpaperImage ? 0 : MF_GRAYED), 921, L"Retirer l’image de fond");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, 922, L"Couleur du fond...");
    AppendMenuW(menu, MF_STRING, 923, L"Couleur des boutons...");
    AppendMenuW(menu, MF_STRING, 924, L"Couleur des pads au repos...");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, 925, L"Réinitialiser l’apparence");
    AppendMenuW(menu, MF_STRING, 926, L"Ouvrir le dossier appearance");
    POINT p;
    GetCursorPos(&p);
    const int choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, p.x, p.y, 0, window, nullptr);
    DestroyMenu(menu);
    if (choice == 920)
        chooseWallpaper();
    else if (choice == 921) {
        loadWallpaper({});
        saveAppearance();
        status = L"Image de fond retirée.";
    } else if (choice == 922)
        chooseAppearanceColor(themeBackground);
    else if (choice == 923)
        chooseAppearanceColor(themeButtons);
    else if (choice == 924)
        chooseAppearanceColor(themePads);
    else if (choice == 925) {
        themeBackground = bg;
        themeButtons = RGB(28, 34, 45);
        themePads = RGB(132, 161, 250);
        loadWallpaper({});
        saveAppearance();
        status = L"Apparence KICK réinitialisée.";
    } else if (choice == 926)
        ShellExecuteW(window, L"open", appearanceDirectory.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    if (choice)
        InvalidateRect(window, nullptr, FALSE);
}

void settingsMenu() {
    HMENU menu = CreatePopupMenu();
    if (host) {
        AppendMenuW(menu, MF_STRING | (hostTransport() ? MF_CHECKED : 0), 928, L"Suivre le transport hôte");
        AppendMenuW(menu, MF_STRING, 906, L"Apparence et fond d’écran...");
        AppendMenuW(menu, MF_STRING, 912, L"Ouvrir le dossier samples");
    } else {
        AppendMenuW(menu, MF_STRING, 900, L"Sortie audio Windows...");
        AppendMenuW(menu, MF_STRING, 901, L"Entrées MIDI / contrôleurs...");
        AppendMenuW(menu, MF_STRING, 907, L"Sortie MIDI...");
        AppendMenuW(menu, MF_STRING, 906, L"Apparence et fond d’écran...");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, 902, L"Sauvegarder les profils MIDI maintenant");
        AppendMenuW(menu, MF_STRING, 903, L"Ouvrir le dossier portable des profils MIDI");
        AppendMenuW(menu, MF_STRING, 904, L"Importer un ancien profil MIDI...");
        AppendMenuW(menu, MF_STRING, 913, L"Récupérer les profils MIDI...");
        AppendMenuW(menu, MF_STRING, 905, L"Ouvrir la sauvegarde AppData");
    }
    POINT point;
    GetCursorPos(&point);
    const int choice =
        TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, point.x, point.y, 0, window, nullptr);
    DestroyMenu(menu);
    if (choice == 928) {
        host->setFollowHost(!hostTransport());
        status = hostTransport() ? L"VST3 · le transport suit l’hôte." : L"VST3 · transport KICK manuel.";
    } else if (choice == 912)
        ShellExecuteW(window, L"open", library.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    else if (choice == 900)
        audioMenu();
    else if (choice == 901)
        midiMenu();
    else if (choice == 907)
        midiOutputMenu();
    else if (choice == 906)
        appearanceMenu();
    else if (choice == 902) {
        const bool maschineSaved = saveMidiProfile(), lpdSaved = saveLpdProfile();
        status = maschineSaved && lpdSaved
                     ? L"Profils Maschine+ et LPD8 sauvegardés dans le dossier portable."
                     : L"Échec de sauvegarde d'un profil MIDI.";
    } else if (choice == 903)
        ShellExecuteW(window, L"open", portableMidiProfile.parent_path().c_str(), nullptr, nullptr,
                      SW_SHOWNORMAL);
    else if (choice == 904)
        importMidiProfile();
    else if (choice == 913)
        recoverMidiProfiles();
    else if (choice == 905)
        ShellExecuteW(window, L"open", midiProfile.parent_path().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}
