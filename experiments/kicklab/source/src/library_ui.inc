// SPDX-License-Identifier: AGPL-3.0-or-later
struct LibraryImportResult {
    std::filesystem::path last;
    std::wstring error;
    int display = 0, copied = 0, failed = 0;
};
std::atomic<bool> cancelLibraryImport{false};
std::future<LibraryImportResult> libraryImport;

std::vector<std::filesystem::path> chooseLibraryWaves() {
    std::vector<wchar_t> text(65536, 0);
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = window;
    dialog.lpstrFile = text.data();
    dialog.nMaxFile = DWORD(text.size());
    dialog.lpstrFilter = L"Audio WAV (*.wav)\0*.wav\0\0";
    dialog.lpstrTitle = L"Importer des WAV dans la bibliothèque";
    dialog.Flags =
        OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_ALLOWMULTISELECT;
    if (!GetOpenFileNameW(&dialog))
        return {};
    const std::filesystem::path first(text.data());
    const wchar_t* name = text.data() + std::wcslen(text.data()) + 1;
    if (!*name)
        return {first};
    std::vector<std::filesystem::path> paths;
    for (; *name; name += std::wcslen(name) + 1)
        paths.push_back(first / name);
    return paths;
}

static int CALLBACK libraryFolderInit(HWND hwnd, UINT message, LPARAM, LPARAM data) {
    if (message == BFFM_INITIALIZED && data)
        SendMessageW(hwnd, BFFM_SETSELECTIONW, TRUE, data);
    return 0;
}
std::filesystem::path chooseLibraryFolder(const wchar_t* label, const std::filesystem::path& initial) {
    const bool apartment = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
    BROWSEINFOW dialog{};
    dialog.hwndOwner = window;
    dialog.lpszTitle = label;
    dialog.ulFlags = BIF_RETURNONLYFSDIRS;
    if (apartment)
        dialog.ulFlags |= BIF_NEWDIALOGSTYLE | BIF_EDITBOX;
    dialog.lpfn = libraryFolderInit;
    dialog.lParam = reinterpret_cast<LPARAM>(initial.c_str());
    auto* choice = SHBrowseForFolderW(&dialog);
    wchar_t path[MAX_PATH]{};
    const bool found = choice && SHGetPathFromIDListW(choice, path) != FALSE;
    CoTaskMemFree(choice);
    if (apartment)
        CoUninitialize();
    return found ? std::filesystem::path(path) : std::filesystem::path{};
}

