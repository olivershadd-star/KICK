// SPDX-License-Identifier: AGPL-3.0-or-later
// Écran BROWSER : arborescence des samples et kits, écoute, chargement.
// Fichier inclus dans la classe App de windows.cpp (fonctions membres uniquement).

Box surfaceBrowserSourceBox(int display) const {
    return {surfaceX(display) + 390, SurfaceY + 7, 148, 27};
}

Box surfaceBrowserPreviousBox(int display) const {
    return {surfaceX(display) + 14, SurfaceY + 46, 42, 34};
}

Box surfaceBrowserCategoryBox(int display) const {
    return {surfaceX(display) + 62, SurfaceY + 46, 422, 34};
}

Box surfaceBrowserNextBox(int display) const {
    return {surfaceX(display) + 496, SurfaceY + 46, 42, 34};
}

Box surfaceBrowserFileBox(int display, int row) const {
    return {surfaceX(display) + 14, SurfaceY + 90 + row * 31, SurfaceContentWidth, 27};
}

Box surfaceBrowserModeBox(int display) const {
    return {surfaceX(display) + 14, SurfaceY + 252, 105, 30};
}

Box surfaceBrowserAuditionBox(int display) const {
    return {surfaceX(display) + 127, SurfaceY + 252, 105, 30};
}

Box surfaceBrowserLoadBox(int display) const {
    return {surfaceX(display) + 240, SurfaceY + 252, 134, 30};
}

Box surfaceBrowserManageBox(int display) const {
    return {surfaceX(display) + 382, SurfaceY + 252, 156, 30};
}

std::wstring surfaceBrowserModeName(int mode) const {
    return mode == 1 ? L"AUD AUTO" : mode == 2 ? L"AUD MAN" : L"AUD OFF";
}

void stopBrowserPreview() {
    if (browserPreviewDisplay < 0)
        return;
    ++browserPreviewRequest;
    browserPreviewDisplay = -1;
    pendingBrowserPreview.clear();
    engine.stopPreview();
}

void finishBrowserPreviewRead() {
    stopBrowserPreview();
    // On Windows a rename can fail while the decoder has the file open.
    if (browserPreview.valid())
        browserPreview.wait();
}

void startBrowserPreview() {
    if (browserPreview.valid() || pendingBrowserPreview.empty())
        return;
    const auto path = std::exchange(pendingBrowserPreview, {});
    try {
        browserPreview = std::async(std::launch::async, [path, id = browserPreviewRequest] {
            BrowserPreviewResult result{id, {}, {}};
            result.sample = lab::Engine::readPreview(path.u8string(), result.error);
            return result;
        });
    } catch (const std::exception& error) {
        browsers[browserPreviewDisplay].previewError = L"Préécoute impossible : " + wide(error.what());
    }
}

