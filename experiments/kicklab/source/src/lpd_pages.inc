// SPDX-License-Identifier: AGPL-3.0-or-later
static constexpr std::array<const wchar_t*,8> lpdPageNames{
    L"Mix 1–8",L"Mix 9–16",L"FX Pad 1–2",L"FX Pad 3–4",
    L"Macros libres 1",L"Macros libres 2",L"Master EQ / Gain",L"Master Dynamique"
};
static constexpr std::array<const wchar_t*,int(lab::MasterControl::Count)> masterControlLabels{
    L"Gain d'entrée",L"Graves · 120 Hz",L"Médiums",L"Fréquence médiums",L"Aigus · 8 kHz",
    L"Seuil",L"Ratio",L"Attaque",L"Relâchement",L"Gain du limiteur",L"Plafond",L"Relâchement"
};
static constexpr std::array<const wchar_t*,4> masterStageLabels{
    L"Gain d'entrée",L"EQ",L"Compresseur",L"Limiteur"
};

int lpdMasterControl(int page,int knob)const{
    if(page==6)return knob<5?knob:-1;
    return knob<7?5+knob:-1;
}

lab::QLinkTarget lpdPageTarget(const lab::Snapshot& snapshot,int page,int knob)const{
    using Parameter=lab::QLinkParameter;
    if(page<2)return {Parameter::TrackLevel,page*8+knob};
    if(page<4){
        const int slot=(page-2)*2+knob/4,parameter=knob%4;
        const auto effect=snapshot.edits[selected].inserts[slot].effect;
        if(parameter<lab::insertParameterCount(effect))
            return {Parameter::Insert,selected,slot,parameter,effect};
        return {};
    }
    return snapshot.performanceMacros[(page-4)*8+knob];
}

double lpdPageValue(const lab::Snapshot& snapshot,int page,int knob)const{
    if(page<6)return lab::qLinkValue(snapshot,lpdPageTarget(snapshot,page,knob));
    const int control=lpdMasterControl(page,knob);
    return control<0?-1.:snapshot.masterFx.values[control];
}

std::wstring lpdValueText(int knob,double value)const{
    if(value<0)return L"—";
    if(lpdPage<6)return number(int(std::lround(100.*value)))+L" %";
    const auto control=lab::MasterControl(lpdMasterControl(lpdPage,knob));
    const double units=lab::masterControlUnits(control,value);
    switch(control){
    case lab::MasterControl::MidFrequency:return number(int(std::lround(units)))+L" Hz";
    case lab::MasterControl::Attack:
    case lab::MasterControl::Release:
    case lab::MasterControl::LimiterRelease:return decimal(units,1)+L" ms";
    case lab::MasterControl::Ratio:return decimal(units,1)+L" : 1";
    case lab::MasterControl::Ceiling:return decimal(units,1)+L" dBFS";
    default:return decimal(units,1)+L" dB";
    }
}

void openLpdPage(int page){
    if(page<0||page>=8)return;
    lpdPage=page;lpdPickupContext=-1;lpdPickup={};
    for(int display=0;display<2;++display)surface.bindDisplay(display,lab::DisplayModule::LpdPage,0,0,display);
    status=L"LPD8 · "+std::wstring(lpdPageNames[page]);
}

void setLpdPageControl(const lab::Snapshot& snapshot,int knob,double value){
    value=std::clamp(value,0.,1.);
    using Parameter=lab::QLinkParameter;
    if(lpdPage<2){
        const int track=lpdPage*8+knob;
        engine.setTrackLevel(track,value);
        if(automationWrite){
            const int step=snapshot.playing?snapshot.playBar*lab::Steps+std::max(0,snapshot.step):
                snapshot.viewBar*lab::Steps+std::clamp(eventStep,0,lab::Steps-1);
            engine.setTrackAutomationPoint(track,step,lab::TrackAutomationParameter::Level,value);
        }
    }else if(lpdPage<4){
        const auto target=lpdPageTarget(snapshot,lpdPage,knob);
        if(target.parameter!=Parameter::Insert)return;
        engine.setInsertParameter(target.pad,target.slot,target.control,value);
        writeEffectAutomationPoint(target.pad,target.slot,target.control,value);
    }else if(lpdPage<6){
        const int index=(lpdPage-4)*8+knob;
        if(!engine.setPerformanceMacro(index,value,false,automationWrite?std::clamp(eventStep,0,lab::Steps-1):-1))return;
    }else{
        const int control=lpdMasterControl(lpdPage,knob);
        if(control<0)return;
        engine.setMasterControl(lab::MasterControl(control),value);
    }
    markProjectDirty();paintSnapshotDirty=true;
}