struct TextDialogValue {
    std::wstring text;
    int maximum = 0;
};
static INT_PTR CALLBACK textValueDialog(HWND hwnd, UINT message, WPARAM key, LPARAM data) {
    if (message == WM_INITDIALOG) {
        SetWindowLongPtrW(hwnd, DWLP_USER, data);
        auto* value = reinterpret_cast<TextDialogValue*>(data);
        SetDlgItemTextW(hwnd, 100, value->text.c_str());
        SendDlgItemMessageW(hwnd, 100, EM_LIMITTEXT, value->maximum ? 3 : 240, 0);
        SendDlgItemMessageW(hwnd, 100, EM_SETSEL, 0, -1);
        SetFocus(GetDlgItem(hwnd, 100));
        return FALSE;
    }
    if (message != WM_COMMAND)
        return FALSE;
    if (LOWORD(key) == IDCANCEL) {
        EndDialog(hwnd, IDCANCEL);
        return TRUE;
    }
    if (LOWORD(key) != IDOK)
        return FALSE;
    wchar_t value[241]{};
    GetDlgItemTextW(hwnd, 100, value, int(std::size(value)));
    auto& result = *reinterpret_cast<TextDialogValue*>(GetWindowLongPtrW(hwnd, DWLP_USER));
    if (result.maximum) {
        BOOL valid = FALSE;
        const auto number = GetDlgItemInt(hwnd, 100, &valid, FALSE);
        if (!valid || number < 1 || number > unsigned(result.maximum)) {
            const auto hint = L"Saisis un nombre de 1 à " + std::to_wstring(result.maximum) + L".";
            MessageBoxW(hwnd, hint.c_str(), L"Séquenceur KICK", MB_OK | MB_ICONINFORMATION);
            return TRUE;
        }
    } else if (!lab::validLibraryName(std::filesystem::path(value))) {
        MessageBoxW(hwnd, L"Saisis un nom de fichier ou de dossier valide.", L"Bibliothèque KICK",
                    MB_OK | MB_ICONINFORMATION);
        return TRUE;
    }
    result.text = value;
    EndDialog(hwnd, IDOK);
    return TRUE;
}
bool chooseTextValue(const wchar_t* title, TextDialogValue& value) {
    std::vector<WORD> data;
    const auto putDword = [&](DWORD value) {
        data.push_back(WORD(value));
        data.push_back(WORD(value >> 16));
    };
    const auto putText = [&](const wchar_t* value) {
        while (*value)
            data.push_back(WORD(*value++));
        data.push_back(0);
    };
    putDword(WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | DS_CENTER | DS_SETFONT);
    putDword(0);
    data.insert(data.end(), {3, 0, 0, 224, 55, 0, 0});
    putText(title);
    data.push_back(9);
    putText(L"Segoe UI");
    const auto control = [&](DWORD style, WORD x, WORD y, WORD w, WORD h, WORD id, WORD cls,
                             const wchar_t* label) {
        if (data.size() % 2)
            data.push_back(0);
        putDword(WS_CHILD | WS_VISIBLE | WS_TABSTOP | style);
        putDword(0);
        data.insert(data.end(), {x, y, w, h, id, 0xffff, cls});
        putText(label);
        data.push_back(0);
    };
    control(WS_BORDER | ES_AUTOHSCROLL | (value.maximum ? ES_NUMBER : 0), 8, 7, 208, 15, 100, 0x81, L"");
    control(BS_DEFPUSHBUTTON, 107, 32, 52, 15, IDOK, 0x80, L"OK");
    control(BS_PUSHBUTTON, 164, 32, 52, 15, IDCANCEL, 0x80, L"Annuler");
    return DialogBoxIndirectParamW(GetModuleHandleW(nullptr),
                                   reinterpret_cast<const DLGTEMPLATE*>(data.data()), window, textValueDialog,
                                   reinterpret_cast<LPARAM>(&value)) == IDOK;
}
std::wstring chooseLibraryName(const wchar_t* title, std::wstring name = {}) {
    TextDialogValue value{std::move(name)};
    return chooseTextValue(title, value) ? value.text : std::wstring{};
}
int chooseMeasureNumber(const wchar_t* title, int current, int maximum) {
    TextDialogValue value{std::to_wstring(current), maximum};
    return chooseTextValue(title, value) ? std::stoi(value.text) : 0;
}

