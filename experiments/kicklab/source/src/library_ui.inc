// SPDX-License-Identifier: AGPL-3.0-or-later
struct LibraryImportResult {
    std::filesystem::path last;
    std::wstring error;
    int display=0,copied=0,failed=0;
};
std::atomic<bool> cancelLibraryImport{false};
std::future<LibraryImportResult> libraryImport;

std::vector<std::filesystem::path> chooseLibraryWaves(){
    std::vector<wchar_t> text(65536,0);
    OPENFILENAMEW dialog{};
    dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=window;dialog.lpstrFile=text.data();
    dialog.nMaxFile=DWORD(text.size());dialog.lpstrFilter=L"Audio WAV (*.wav)\0*.wav\0\0";
    dialog.lpstrTitle=L"Importer des WAV dans la bibliothèque";
    dialog.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_FILEMUSTEXIST|OFN_ALLOWMULTISELECT;
    if(!GetOpenFileNameW(&dialog))return {};
    const std::filesystem::path first(text.data());
    const wchar_t* name=text.data()+std::wcslen(text.data())+1;
    if(!*name)return {first};
    std::vector<std::filesystem::path> paths;
    for(;*name;name+=std::wcslen(name)+1)paths.push_back(first/name);
    return paths;
}

static int CALLBACK libraryFolderInit(HWND hwnd,UINT message,LPARAM,LPARAM data){
    if(message==BFFM_INITIALIZED&&data)SendMessageW(hwnd,BFFM_SETSELECTIONW,TRUE,data);
    return 0;
}
std::filesystem::path chooseLibraryFolder(const wchar_t* label,const std::filesystem::path& initial){
    const bool apartment=SUCCEEDED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED));
    BROWSEINFOW dialog{};
    dialog.hwndOwner=window;dialog.lpszTitle=label;dialog.ulFlags=BIF_RETURNONLYFSDIRS;
    if(apartment)dialog.ulFlags|=BIF_NEWDIALOGSTYLE|BIF_EDITBOX;
    dialog.lpfn=libraryFolderInit;dialog.lParam=reinterpret_cast<LPARAM>(initial.c_str());
    auto* choice=SHBrowseForFolderW(&dialog);
    wchar_t path[MAX_PATH]{};
    const bool found=choice&&SHGetPathFromIDListW(choice,path)!=FALSE;
    CoTaskMemFree(choice);
    if(apartment)CoUninitialize();
    return found?std::filesystem::path(path):std::filesystem::path{};
}