void pollBrowserPreview() {
    if (browserPreviewDisplay >= 0 &&
        (tab != 0 || surface.displays[browserPreviewDisplay].module != lab::DisplayModule::Browser))
        stopBrowserPreview();
    if (!browserPreview.valid() ||
        browserPreview.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return;
    const auto result = browserPreview.get();
    if (result.request == browserPreviewRequest && browserPreviewDisplay >= 0) {
        if (result.sample)
            engine.playPreview(*result.sample);
        else
            browsers[browserPreviewDisplay].previewError = L"Préécoute impossible : " + wide(result.error);
    }
    startBrowserPreview();
}

void auditionSurfaceBrowser(int display) {
    auto& browser = browsers[display];
    if (display != 1 || browser.auditionMode == 0)
        return;
    browser.previewError.clear();
    stopBrowserPreview();
    if (browser.selected < 0 || browser.selected >= int(browser.entries.size()) ||
        browser.entries[browser.selected].directory)
        return;
    browserPreviewDisplay = display;
    pendingBrowserPreview = browser.entries[browser.selected].path;
    startBrowserPreview();
}

bool isBrowserKit(const std::filesystem::path& path) const {
    auto extension = path.extension().wstring();
    for (auto& c : extension)
        c = wchar_t(std::towlower(c));
    return extension == L".kickkit";
}

std::wstring surfaceBrowserPath(const BrowserState& browser) const {
    return browser.directory.empty() ? L"Choisir un dossier" : browser.directory.wstring();
}

std::vector<BrowserEntry> browserEntries(const std::filesystem::path& directory) const {
    std::vector<BrowserEntry> entries;
    std::error_code error;
    if (directory.empty())
        return entries;
    for (std::filesystem::directory_iterator it(directory, error), end; !error && it != end;
         it.increment(error)) {
        if (lab::isLibraryInternal(it->path().filename()))
            continue;
        const auto type = it->symlink_status(error);
        if (error)
            break;
        const bool folder = std::filesystem::is_directory(type);
        const bool file = std::filesystem::is_regular_file(type);
        if (folder ||
            (file && (lab::isLibraryWave(it->path()) || (libraryPage == 2 && isBrowserKit(it->path())))))
            entries.push_back({it->path(), folder});
    }
    const auto folded = [](const auto& path) {
        auto name = path.filename().wstring();
        for (auto& c : name)
            c = wchar_t(std::towlower(c));
        return name;
    };
    std::sort(entries.begin(), entries.end(), [&](const auto& a, const auto& b) {
        return a.directory != b.directory ? a.directory > b.directory : folded(a.path) < folded(b.path);
    });
    return entries;
}

void setBrowserCursor(BrowserState& browser, int index) {
    browser.selected = std::clamp(index, 0, std::max(0, int(browser.entries.size()) - 1));
    browser.scroll = std::clamp(browser.scroll, std::max(0, browser.selected - 4),
                                std::min(browser.selected, std::max(0, int(browser.entries.size()) - 5)));
}

void populateBrowserContents(const std::filesystem::path& highlight = {}) {
    auto& tree = browsers[0];
    auto& files = browsers[1];
    files.entries.clear();
    files.selected = files.scroll = 0;
    files.previewError.clear();
    files.directory = tree.directory;
    browserKit.clear();
    if (tree.entries.empty())
        return;
    const auto& item = tree.entries[tree.selected];
    files.directory = item.directory ? item.path : tree.directory;
    if (!item.directory && isBrowserKit(item.path)) {
        browserKit = item.path;
        std::string error;
        for (const auto& path : lab::Engine::kitSamples(item.path.u8string(), library.u8string(), error))
            files.entries.push_back({std::filesystem::u8path(path), false});
        if (!error.empty())
            files.previewError = wide(error);
    } else {
        files.entries = browserEntries(files.directory);
        if (item.path == tree.directory)
            files.entries.erase(std::remove_if(files.entries.begin(), files.entries.end(),
                                               [](const auto& entry) { return entry.directory; }),
                                files.entries.end());
    }
    if (!highlight.empty()) {
        const auto found = std::find_if(files.entries.begin(), files.entries.end(),
                                        [&](const auto& entry) { return entry.path == highlight; });
        if (found != files.entries.end())
            setBrowserCursor(files, int(found - files.entries.begin()));
    }
}

void refreshBrowserTree(const std::filesystem::path& preferred = {}, const std::filesystem::path& file = {}) {
    auto& tree = browsers[0];
    const auto old = preferred.empty() && tree.selected < int(tree.entries.size())
                         ? tree.entries[tree.selected].path
                         : preferred;
    tree.entries = browserEntries(tree.directory);
    const bool ownWaves = std::any_of(tree.entries.begin(), tree.entries.end(), [&](const auto& entry) {
        return !entry.directory && !isBrowserKit(entry.path);
    });
    tree.entries.erase(
        std::remove_if(tree.entries.begin(), tree.entries.end(),
                       [&](const auto& entry) { return !entry.directory && !isBrowserKit(entry.path); }),
        tree.entries.end());
    if (ownWaves)
        tree.entries.push_back({tree.directory, true});
    const auto selected = std::find_if(tree.entries.begin(), tree.entries.end(),
                                       [&](const auto& entry) { return entry.path == old; });
    if (selected != tree.entries.end())
        setBrowserCursor(tree, int(selected - tree.entries.begin()));
    else
        setBrowserCursor(tree, tree.selected);
    populateBrowserContents(file);
}

void openBrowserPage(int page) {
    stopBrowserPreview();
    pendingBrowserFile.clear();
    libraryPage = std::clamp(page, 0, 3);
    auto& tree = browsers[0];
    tree.directory = libraryRoots[libraryPage];
    tree.selected = tree.scroll = 0;
    tree.entries.clear();
    surface.openSection(lab::DisplayModule::Browser, lab::DisplayModule::Browser);
    refreshBrowserTree();
    status = std::wstring(L"Browser · ") + libraryNames[libraryPage];
}

void selectSurfaceBrowserEntry(int display, int index, bool audition) {
    auto& browser = browsers[display];
    if (index < 0 || index >= int(browser.entries.size()))
        return;
    const bool changed = index != browser.selected;
    setBrowserCursor(browser, index);
    if (display == 0) {
        if (changed) {
            pendingBrowserFile.clear();
            stopBrowserPreview();
            populateBrowserContents();
        }
    } else if (audition && browser.auditionMode == 1)
        auditionSurfaceBrowser(1);
    else if (changed) {
        browser.previewError.clear();
        stopBrowserPreview();
    }
}

void moveSurfaceBrowserSelection(int display, int delta) {
    const auto& browser = browsers[display];
    if (browser.entries.empty() || !delta)
        return;
    const int index = std::clamp(browser.selected + (delta > 0 ? 1 : -1), 0, int(browser.entries.size()) - 1);
    if (index != browser.selected)
        selectSurfaceBrowserEntry(display, index, true);
}

void focusBrowserFiles() {
    surface.focusDisplay(1);
    if (browsers[1].auditionMode == 1)
        auditionSurfaceBrowser(1);
}

void moveSurfaceBrowserCategory(int display, int delta) {
    auto& tree = browsers[0];
    auto& pane = browsers[display];
    if (delta < 0) {
        const auto old = tree.directory;
        if (old.empty() || old == libraryRoots[libraryPage]) {
            surface.focusDisplay(0);
            return;
        }
        tree.directory = old.parent_path();
        tree.entries.clear();
        tree.selected = tree.scroll = 0;
        stopBrowserPreview();
        refreshBrowserTree(old);
        surface.focusDisplay(0);
        return;
    }
    if (pane.entries.empty())
        return;
    const auto entry = pane.entries[pane.selected];
    if (!entry.directory) {
        if (display == 0)
            focusBrowserFiles();
        return;
    }
    if (entry.path == tree.directory) {
        focusBrowserFiles();
        return;
    }
    stopBrowserPreview();
    tree.directory = entry.path;
    tree.entries.clear();
    tree.selected = tree.scroll = 0;
    refreshBrowserTree();
    if (tree.entries.size() == 1 && tree.entries[0].path == tree.directory)
        focusBrowserFiles();
    else
        surface.focusDisplay(0);
}

void setBrowserPendingFile() {
    const auto& pane = browsers[1];
    if (pane.entries.empty())
        return;
    const auto& entry = pane.entries[pane.selected];
    if (entry.directory) {
        moveSurfaceBrowserCategory(1, 1);
        return;
    }
    pendingBrowserFile = entry.path;
    status = L"Sélection · " + entry.path.filename().wstring();
}

void loadSurfaceBrowserSelection(int display) {
    if (display == 0) {
        focusBrowserFiles();
        return;
    }
    auto& pane = browsers[1];
    if (pane.entries.empty()) {
        status = L"Ce dossier est vide.";
        return;
    }
    const auto entry = pane.entries[pane.selected];
    if (entry.directory) {
        moveSurfaceBrowserCategory(1, 1);
        return;
    }
    const auto current = workspaceSnapshot();
    const int pad = selected;
    std::string error;
    stopBrowserPreview();
    if (isBrowserKit(entry.path)) {
        if (!engine.openKit(entry.path.u8string(), library.u8string(), error, current.sequence)) {
            status = wide(error);
            return;
        }
    } else if (!engine.loadForSequence(current.sequence, pad, entry.path.u8string(), error)) {
        status = L"Chargement impossible · " + wide(error);
        return;
    }
    pendingBrowserFile.clear();
    status = (isBrowserKit(entry.path) ? L"Kit chargé · " : L"Pad " + padName(pad) + L" · ") +
             entry.path.filename().wstring();
    markProjectDirty();
}

void loadBrowserKit() {
    if (browserKit.empty())
        return;
    std::string error;
    stopBrowserPreview();
    if (engine.openKit(browserKit.u8string(), library.u8string(), error, workspaceSnapshot().sequence)) {
        markProjectDirty();
        status = L"Kit chargé · " + browserKit.filename().wstring();
    } else
        status = wide(error);
}

void showSurfaceBrowser(int) {
    tab = 0;
    if (surface.displays[0].module != lab::DisplayModule::Browser) {
        beforeBrowser = surface;
        hasBrowserReturn = true;
    }
    openBrowserPage(0);
}

void moveBrowserMenu(int dx, int dy) {
    if (dx < 0) {
        if (surface.focusedDisplay == 1) {
            stopBrowserPreview();
            surface.focusDisplay(0);
        } else
            moveSurfaceBrowserCategory(0, -1);
    }
    if (dx > 0 && surface.focusedDisplay == 0)
        focusBrowserFiles();
    if (dy)
        moveSurfaceBrowserSelection(surface.focusedDisplay, dy);
    return;
}

void activateBrowserMenu() {
    if (surface.focusedDisplay == 0)
        moveSurfaceBrowserCategory(0, 1);
    else
        setBrowserPendingFile();
    return;
}

bool clickBrowserDisplay(int x, int y, bool right, int& display) {
    auto& browser = browsers[display];
    if (surfaceBrowserSourceBox(display).contains(x, y) ||
        surfaceBrowserCategoryBox(display).contains(x, y)) {
        chooseBrowserSource(display, surfaceBrowserSourceBox(display));
        return true;
    }
    if (surfaceBrowserPreviousBox(display).contains(x, y)) {
        moveSurfaceBrowserCategory(display, -1);
        return true;
    }
    if (surfaceBrowserNextBox(display).contains(x, y)) {
        moveSurfaceBrowserCategory(display, 1);
        return true;
    }
    for (int row = 0; row < 5; ++row)
        if (surfaceBrowserFileBox(display, row).contains(x, y)) {
            selectSurfaceBrowserEntry(display, browser.scroll + row, !right);
            if (right)
                manageLibrary(display, surfaceBrowserFileBox(display, row));
            return true;
        }
    if (surfaceBrowserModeBox(display).contains(x, y)) {
        browser.auditionMode = (browser.auditionMode + 1) % 3;
        browser.previewError.clear();
        if (browser.auditionMode == 1)
            auditionSurfaceBrowser(display);
        else if (browserPreviewDisplay == display)
            stopBrowserPreview();
        return true;
    }
    if (surfaceBrowserAuditionBox(display).contains(x, y)) {
        if (display == 0)
            focusBrowserFiles();
        else
            auditionSurfaceBrowser(1);
        return true;
    }
    if (surfaceBrowserLoadBox(display).contains(x, y)) {
        if (display == 0)
            moveSurfaceBrowserCategory(0, 1);
        else
            loadSurfaceBrowserSelection(1);
        return true;
    }
    if (surfaceBrowserManageBox(display).contains(x, y)) {
        manageLibrary(display, surfaceBrowserManageBox(display));
        return true;
    }
    return true;
}

bool surfaceBrowserDoubleClick(int x, int y) {
    for (int display = 0; display < lab::SurfaceDisplays; ++display) {
        auto& binding = surface.displays[display];
        if (binding.module != lab::DisplayModule::Browser || !surfaceDisplayBox(display).contains(x, y))
            continue;
        auto& browser = browsers[display];
        surface.focusDisplay(display);
        for (int row = 0; row < 5; ++row)
            if (surfaceBrowserFileBox(display, row).contains(x, y)) {
                const int index = browser.scroll + row;
                if (index < 0 || index >= int(browser.entries.size()))
                    return true;
                selectSurfaceBrowserEntry(display, index, false);
                if (display == 0 || browser.entries[index].directory)
                    moveSurfaceBrowserCategory(display, 1);
                else
                    loadSurfaceBrowserSelection(1);
                return true;
            }
        return true;
    }
    return false;
}

void paintBrowserDisplay(HDC dc, int display, Box& box, bool& focused, const lab::DisplayBinding& binding) {
    const auto& browser = browsers[display];
    text(dc, {box.x + 14, box.y + 9, 290, 24},
         L"ÉCRAN " + std::wstring(display ? L"B" : L"A") + L"  ·  BROWSER  ·  PAD " + padName(binding.pad),
         12, focused ? accent : muted, FW_SEMIBOLD);
    button(dc, surfaceBrowserSourceBox(display), std::wstring(L"DOSSIER · ") + libraryNames[libraryPage]);
    fill(dc, {box.x + 14, box.y + 39, box.w - 28, 1}, RGB(34, 48, 57));
    button(dc, surfaceBrowserPreviousBox(display), L"<");
    button(dc, surfaceBrowserCategoryBox(display), surfaceBrowserPath(browser), true);
    button(dc, surfaceBrowserNextBox(display), L">");
    for (int row = 0; row < 5; ++row) {
        auto b = surfaceBrowserFileBox(display, row);
        const int index = browser.scroll + row;
        const bool selectedFile = index == browser.selected && index < int(browser.entries.size());
        if (selectedFile)
            round(dc, b, accent, accent);
        else
            fill(dc, b, row % 2 ? RGB(18, 31, 35) : RGB(17, 28, 33));
        const bool directory = index < int(browser.entries.size()) && browser.entries[index].directory;
        const std::wstring name = index < int(browser.entries.size())
                                      ? (directory && browser.entries[index].path == browser.directory
                                             ? L"WAV de ce dossier"
                                             : (directory ? L"[DOSSIER]  " : L"") +
                                                   browser.entries[index].path.filename().wstring())
                                      : (row == 0 && browser.entries.empty() ? L"Dossier vide" : L"");
        text(dc, {b.x + 10, b.y, b.w - 20, b.h}, name, 10,
             selectedFile ? bg : (browser.entries.empty() ? muted : ink),
             selectedFile ? FW_SEMIBOLD : FW_NORMAL);
    }
    if (!browser.previewError.empty())
        text(dc, {box.x + 14, box.y + 240, box.w - 28, 12}, browser.previewError, 9, RGB(255, 133, 103));
    const bool directory = browser.selected >= 0 && browser.selected < int(browser.entries.size()) &&
                           browser.entries[browser.selected].directory;
    button(dc, surfaceBrowserModeBox(display), surfaceBrowserModeName(browser.auditionMode),
           browser.auditionMode > 0);
    button(dc, surfaceBrowserAuditionBox(display), L"Écouter", browser.auditionMode > 0 && !directory);
    button(dc, surfaceBrowserLoadBox(display), directory ? L"Ouvrir" : L"Charger", !browser.entries.empty());
    button(dc, surfaceBrowserManageBox(display), libraryImport.valid() ? L"Import en cours" : L"Gérer");
    return;
}

void activateBrowserSoft(int display, int soft) {
    if (display == 0) {
        openBrowserPage(soft);
        return;
    }
    if (soft == 0)
        chooseLibraryRoot(libraryPage);
    else if (soft == 1)
        auditionSurfaceBrowser(1);
    else if (soft == 2)
        loadSurfaceBrowserSelection(1);
    else if (libraryPage == 2 && !browserKit.empty())
        loadBrowserKit();
    else
        manageLibrary(1, surfaceSoftButtonBox(1, soft));
    return;
}