void moveLpdPageControl(int knob,double change){
    const auto snapshot=engine.snapshot();
    const double value=lpdPageValue(snapshot,lpdPage,knob);
    if(value>=0){
        lpdPickup[knob]={};
        setLpdPageControl(snapshot,knob,value+change);
    }
}

void receiveLpdKnob(int knob,int data){
    if(lpdPage<0){setMacroValue(knob,data/127.);return;}
    const auto snapshot=engine.snapshot();
    int context=0;
    if(lpdPage<2)context=snapshot.sequence;
    else if(lpdPage<4){
        const auto& inserts=snapshot.edits[selected].inserts;
        const int first=(lpdPage-2)*2;
        context=(((snapshot.program*lab::Pads+selected)*256+int(inserts[first].effect))*256+int(inserts[first+1].effect));
    }else if(lpdPage<6)context=snapshot.sequence*lab::Programs+snapshot.program;
    if(lpdPickupContext!=context){lpdPickupContext=context;lpdPickup={};}
    const double current=lpdPageValue(snapshot,lpdPage,knob);
    if(current>=0&&lpdPickup[knob].accept(data,current))
        setLpdPageControl(snapshot,knob,lpdPage<2?std::round(data*100./127.)/100.:data/127.);
}

void startLpdPageLearn(int page,bool toggle){
    lpdLearnKnob=lpdLearnPad=-1;
    lpdLearnPage=page;
    lpdPages[page].buttonMode=toggle?lab::MidiButtonMode::Toggle:lab::MidiButtonMode::Momentary;
    status=L"LPD8 · mode CC, frappe le pad pour "+std::wstring(lpdPageNames[page])+L".";
}

void chooseLpdPageLearn(int page){
    HMENU menu=CreatePopupMenu();
    if(!menu)return;
    AppendMenuW(menu,MF_STRING,1,L"Apprendre le CC · appui / relâchement");
    AppendMenuW(menu,MF_STRING,2,L"Apprendre le CC · bouton 0 / 127 alterné");
    POINT point{};GetCursorPos(&point);
    const UINT choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,point.x,point.y,0,window,nullptr);
    DestroyMenu(menu);
    if(choice)startLpdPageLearn(page,choice==2);
}

Box masterFxToggleBox(int display)const{
    const auto box=surfaceDisplayBox(display);
    return {box.x+14,box.y+258,140,26};
}

void paintLpdPage(HDC dc,int display,const lab::Snapshot& snapshot){
    const auto box=surfaceDisplayBox(display);
    text(dc,{box.x+14,box.y+8,box.w-28,28},L"LPD8 · "+std::wstring(lpdPageNames[lpdPage]),14,accent,FW_SEMIBOLD);
    for(int row=0;row<4;++row){
        const int knob=display*4+row;
        const auto item=surfaceMixerTrackBox(display,row);
        const double value=lpdPageValue(snapshot,lpdPage,knob);
        std::wstring name;
        if(lpdPage<6)name=qLinkName(lpdPageTarget(snapshot,lpdPage,knob));
        else{
            const int control=lpdMasterControl(lpdPage,knob);
            name=control>=0?masterControlLabels[control]:L"—";
        }
        round(dc,item,RGB(18,31,35));
        text(dc,{item.x+8,item.y,42,item.h},L"M"+number(knob+1),10,accent,FW_SEMIBOLD);
        text(dc,{item.x+56,item.y,item.w-176,item.h},name,11,ink);
        text(dc,{item.x+item.w-100,item.y,90,item.h},lpdValueText(knob,value),11,accent,FW_NORMAL,DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
    }
    if(lpdPage>=6){
        const int stage=(lpdPage-6)*2+display;
        button(dc,masterFxToggleBox(display),masterStageLabels[stage],snapshot.masterFx.enabled[stage]);
        if(lpdPage==7){
            const float reduction=display?snapshot.masterLimiterReductionDb:snapshot.compressorReductionDb;
            text(dc,{box.x+169,box.y+258,210,26},L"Réduction "+decimal(reduction,1)+L" dB",11,accent);
        }
    }
}