struct TextDialogValue {
    std::wstring text;
    int maximum=0;
};
static INT_PTR CALLBACK textValueDialog(HWND hwnd,UINT message,WPARAM key,LPARAM data){
    if(message==WM_INITDIALOG){
        SetWindowLongPtrW(hwnd,DWLP_USER,data);
        auto* value=reinterpret_cast<TextDialogValue*>(data);
        SetDlgItemTextW(hwnd,100,value->text.c_str());
        SendDlgItemMessageW(hwnd,100,EM_LIMITTEXT,value->maximum?3:240,0);
        SendDlgItemMessageW(hwnd,100,EM_SETSEL,0,-1);
        SetFocus(GetDlgItem(hwnd,100));
        return FALSE;
    }
    if(message!=WM_COMMAND)return FALSE;
    if(LOWORD(key)==IDCANCEL){EndDialog(hwnd,IDCANCEL);return TRUE;}
    if(LOWORD(key)!=IDOK)return FALSE;
    wchar_t value[241]{};
    GetDlgItemTextW(hwnd,100,value,int(std::size(value)));
    auto& result=*reinterpret_cast<TextDialogValue*>(GetWindowLongPtrW(hwnd,DWLP_USER));
    if(result.maximum){
        BOOL valid=FALSE;
        const auto number=GetDlgItemInt(hwnd,100,&valid,FALSE);
        if(!valid||number<1||number>unsigned(result.maximum)){
            const auto hint=L"Saisis un nombre de 1 à "+std::to_wstring(result.maximum)+L".";
            MessageBoxW(hwnd,hint.c_str(),L"Séquenceur KICK",MB_OK|MB_ICONINFORMATION);
            return TRUE;
        }
    }else if(!lab::validLibraryName(std::filesystem::path(value))){
        MessageBoxW(hwnd,L"Saisis un nom de fichier ou de dossier valide.",L"Bibliothèque KICK",MB_OK|MB_ICONINFORMATION);
        return TRUE;
    }
    result.text=value;
    EndDialog(hwnd,IDOK);
    return TRUE;
}
bool chooseTextValue(const wchar_t* title,TextDialogValue& value){
    std::vector<WORD> data;
    const auto putDword=[&](DWORD value){data.push_back(WORD(value));data.push_back(WORD(value>>16));};
    const auto putText=[&](const wchar_t* value){while(*value)data.push_back(WORD(*value++));data.push_back(0);};
    putDword(WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME|DS_CENTER|DS_SETFONT);
    putDword(0);
    data.insert(data.end(),{3,0,0,224,55,0,0});
    putText(title);data.push_back(9);putText(L"Segoe UI");
    const auto control=[&](DWORD style,WORD x,WORD y,WORD w,WORD h,WORD id,WORD cls,const wchar_t* label){
        if(data.size()%2)data.push_back(0);
        putDword(WS_CHILD|WS_VISIBLE|WS_TABSTOP|style);putDword(0);
        data.insert(data.end(),{x,y,w,h,id,0xffff,cls});
        putText(label);data.push_back(0);
    };
    control(WS_BORDER|ES_AUTOHSCROLL|(value.maximum?ES_NUMBER:0),8,7,208,15,100,0x81,L"");
    control(BS_DEFPUSHBUTTON,107,32,52,15,IDOK,0x80,L"OK");
    control(BS_PUSHBUTTON,164,32,52,15,IDCANCEL,0x80,L"Annuler");
    return DialogBoxIndirectParamW(GetModuleHandleW(nullptr),reinterpret_cast<const DLGTEMPLATE*>(data.data()),
           window,textValueDialog,reinterpret_cast<LPARAM>(&value))==IDOK;
}
std::wstring chooseLibraryName(const wchar_t* title,std::wstring name={}){
    TextDialogValue value{std::move(name)};
    return chooseTextValue(title,value)?value.text:std::wstring{};
}
int chooseMeasureNumber(const wchar_t* title,int current,int maximum){
    TextDialogValue value{std::to_wstring(current),maximum};
    return chooseTextValue(title,value)?std::stoi(value.text):0;
}

