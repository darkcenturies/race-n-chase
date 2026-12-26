#include "InterfaceHost.h"

namespace HarborMenu {
static const InterfaceMenu* api(){
    return static_cast<const InterfaceMenu*>(InterfaceHost::service("harbor-menu"));
}
static bool root(int page){
    return page==MENUPAGE_START_MENU || page==MENUPAGE_PAUSE_MENU;
}
static int entries[8];
static int parent=-1,child=-1,selection=0;
static void back(int page,int& target,int& option){
    if(page==child && root(parent) && api()){
        target=parent;
        option=selection;
        child=-1;
    }
}
// Keep native actions, sound, confirmation and save handling. Only borrow the
// root page while the stock manager is dispatching input or drawing it.
struct Rows {
    CMenuManager& manager;
    int page;
    CMenuScreenCustom saved;
    const InterfaceMenu* menu;
    Rows(CMenuManager& m):manager(m),page(m.m_nCurrScreen),menu(root(page)?api():nullptr){
        if(!menu)return;
        auto& screen=aScreens[page];
        saved=screen;
        bool map=false,photo=false;
        for(auto& row:screen.m_aEntries){
#ifdef MENU_MAP
            map |= row.m_TargetMenu==MENUPAGE_MAP;
#endif
#ifdef EX_PHOTO_MODE
            photo |= row.m_Action==MENUACTION_PHOTO_MODE;
#endif
        }
        if(menu->layout(page==MENUPAGE_PAUSE_MENU,map,photo,entries)!=8){menu=nullptr;return;}
        memset(screen.m_aEntries,0,sizeof(screen.m_aEntries));
        if(m.m_nCurrOption<0 || m.m_nCurrOption>=8)m.m_nCurrOption=0;
        for(int i=0;i<8;i++){
            auto& row=screen.m_aEntries[i];
            row.m_SaveSlot=SAVESLOT_NONE;
            row.m_Action=MENUACTION_CHANGEMENU;
            const char* key="FET_OPT";
            switch(entries[i]){
            case HarborActions::Resume: key="FEM_RES";row.m_TargetMenu=MENUPAGE_NONE;row.m_Action=MENUACTION_RESUME;break;
            case HarborActions::Game: key="FEN_STA";row.m_TargetMenu=MENUPAGE_NEW_GAME;break;
            case HarborActions::Exit: key="FEM_QT";row.m_TargetMenu=MENUPAGE_EXIT;break;
            case HarborActions::Brief: key="FEP_BRI";row.m_TargetMenu=MENUPAGE_BRIEFS;break;
            case HarborActions::Stats: key="FEP_STA";row.m_TargetMenu=MENUPAGE_STATS;break;
            case HarborActions::Controls: key="FET_CTL";row.m_TargetMenu=MENUPAGE_CONTROLLER_PC;break;
            case HarborActions::Audio: key="FET_AUD";row.m_TargetMenu=MENUPAGE_SOUND_SETTINGS;row.m_Action=MENUACTION_LOADRADIO;break;
            case HarborActions::Display: key="FET_DIS";row.m_TargetMenu=MENUPAGE_DISPLAY_SETTINGS;break;
            case HarborActions::Language: key="FET_LAN";row.m_TargetMenu=MENUPAGE_LANGUAGE_SETTINGS;break;
            case HarborActions::Character: key="FET_PSU";row.m_TargetMenu=MENUPAGE_SKIN_SELECT;row.m_Action=MENUACTION_PLAYERSETUP;break;
#ifdef MENU_MAP
            case HarborActions::Map:key="FEG_MAP";row.m_TargetMenu=MENUPAGE_MAP;break;
#endif
#ifdef EX_PHOTO_MODE
            case HarborActions::Photo:key="FEM_PHT";row.m_TargetMenu=MENUPAGE_PHOTO_MODE;row.m_Action=MENUACTION_PHOTO_MODE;break;
#endif
            default:row.m_TargetMenu=MENUPAGE_OPTIONS;break;
            }
            strcpy(row.m_EntryName,key);
        }
    }
    ~Rows(){
        if(!menu)return;
        if(manager.m_nCurrScreen!=page){
            parent=page;
            child=manager.m_nCurrScreen;
            for(int i=0;i<8;i++)
                if(aScreens[page].m_aEntries[i].m_TargetMenu==child)selection=i;
        }
        aScreens[page]=saved;
    }
    void navigate(CMenuManager& m,bool& up,bool& down){
        if(!menu)return;
        auto* pad=CPad::GetPad(0);
        int dx=int(pad->GetRightJustDown() || pad->GetAnaloguePadRight() || pad->GetDPadRightJustDown())-
               int(pad->GetLeftJustDown() || pad->GetAnaloguePadLeft() || pad->GetDPadLeftJustDown());
        if(dx || up || down){
            m.m_nCurrOption=menu->move(m.m_nCurrOption,dx,int(down)-int(up));
            m.m_bShowMouse=false;
            up=down=false;
        }
    }
};
static bool backdrop(CMenuManager& m){
    auto* menu=api();
    if(!menu)return false;
    if(!root(m.m_nCurrScreen)){
        auto canvas=InterfaceHost::canvas();
        menu->paint(&canvas,!m.m_bGameNotLoaded,nullptr,-1,0,0);
    }
    return true;
}
static bool draw(CMenuManager& m){
    auto* menu=api();
    if(!menu || !root(m.m_nCurrScreen))return false;
    auto canvas=InterfaceHost::canvas();
    float s=InterfaceHost::scale();
    int hover=menu->paint(&canvas,m.m_nCurrScreen==MENUPAGE_PAUSE_MENU,entries,m.m_nCurrOption,
                          m.m_nMousePosX/s,m.m_nMousePosY/s);
    m.m_nHoverOption=hover>=0?HOVEROPTION_RANDOM_ITEM:HOVEROPTION_NOT_HOVERING;
    if(hover>=0){
        m.m_nOptionMouseHovering=hover;
        if(m.m_bShowMouse && (m.m_nMouseOldPosX!=m.m_nMousePosX || m.m_nMouseOldPosY!=m.m_nMousePosY))
            m.m_nCurrOption=hover;
    }
    CFont::SetCentreOff();CFont::SetRightJustifyOff();
    return true;
}
}
