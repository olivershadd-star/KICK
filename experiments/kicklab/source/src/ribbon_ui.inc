// SPDX-License-Identifier: AGPL-3.0-or-later
Box ribbonBox()const{return {101,575,252,19};}
Box ribbonSceneBox(int scene)const{return {scene?359:20,569,77,30};}

void moveRibbon(int x){
    const auto box=ribbonBox();
    const double position=std::clamp(double(x-box.x)/box.w,0.,1.);
    if(engine.blendPerformanceScenes(position)){markProjectDirty();paintSnapshotDirty=true;}
}

void captureRibbonScene(int scene){
    if(engine.capturePerformanceScene(scene)){
        status=scene?L"Scène B du ruban mémorisée.":L"Scène A du ruban mémorisée.";
        markProjectDirty();paintSnapshotDirty=true;
    }else status=L"Assigne d'abord au moins une commande sur la page Macro E ou F.";
}

void ribbonMenu(){
    HMENU menu=CreatePopupMenu();
    if(!menu)return;
    AppendMenuW(menu,MF_STRING,1,L"Apprendre le ruban MIDI · CC ou Pitch Bend");
    AppendMenuW(menu,MF_STRING,2,L"Retirer l'assignation MIDI du ruban");
    POINT point{};GetCursorPos(&point);
    const UINT choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,point.x,point.y,0,window,nullptr);
    DestroyMenu(menu);
    if(choice==1){
        midiLearnPad=midiLearnTarget=midiLearnCommand=-1;ribbonLearn=true;
        status=L"MIDI Learn · glisse sur le ruban de la Maschine+.";
    }else if(choice==2){
        ribbonLearn=false;ribbonMidi={};saveMidiProfile();
    }
}

bool receiveRibbonMidi(int type,int channel,int data1,int data2){
    using Kind=lab::MidiMessageKind;
    if(type!=0xb0&&type!=0xe0)return false;
    const auto kind=type==0xb0?Kind::ControlChange:Kind::PitchBend;
    if(ribbonLearn){
        if(kind==Kind::ControlChange){
            for(const auto& binding:midiQlinks)if(binding.channel==channel&&binding.cc==data1)return true;
            for(const auto& binding:midiCommands)
                if(binding.kind==kind&&binding.channel==channel&&binding.number==data1)return true;
        }
        ribbonMidi={kind,channel,type==0xb0?data1:0};
        ribbonLearn=false;
        status=saveMidiProfile()?L"Ruban MIDI assigné.":L"Impossible de sauvegarder le profil MIDI.";
        return true;
    }
    if(ribbonMidi.kind!=kind||ribbonMidi.channel!=channel||(type==0xb0&&ribbonMidi.number!=data1))return false;
    const double position=type==0xb0?data2/127.:(data1+128.*data2)/16383.;
    if(engine.blendPerformanceScenes(position)){markProjectDirty();paintSnapshotDirty=true;}
    return true;
}

bool clickRibbon(int x,int y,bool right){
    for(int scene=0;scene<2;++scene)if(ribbonSceneBox(scene).contains(x,y)){
        captureRibbonScene(scene);
        return true;
    }
    if(!ribbonBox().contains(x,y))return false;
    if(right)ribbonMenu();
    else{
        ribbonDrag=true;SetCapture(window);moveRibbon(x);
    }
    return true;
}

void paintRibbon(HDC dc,const lab::Snapshot& snapshot){
    const auto box=ribbonBox();
    round(dc,box,RGB(14,24,34));
    const bool ready=snapshot.performanceScenes[0].hasValues()&&snapshot.performanceScenes[1].hasValues();
    if(ready){
        const int x=box.x+5+int((box.w-10)*snapshot.sceneBlend);
        fill(dc,{x-2,box.y+2,4,box.h-4},accent);
    }else text(dc,box,ribbonLearn?L"MIDI LEARN":L"RUBAN · SCÈNES",9,muted,FW_SEMIBOLD,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    for(int scene=0;scene<2;++scene)
        button(dc,ribbonSceneBox(scene),scene?L"CAP B":L"CAP A",snapshot.performanceScenes[scene].hasValues());
}