void refreshLibraryViews(int display,const std::filesystem::path& highlight={}){
    for(int screen=0;screen<lab::SurfaceDisplays;++screen)
        if(surface.displays[screen].module==lab::DisplayModule::Browser)
            refreshSurfaceBrowser(screen,false,screen==display?highlight:std::filesystem::path{});
    paintSnapshotDirty=true;
    InvalidateRect(window,nullptr,FALSE);
}
void libraryMoved(int display,const std::filesystem::path& from,const std::filesystem::path& to,bool directory,bool highlight){
    if(engine.relocateSampleReferences(from.u8string(),to.u8string(),directory))markProjectDirty();
    if(directory)for(auto& browser:browsers){
        const auto mapped=lab::pathAfterLibraryMove(browser.directory,from,to,true);
        if(!mapped.empty())browser.directory=mapped;
    }
    refreshLibraryViews(display,highlight?to:std::filesystem::path{});
}
void savePadToLibrary(int display=-1){
    display=display<0?surface.focusedDisplay:display;
    if(libraryImport.valid()){status=L"Un import de bibliothèque est en cours.";return;}
    const auto state=engine.snapshot();
    if(state.paths[selected].empty()){status=L"Charge d’abord un WAV dans le pad sélectionné.";return;}
    try{
        const lab::SampleLibrary files(library);
        auto folder=browsers[display].directory;
        if(folder.empty()||!std::filesystem::is_directory(folder))folder=library;
        const auto source=std::filesystem::u8path(state.paths[selected]);
        const auto destination=files.copyWave(source,folder);
        if(engine.relocateSampleReferences(source.u8string(),destination.u8string(),false,selected))markProjectDirty();
        refreshLibraryViews(display,destination);
        status=L"WAV du pad dans la bibliothèque · "+destination.filename().wstring();
    }catch(const std::exception& e){status=L"Copie impossible · "+wide(e.what());}
}
void startLibraryImport(int display,bool sort,bool folder){
    if(libraryImport.valid())return;
    const auto target=browsers[display].directory;
    const auto directory=folder?chooseLibraryFolder(L"Choisis le pack ou la bibliothèque à importer",target):std::filesystem::path{};
    const auto waves=folder?std::vector<std::filesystem::path>{}:chooseLibraryWaves();
    if(directory.empty()&&waves.empty())return;
    cancelLibraryImport=false;
    libraryImport=std::async(std::launch::async,[this,root=library,target,display,sort,directory,waves]{
        LibraryImportResult result;
        result.display=display;
        const lab::SampleLibrary files(root);
        try{
            if(!directory.empty())
                result.last=files.importFolder(directory,target,result.copied,result.failed,&cancelLibraryImport);
            else for(const auto& source:waves){
                if(cancelLibraryImport)break;
                try{
                    const auto destination=sort?files.sortFolder(source,root):target;
                    result.last=files.copyWave(source,destination);
                    ++result.copied;
                }catch(const std::exception& e){++result.failed;if(result.error.empty())result.error=wide(e.what());}
            }
        }catch(const std::exception& e){++result.failed;result.error=wide(e.what());}
        return result;
    });
    status=L"Copie des WAV dans la bibliothèque en cours…";
}
void pollLibraryImport(){
    if(!libraryImport.valid()||libraryImport.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
    const auto result=libraryImport.get();
    refreshLibraryViews(result.display,result.last);
    status=number(result.copied)+L" WAV dans la bibliothèque";
    if(result.failed)status+=L" · "+number(result.failed)+L" erreur(s)";
    if(!result.error.empty())status+=L" · "+result.error;
}

void setBrowserSource(int display,bool external,const std::filesystem::path& directory){
    auto& browser=browsers[display];
    (browser.external?browser.externalDirectory:browser.libraryDirectory)=browser.directory;
    browser.external=external;
    browser.directory=directory;
    browser.entries.clear();
    browser.scroll=browser.selected=0;
    stopBrowserPreview();
    refreshSurfaceBrowser(display,true);
    status=L"Browser · "+surfaceBrowserPath(browser);
}

void chooseBrowserSource(int display,Box anchor){
    auto& browser=browsers[display];
    HMENU menu=CreatePopupMenu();
    if(!menu)return;
    AppendMenuW(menu,MF_STRING|(browser.external?0:MF_CHECKED),1,L"Bibliothèque KICK (samples)");
    AppendMenuW(menu,MF_STRING,2,L"Choisir un dossier sur ce PC…");
    if(!browser.external)AppendMenuW(menu,MF_STRING,3,L"Gérer la bibliothèque…");
    POINT point{anchor.x*width/DesignWidth,(anchor.y+anchor.h)*height/DesignHeight};
    ClientToScreen(window,&point);
    const int choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,point.x,point.y,0,window,nullptr);
    DestroyMenu(menu);
    if(choice==1&&browser.external)setBrowserSource(display,false,browser.libraryDirectory);
    if(choice==2){
        const auto initial=browser.external?browser.directory:browser.externalDirectory;
        const auto folder=chooseLibraryFolder(L"Choisis un dossier de samples sur ce PC",initial);
        if(!folder.empty())setBrowserSource(display,true,folder);
    }
    if(choice==3&&!browser.external)manageLibrary(display,anchor);
}