void refreshLibraryViews(int, const std::filesystem::path& highlight = {}) {
    if (surface.displays[0].module == lab::DisplayModule::Browser)
        refreshBrowserTree({}, highlight);
    paintSnapshotDirty = true;
    InvalidateRect(window, nullptr, FALSE);
}
void loadLibraryRoots() {
    libraryRoots = {library, base / L"loops", kitLibrary, base / L"packs"};
    std::ifstream config((base / L"library-paths.txt").u8string());
    std::string version, value;
    if (config >> version && version == "KICKLIB1") {
        auto paths = libraryRoots;
        bool valid = true;
        for (auto& path : paths) {
            if (!(config >> std::quoted(value))) {
                valid = false;
                break;
            }
            const auto candidate = std::filesystem::u8path(value);
            if (candidate.is_absolute())
                path = candidate;
        }
        if (valid)
            libraryRoots = std::move(paths);
    }
    library = libraryRoots[0];
    kitLibrary = libraryRoots[2];
}
bool writeLibraryRoots(const std::array<std::filesystem::path, 4>& roots) {
    const auto path = base / L"library-paths.txt", temp = base / L"library-paths.txt.tmp";
    std::ofstream config(temp.u8string(), std::ios::trunc);
    config << "KICKLIB1\n";
    for (const auto& root : roots)
        config << std::quoted(root.u8string()) << '\n';
    config.close();
    return bool(config) && lab::midi_files::install(temp, path);
}
void chooseLibraryRoot(int page) {
    if (libraryImport.valid())
        return;
    const auto folder =
        chooseLibraryFolder((std::wstring(L"Dossier · ") + libraryNames[page]).c_str(), libraryRoots[page]);
    if (folder.empty())
        return;
    auto paths = libraryRoots;
    paths[page] = folder;
    if (!writeLibraryRoots(paths)) {
        status = L"Impossible de sauvegarder les dossiers dans le profil portable.";
        return;
    }
    libraryRoots = std::move(paths);
    library = libraryRoots[0];
    kitLibrary = libraryRoots[2];
    if (surface.displays[0].module == lab::DisplayModule::Browser)
        openBrowserPage(page);
    status = std::wstring(libraryNames[page]) + L" · " + folder.wstring();
}
bool prepareLibraryRoot(int page) {
    std::error_code error;
    std::filesystem::create_directories(libraryRoots[page], error);
    if (!error)
        return true;
    status = L"Dossier de bibliothèque indisponible · " + wide(error.message());
    return false;
}
void libraryMoved(int display, const std::filesystem::path& from, const std::filesystem::path& to,
                  bool directory, bool highlight) {
    if (engine.relocateSampleReferences(from.u8string(), to.u8string(), directory))
        markProjectDirty();
    if (directory)
        for (auto& browser : browsers) {
            const auto mapped = lab::pathAfterLibraryMove(browser.directory, from, to, true);
            if (!mapped.empty())
                browser.directory = mapped;
        }
    refreshLibraryViews(display, highlight ? to : std::filesystem::path{});
}
void savePadToLibrary(int display = -1, bool renderSound = false) {
    display = display < 0 ? surface.focusedDisplay : display;
    if (libraryImport.valid())
        return;
    const auto state = workspaceSnapshot();
    if (state.paths[selected].empty()) {
        status = L"Charge d’abord un WAV dans le pad sélectionné.";
        return;
    }
    const int page = libraryPage == 2 ? 0 : libraryPage;
    if (!prepareLibraryRoot(page))
        return;
    try {
        const lab::SampleLibrary files(libraryRoots[page]);
        auto folder = browsers[display].directory;
        if (!files.contains(folder) || !std::filesystem::is_directory(folder))
            folder = libraryRoots[page];
        const auto source = std::filesystem::u8path(state.paths[selected]);
        const auto name =
            chooseLibraryName(renderSound ? L"Enregistrer le son en WAV" : L"Enregistrer le WAV source",
                              source.stem().wstring());
        if (name.empty())
            return;
        auto filename = std::filesystem::path(name);
        if (!lab::validLibraryName(filename))
            throw std::runtime_error("Nom de WAV invalide.");
        if (!lab::isLibraryWave(filename))
            filename += L".wav";
        const auto destination = folder / filename;
        if (std::filesystem::exists(destination))
            throw std::runtime_error("Ce nom de WAV existe déjà.");
        if (renderSound) {
            std::string error;
            if (!engine.exportPadWav(state.sequence, selected, destination.u8string(), error))
                throw std::runtime_error(error);
        } else if (!std::filesystem::copy_file(source, destination)) {
            throw std::runtime_error("Impossible de sauvegarder le WAV.");
        }
        refreshLibraryViews(display, destination);
        status = L"WAV enregistré · " + destination.filename().wstring();
    } catch (const std::exception& e) {
        status = wide(e.what());
    }
}
void addKitSoundsToPack(int display) {
    if (!prepareLibraryRoot(3))
        return;
    const lab::SampleLibrary packs(libraryRoots[3]);
    const auto folder = browsers[display].directory;
    try {
        if (folder == libraryRoots[3] || !packs.contains(folder) || !std::filesystem::is_directory(folder))
            throw std::runtime_error("Choisis un dossier de pack pour y ajouter les sons du kit.");
        const auto state = workspaceSnapshot();
        int copied = 0;
        for (const auto& pad : state.layers)
            for (const auto& layer : pad)
                if (layer.loaded && !layer.path.empty()) {
                    packs.copyWave(std::filesystem::u8path(layer.path), folder);
                    ++copied;
                }
        refreshLibraryViews(display);
        status = number(copied) + L" couches WAV ajoutées au pack " + folder.filename().wstring();
    } catch (const std::exception& e) {
        status = wide(e.what());
    }
}
void startLibraryImport(int display, bool sort, bool folder) {
    if (libraryImport.valid() || !prepareLibraryRoot(libraryPage))
        return;
    const auto root = libraryRoots[libraryPage];
    auto target = browsers[display].directory;
    if (!lab::SampleLibrary(root).contains(target) || !std::filesystem::is_directory(target))
        target = root;
    const auto directory = folder
                               ? chooseLibraryFolder(L"Choisis le pack ou la bibliothèque à importer", target)
                               : std::filesystem::path{};
    const auto waves = folder ? std::vector<std::filesystem::path>{} : chooseLibraryWaves();
    if (directory.empty() && waves.empty())
        return;
    cancelLibraryImport = false;
    libraryImport = std::async(std::launch::async, [this, root, target, display, sort, directory, waves] {
        LibraryImportResult result;
        result.display = display;
        const lab::SampleLibrary files(root);
        try {
            if (!directory.empty())
                result.last =
                    files.importFolder(directory, target, result.copied, result.failed, &cancelLibraryImport);
            else
                for (const auto& source : waves) {
                    if (cancelLibraryImport)
                        break;
                    try {
                        const auto destination = sort ? files.sortFolder(source, root) : target;
                        result.last = files.copyWave(source, destination);
                        ++result.copied;
                    } catch (const std::exception& e) {
                        ++result.failed;
                        if (result.error.empty())
                            result.error = wide(e.what());
                    }
                }
        } catch (const std::exception& e) {
            ++result.failed;
            result.error = wide(e.what());
        }
        return result;
    });
    status = L"Copie des WAV dans la bibliothèque en cours…";
}
void pollLibraryImport() {
    if (!libraryImport.valid() ||
        libraryImport.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return;
    const auto result = libraryImport.get();
    refreshLibraryViews(result.display, result.last);
    status = number(result.copied) + L" WAV dans la bibliothèque";
    if (result.failed)
        status += L" · " + number(result.failed) + L" erreur(s)";
    if (!result.error.empty())
        status += L" · " + result.error;
}

void chooseBrowserSource(int, Box) {
    chooseLibraryRoot(libraryPage);
}

void manageLibrary(int display, Box anchor) {
    auto& browser = browsers[display];
    const auto root = libraryRoots[libraryPage];
    if (!prepareLibraryRoot(libraryPage))
        return;
    const bool selectedEntry = browser.selected >= 0 && browser.selected < int(browser.entries.size()) &&
                               browser.entries[browser.selected].path != root &&
                               lab::SampleLibrary(root).contains(browser.entries[browser.selected].path);
    const auto entry = selectedEntry ? browser.entries[browser.selected] : BrowserEntry{};
    const UINT busy = libraryImport.valid() ? MF_GRAYED : 0;
    const UINT entryFlags = busy | (selectedEntry ? 0 : MF_GRAYED);
    enum {
        ImportHere = 1,
        ImportSorted,
        ImportFolder,
        SavePad,
        NewFolder,
        Rename,
        Move,
        Trash,
        Restore,
        Refresh,
        RenderPad,
        SaveKit,
        AddKitToPack
    };
    HMENU menu = CreatePopupMenu();
    if (!menu)
        return;
    AppendMenuW(menu, MF_STRING | busy, ImportHere, L"Importer des WAV ici…");
    AppendMenuW(menu, MF_STRING | busy, ImportSorted, L"Importer et classer par nom…");
    AppendMenuW(menu, MF_STRING | busy, ImportFolder, L"Importer un dossier et ses sous-dossiers…");
    AppendMenuW(menu, MF_STRING | busy, SavePad, L"Enregistrer le WAV source…");
    AppendMenuW(menu, MF_STRING | busy, RenderPad, L"Enregistrer le son du pad en WAV…");
    if (libraryPage == 2)
        AppendMenuW(menu, MF_STRING | busy, SaveKit, L"Enregistrer le kit…");
    if (libraryPage == 3)
        AppendMenuW(menu, MF_STRING | busy, AddKitToPack, L"Ajouter les WAV du kit au pack");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | busy, NewFolder, L"Nouveau dossier…");
    AppendMenuW(menu, MF_STRING | entryFlags, Rename, L"Renommer…");
    AppendMenuW(menu, MF_STRING | entryFlags, Move, L"Déplacer vers un dossier de la bibliothèque…");
    AppendMenuW(menu, MF_STRING | entryFlags | (entry.directory || isBrowserKit(entry.path) ? MF_GRAYED : 0),
                Trash, L"Mettre le WAV à la corbeille…");
    AppendMenuW(menu, MF_STRING | busy, Restore, L"Restaurer le dernier WAV retiré");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, Refresh, L"Actualiser");
    POINT p{anchor.x * width / DesignWidth, (anchor.y + anchor.h) * height / DesignHeight};
    ClientToScreen(window, &p);
    const int command =
        TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, p.x, p.y, 0, window, nullptr);
    DestroyMenu(menu);
    if (!command)
        return;
    if (command == Refresh) {
        refreshLibraryViews(display);
        status = L"Bibliothèque actualisée.";
        return;
    }
    try {
        lab::SampleLibrary files(root);
        if (command == ImportHere || command == ImportSorted || command == ImportFolder)
            startLibraryImport(display, command == ImportSorted, command == ImportFolder);
        else if (command == SavePad || command == RenderPad)
            savePadToLibrary(display, command == RenderPad);
        else if (command == SaveKit) {
            saveCurrentKit();
            refreshLibraryViews(display);
        } else if (command == AddKitToPack)
            addKitSoundsToPack(display);
        else if (command == NewFolder) {
            const auto name = chooseLibraryName(L"Nouveau dossier");
            if (name.empty())
                return;
            const auto path = files.createFolder(browser.directory.empty() ? root : browser.directory, name);
            refreshLibraryViews(display, path);
            status = L"Dossier créé · " + path.filename().wstring();
        } else if (command == Rename || command == Move) {
            auto destination = entry.path;
            if (command == Rename) {
                const auto name =
                    chooseLibraryName(L"Renommer", entry.directory ? entry.path.filename().wstring()
                                                                   : entry.path.stem().wstring());
                if (name.empty())
                    return;
                auto renamed = std::filesystem::path(name);
                if (!entry.directory && renamed.extension() != entry.path.extension())
                    renamed += entry.path.extension();
                destination = entry.path.parent_path() / renamed;
            } else {
                const auto folder =
                    chooseLibraryFolder(L"Choisis un dossier sous samples", browser.directory);
                if (folder.empty())
                    return;
                if (!files.contains(folder))
                    throw std::runtime_error("Choisis un dossier sous samples.");
                destination = folder / entry.path.filename();
            }
            if (destination == entry.path)
                return;
            finishBrowserPreviewRead();
            files.move(entry.path, destination, entry.directory);
            libraryMoved(display, entry.path, destination, entry.directory, true);
            status = L"Bibliothèque · " + destination.filename().wstring();
        } else if (command == Trash) {
            const auto question =
                L"Mettre « " + entry.path.filename().wstring() + L" » à la corbeille de Kick ?";
            if (MessageBoxW(window, question.c_str(), L"Retirer un WAV",
                            MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) != IDYES)
                return;
            finishBrowserPreviewRead();
            const auto destination = files.trashWave(entry.path);
            libraryMoved(display, entry.path, destination, false, false);
            status = L"WAV retiré. Gérer permet de le restaurer.";
        } else if (command == Restore) {
            finishBrowserPreviewRead();
            const auto restored = files.restoreLastWave();
            if (restored.first.empty()) {
                status = L"La corbeille de Kick est vide.";
                return;
            }
            libraryMoved(display, restored.first, restored.second, false, true);
            status = L"WAV restauré · " + restored.second.filename().wstring();
        }
    } catch (const std::exception& e) {
        status = L"Bibliothèque · " + wide(e.what());
    }
}