void manageLibrary(int display,Box anchor){
    auto& browser=browsers[display];
    if(browser.external)return;
    const bool selectedEntry=browser.selected>=0&&browser.selected<int(browser.entries.size());
    const auto entry=selectedEntry?browser.entries[browser.selected]:BrowserEntry{};
    const UINT busy=libraryImport.valid()?MF_GRAYED:0;
    const UINT entryFlags=busy|(selectedEntry?0:MF_GRAYED);
    enum { ImportHere=1,ImportSorted,ImportFolder,SavePad,NewFolder,Rename,Move,Trash,Restore,Refresh };
    HMENU menu=CreatePopupMenu();
    if(!menu)return;
    AppendMenuW(menu,MF_STRING|busy,ImportHere,L"Importer des WAV ici…");
    AppendMenuW(menu,MF_STRING|busy,ImportSorted,L"Importer et classer par nom…");
    AppendMenuW(menu,MF_STRING|busy,ImportFolder,L"Importer un dossier et ses sous-dossiers…");
    AppendMenuW(menu,MF_STRING|busy,SavePad,L"Copier le WAV du pad ici");
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    AppendMenuW(menu,MF_STRING|busy,NewFolder,L"Nouveau dossier…");
    AppendMenuW(menu,MF_STRING|entryFlags,Rename,L"Renommer…");
    AppendMenuW(menu,MF_STRING|entryFlags,Move,L"Déplacer vers un dossier de la bibliothèque…");
    AppendMenuW(menu,MF_STRING|entryFlags|(entry.directory?MF_GRAYED:0),Trash,L"Mettre le WAV à la corbeille…");
    AppendMenuW(menu,MF_STRING|busy,Restore,L"Restaurer le dernier WAV retiré");
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    AppendMenuW(menu,MF_STRING,Refresh,L"Actualiser");
    POINT p{anchor.x*width/DesignWidth,(anchor.y+anchor.h)*height/DesignHeight};
    ClientToScreen(window,&p);
    const int command=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,p.x,p.y,0,window,nullptr);
    DestroyMenu(menu);
    if(!command)return;
    if(command==Refresh){refreshLibraryViews(display);status=L"Bibliothèque actualisée.";return;}
    try{
        lab::SampleLibrary files(library);
        if(command==ImportHere||command==ImportSorted||command==ImportFolder)
            startLibraryImport(display,command==ImportSorted,command==ImportFolder);
        else if(command==SavePad)savePadToLibrary(display);
        else if(command==NewFolder){
            const auto name=chooseLibraryName(L"Nouveau dossier");
            if(name.empty())return;
            const auto path=files.createFolder(browser.directory,name);
            refreshLibraryViews(display,path);
            status=L"Dossier créé · "+path.filename().wstring();
        }else if(command==Rename||command==Move){
            auto destination=entry.path;
            if(command==Rename){
                const auto name=chooseLibraryName(L"Renommer",entry.directory?entry.path.filename().wstring():entry.path.stem().wstring());
                if(name.empty())return;
                auto renamed=std::filesystem::path(name);
                if(!entry.directory&&!lab::isLibraryWave(renamed))renamed+=entry.path.extension();
                destination=entry.path.parent_path()/renamed;
            }else{
                const auto folder=chooseLibraryFolder(L"Choisis un dossier sous samples",browser.directory);
                if(folder.empty())return;
                if(!files.contains(folder))throw std::runtime_error("Choisis un dossier sous samples.");
                destination=folder/entry.path.filename();
            }
            if(destination==entry.path)return;
            finishBrowserPreviewRead();
            files.move(entry.path,destination,entry.directory);
            libraryMoved(display,entry.path,destination,entry.directory,true);
            status=L"Bibliothèque · "+destination.filename().wstring();
        }else if(command==Trash){
            const auto question=L"Mettre « "+entry.path.filename().wstring()+L" » à la corbeille de Kick ?";
            if(MessageBoxW(window,question.c_str(),L"Retirer un WAV",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)return;
            finishBrowserPreviewRead();
            const auto destination=files.trashWave(entry.path);
            libraryMoved(display,entry.path,destination,false,false);
            status=L"WAV retiré. Gérer permet de le restaurer.";
        }else if(command==Restore){
            finishBrowserPreviewRead();
            const auto restored=files.restoreLastWave();
            if(restored.first.empty()){status=L"La corbeille de Kick est vide.";return;}
            libraryMoved(display,restored.first,restored.second,false,true);
            status=L"WAV restauré · "+restored.second.filename().wstring();
        }
    }catch(const std::exception& e){status=L"Bibliothèque · "+wide(e.what());}
}
