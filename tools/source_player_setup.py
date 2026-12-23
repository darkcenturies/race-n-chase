"""Player Setup styling with the existing skin selection and preview lifecycle."""
import re

def patch_player_setup(source, style=True):
    source=source.replace('#include "Frontend.h"','#include "Frontend.h"\n#include "PlayerSetupLayout.h"',1)
    source=source.replace('#define MAX_VISIBLE_LIST_ROW 30','''#ifdef PS2_LIKE_MENU
#undef PLAYERSETUP_LIST_TOP
#undef PLAYERSETUP_LIST_BOTTOM
#undef PLAYERSETUP_LIST_LEFT
#undef PLAYERSETUP_LIST_RIGHT
#undef PLAYERSETUP_DATE_COLUMN_RIGHT
#undef PLAYERSETUP_SKIN_COLUMN_LEFT
#undef PLAYERSETUP_LIST_BODY_TOP
#define PLAYERSETUP_LIST_TOP gta2k::PlayerSetupLayout::ListTop
#define PLAYERSETUP_LIST_BOTTOM gta2k::PlayerSetupLayout::ListBottom
#define PLAYERSETUP_LIST_LEFT gta2k::PlayerSetupLayout::ListLeft
#define PLAYERSETUP_LIST_RIGHT gta2k::PlayerSetupLayout::ListRight
#define PLAYERSETUP_DATE_COLUMN_RIGHT gta2k::PlayerSetupLayout::DateRight
#define PLAYERSETUP_SKIN_COLUMN_LEFT gta2k::PlayerSetupLayout::SkinLeft
#define PLAYERSETUP_LIST_BODY_TOP gta2k::PlayerSetupLayout::BodyTop
#define MAX_VISIBLE_LIST_ROW (m_nCurrScreen==MENUPAGE_SKIN_SELECT?gta2k::PlayerSetupLayout::Rows:30)
#else
#define MAX_VISIBLE_LIST_ROW 30
#endif''')
    source=source.replace('#define SCROLLBAR_MAX_HEIGHT 263.0f', '#define SCROLLBAR_MAX_HEIGHT (m_nCurrScreen==MENUPAGE_SKIN_SELECT?gta2k::PlayerSetupLayout::ScrollHeight:263.0f)')
    marker='void\nCMenuManager::ProcessList(bool &goBack, bool &optionSelected)\n{'
    source=source.replace(marker,'''static int Gta2kSelectableSkinRow(tSkinInfo* head,int row,int count,int direction){
    return gta2k_skin::SelectableSkinRow(row,count,direction,[head](int index){
        auto skin=head;for(int i=0;skin&&i<index;++i)skin=skin->nextSkin;
        return skin?skin->skinNameOriginal:DEFAULT_SKIN_NAME;
    });
}
'''+marker+'''
    const int previousSkinRow=m_nSelectedListRow;
#ifdef PS2_LIKE_MENU
    if(m_nCurrScreen==MENUPAGE_SKIN_SELECT)m_nCurrExLayer=HOVEROPTION_LIST;
    // Gta2k Player Setup mouse routing: use current coordinates before
    // native ProcessList consumes the click; PS2 Draw has no PC hover pass.
    if(m_nCurrScreen==MENUPAGE_SKIN_SELECT&&(m_bShowMouse||CPad::GetPad(0)->GetLeftMouseJustDown())){
        if(CPad::GetPad(0)->GetLeftMouseJustDown())m_bShowMouse=true;
        const auto view=Gta2kFrontendViewport();
        const auto hit=gta2k::PlayerSetupMouseHit(view,m_nMousePosX,m_nMousePosY,
            m_nFirstVisibleRowOnList,m_nSkinsTotal);
        m_nHoverOption=HOVEROPTION_NOT_HOVERING;
        switch(hit.control){
        case gta2k::SkinMouseControl::Back:
            m_nHoverOption=HOVEROPTION_BACK;
            if(CPad::GetPad(0)->GetLeftMouseJustDown()){goBack=true;return;}
            break;
        case gta2k::SkinMouseControl::Row:
            m_nHoverOption=HOVEROPTION_LIST;
            if(CPad::GetPad(0)->GetLeftMouseJustDown()){
                auto skin=m_pSkinListHead.nextSkin;
                for(int i=0;skin&&i<hit.row;++i)skin=skin->nextSkin;
                if(skin&&gta2k_skin::SkinSelectable(skin->skinNameOriginal)){
                    m_nCurrExLayer=HOVEROPTION_LIST;
                    if(m_nSelectedListRow==hit.row){
                        strcpy(m_aSkinName,skin->skinNameOriginal);
                        strcpy(m_PrefsSkinFile,m_aSkinName);
                        CWorld::Players[0].SetPlayerSkin(m_PrefsSkinFile);
                        SaveSettings();DMAudio.PlayFrontEndSound(SOUND_FRONTEND_MENU_SETTING_CHANGE,0);
                    }else{
                        m_nSelectedListRow=hit.row;
                        strcpy(m_aSkinName,skin->skinNameOriginal);
                        CWorld::Players[0].SetPlayerSkin(m_aSkinName);
                        DMAudio.PlayFrontEndSound(SOUND_FRONTEND_MENU_NAVIGATION,0);
                    }
                }
                m_nHoverOption=HOVEROPTION_NOT_HOVERING;
                return; // also consume disabled rows without stale click state
            }
            break;
        case gta2k::SkinMouseControl::Up:m_nHoverOption=HOVEROPTION_OVER_SCROLL_UP;break;
        case gta2k::SkinMouseControl::Down:m_nHoverOption=HOVEROPTION_OVER_SCROLL_DOWN;break;
        case gta2k::SkinMouseControl::Track:
            if(m_nSkinsTotal>MAX_VISIBLE_LIST_ROW){
                const auto thumb=gta2k::PlayerSetupThumb(m_nFirstVisibleRowOnList,m_nSkinsTotal);
                const float middle=MENU_Y((thumb.top+thumb.bottom)*.5f);
                m_nHoverOption=m_nMousePosY<middle?HOVEROPTION_PAGEUP:HOVEROPTION_PAGEDOWN;
            }
            break;
        default:break;
        }
    }
    // End Gta2k Player Setup mouse routing.
#endif
''')
    source=source.replace('if (CPad::GetPad(0)->GetTabJustDown()) {','''if (CPad::GetPad(0)->GetTabJustDown()
#ifdef PS2_LIKE_MENU
        && m_nCurrScreen!=MENUPAGE_SKIN_SELECT // Removed footer controls have no keyboard focus.
#endif
    ) {''',1)
    marker='\n}\n// ------ Functions not in the game/inlined ends'
    source=source.replace(marker,'''
    if(m_nCurrScreen==MENUPAGE_SKIN_SELECT&&m_nSkinsTotal>0){
        m_nSelectedListRow=Gta2kSelectableSkinRow(m_pSkinListHead.nextSkin,m_nSelectedListRow,m_nSkinsTotal,
            m_nSelectedListRow<previousSkinRow?-1:1);
        if(m_nSelectedListRow<m_nFirstVisibleRowOnList)m_nFirstVisibleRowOnList=m_nSelectedListRow;
        if(m_nSelectedListRow>=m_nFirstVisibleRowOnList+MAX_VISIBLE_LIST_ROW)
            m_nFirstVisibleRowOnList=m_nSelectedListRow-MAX_VISIBLE_LIST_ROW+1;
        m_nScrollbarTopMargin=SCROLLBAR_MAX_HEIGHT/m_nSkinsTotal*m_nFirstVisibleRowOnList;
    }
'''+marker)
    source=source.replace('#include "common.h"','#include "common.h"\n#include "StockSkin.h"',1)
    source='#include <vector>\n'+source
    helper='''static const char* Gta2kSkinLabel(const char* name) {
    name=Gta2kResolveDefaultSkin(name);
    return gta2k_skin::SkinLabel(name);
}
static int Gta2kSkinOrder(const char* name) {
    return gta2k_skin::SkinOrder(name);
}
static void Gta2kSkinScroll(CSprite2d& sprite,bool down,bool pressed,const CRect& rect,const CRGBA& colour) {
    if(!Gta2kMenuSlideshowActive()) { sprite.Draw(rect,colour); return; }
    // The original 64px sprites contain padding. Solid buttons must use the
    // actual input rectangles, not that padded texture size.
    const float left=MENU_X_RIGHT_ALIGNED(PLAYERSETUP_LIST_RIGHT-2);
    const float right=MENU_X_RIGHT_ALIGNED(PLAYERSETUP_LIST_RIGHT-PLAYERSETUP_SCROLLBAR_WIDTH-2);
    const float top=down?SCREEN_SCALE_FROM_BOTTOM(PLAYERSETUP_LIST_BOTTOM+PLAYERSETUP_SCROLLBUTTON_HEIGHT+1):MENU_Y(PLAYERSETUP_LIST_TOP);
    const float bottom=down?SCREEN_SCALE_FROM_BOTTOM(PLAYERSETUP_LIST_BOTTOM):MENU_Y(PLAYERSETUP_LIST_BODY_TOP-3);
    CSprite2d::DrawRect(CRect(left,top,right,bottom),pressed?CRGBA(0,57,140,colour.a):CRGBA(255,255,255,colour.a));
    const float mid=(left+right)*.5f,half=(right-left)*.25f;
    const float tip=top+(bottom-top)*(down?.72f:.28f);
    const float base=top+(bottom-top)*(down?.28f:.72f);
    CSprite2d::Draw2DPolygon(mid-half,base,mid+half,base,mid,tip,mid,tip,pressed?CRGBA(255,255,255,colour.a):CRGBA(0,0,0,colour.a));
}
static void Gta2kSkinButton(float x,float y,wchar* text,bool right,bool selected,bool enabled,int alpha) {
    CFont::SetRightJustifyOff();
    if(right)CFont::SetRightJustifyOn();
    const float width=CFont::GetStringWidth(text,true);
    const float left=right?x-width:x;
    if(selected && enabled)CSprite2d::DrawRect(CRect(left-MENU_X(3),y,right?x+MENU_X(3):x+width+MENU_X(3),y+MENU_Y(23)),CRGBA(255,255,255,alpha));
    CFont::SetColor(!enabled?CRGBA(255,255,255,alpha/2):selected?CRGBA(0,0,0,alpha):CRGBA(255,255,255,alpha));
    CFont::SetDropShadowPosition(selected&&enabled?0:1);
    CFont::SetDropColor(CRGBA(0,0,0,alpha));
    CFont::PrintString(x,y,text);
    CFont::SetDropShadowPosition(0);
}
'''
    if not style:
        helper=helper[:helper.index('static void Gta2kSkinScroll')]
    marker='void\nCMenuManager::DrawPlayerSetupScreen()'
    if source.count(marker)!=1:raise ValueError('Pinned Player Setup differs')
    source=source.replace(marker,helper+'\n'+marker)
    start=source.index('CMenuManager::DrawPlayerSetupScreen()')
    end=source.index('\nint\nCMenuManager::FadeIn(',start)
    body=source[start:end]
    marker='\t\tm_pSelectedSkin->nextSkin = nil;\n\n\t\tWIN32_FIND_DATA FindFileData;'
    if body.count(marker)!=1:raise ValueError('Pinned default skin list differs')
    body=body.replace('new tSkinInfo;', 'new tSkinInfo{};')
    body=body.replace(marker,'''        m_pSelectedSkin->nextSkin=nil;
        for(const auto* skin:{GTA2K_ORIGINAL_SKIN,GTA2K_NOVY_SKIN,GTA2K_HQ_SKIN,GTA2K_PRISON_SKIN,GTA2K_BETA_SKIN,GTA2K_CATALINA_SKIN,GTA2K_CATALINA_ROBBER_SKIN,GTA2K_CATALINA_HQ_SKIN,GTA2K_CATALINA_BETA_SKIN}) {
            if(!Gta2kSkinAvailable(skin))continue;
            m_pSelectedSkin->nextSkin=new tSkinInfo{};
            m_pSelectedSkin=m_pSelectedSkin->nextSkin;
            m_pSelectedSkin->skinId=nextSkinId++;
            strcpy(m_pSelectedSkin->skinNameOriginal,skin);
            strcpy(m_pSelectedSkin->skinNameDisplayed,Gta2kSkinLabel(skin));
        }
        for(const auto& skin:gta2k_skin::ClassicSkins) {
            if(!gta2k_skin::SkinVisible(skin.key))continue;
            if(gta2k_skin::SkinSelectable(skin.key)&&!Gta2kSkinAvailable(skin.key))continue;
            m_pSelectedSkin->nextSkin=new tSkinInfo{};
            m_pSelectedSkin=m_pSelectedSkin->nextSkin;
            m_pSelectedSkin->skinId=nextSkinId++;
            strcpy(m_pSelectedSkin->skinNameOriginal,skin.key);
            strcpy(m_pSelectedSkin->skinNameDisplayed,Gta2kSkinLabel(skin.key));
        }
        for(const auto& skin:gta2k_skin::CatalinaOutfits) {
            if(!Gta2kSkinAvailable(skin.key))continue;
            m_pSelectedSkin->nextSkin=new tSkinInfo{};
            m_pSelectedSkin=m_pSelectedSkin->nextSkin;
            m_pSelectedSkin->skinId=nextSkinId++;
            strcpy(m_pSelectedSkin->skinNameOriginal,skin.key);
            strcpy(m_pSelectedSkin->skinNameDisplayed,Gta2kSkinLabel(skin.key));
        }
        for(const auto& skin:gta2k_skin::DevelopmentSkins) {
            if(!gta2k_skin::SkinVisible(skin.key))continue;
            if(!Gta2kSkinAvailable(skin.key))continue;
            m_pSelectedSkin->nextSkin=new tSkinInfo{};
            m_pSelectedSkin=m_pSelectedSkin->nextSkin;
            m_pSelectedSkin->skinId=nextSkinId++;
            strcpy(m_pSelectedSkin->skinNameOriginal,skin.key);
            strcpy(m_pSelectedSkin->skinNameDisplayed,Gta2kSkinLabel(skin.key));
        }

\t\tWIN32_FIND_DATA FindFileData;''')
    marker='\t\tfor (int i = 1; handle != INVALID_HANDLE_VALUE && i; i = FindNextFile(handle, &FindFileData)) {'
    if body.count(marker)!=1:raise ValueError('Pinned skin file enumeration differs')
    body=body.replace(marker,marker+'\n            if(!strcasecmp(FindFileData.cFileName,"player.bmp"))continue;')
    marker='\t\t\t// Drop extension'
    body=body.replace(marker,'''            if(Gta2kBuiltinSkin(m_pSelectedSkin->skinNameOriginal)) {
                strcpy(m_pSelectedSkin->skinNameDisplayed,Gta2kSkinLabel(m_pSelectedSkin->skinNameOriginal));
                continue;
            }
'''+marker)
    marker='\t\tOutputDebugString("Finished enumerating skin files.");'
    if body.count(marker)!=1:raise ValueError('Pinned skin enumeration end differs')
    body=body.replace(marker,'''        std::vector<tSkinInfo*> ordered;
        for(auto skin=m_pSkinListHead.nextSkin;skin;) {
            auto next=skin->nextSkin;
            if(!gta2k_skin::SkinVisible(skin->skinNameOriginal)){delete skin;skin=next;continue;}
            if(const auto* label=Gta2kSkinLabel(skin->skinNameOriginal))strcpy(skin->skinNameDisplayed,label);
            ordered.push_back(skin);
            skin=next;
        }
        std::stable_sort(ordered.begin(),ordered.end(),[](const tSkinInfo* a,const tSkinInfo* b){
            const int first=Gta2kSkinOrder(a->skinNameOriginal),second=Gta2kSkinOrder(b->skinNameOriginal);
            return first==second?strcasecmp(a->skinNameDisplayed,b->skinNameDisplayed)<0:first<second;
        });
        m_pSkinListHead.nextSkin=ordered.empty()?nil:ordered.front();
        m_nSkinsTotal=int(ordered.size());
        for(size_t i=0;i<ordered.size();++i){
            ordered[i]->skinId=int(i);
            ordered[i]->nextSkin=i+1<ordered.size()?ordered[i+1]:nil;
        }
        m_nSelectedListRow=Gta2kSelectableSkinRow(m_pSkinListHead.nextSkin,m_nSelectedListRow,m_nSkinsTotal,1);
        m_nFirstVisibleRowOnList=(std::max)(0,(std::min)(m_nFirstVisibleRowOnList,m_nSkinsTotal-MAX_VISIBLE_LIST_ROW));
        if(m_nSelectedListRow<m_nFirstVisibleRowOnList)m_nFirstVisibleRowOnList=m_nSelectedListRow;
        if(m_nSelectedListRow>=m_nFirstVisibleRowOnList+MAX_VISIBLE_LIST_ROW)
            m_nFirstVisibleRowOnList=m_nSelectedListRow-MAX_VISIBLE_LIST_ROW+1;
'''+marker)
    marker='\t\t\twchar unicodeTemp[80];'
    if body.count(marker)!=1:raise ValueError('Pinned skin name rendering differs')
    body=body.replace(marker,'''            // Names retain their group colour; reference focus has its own marker.
            const auto groupColour=gta2k_skin::SkinSelectable(m_pSelectedSkin->skinNameOriginal)?
                gta2k_skin::SkinColour(Gta2kResolveDefaultSkin(m_pSelectedSkin->skinNameOriginal)):gta2k_skin::GroupColour{105,105,105};
            if(orderInVisibles==m_nSelectedListRow-m_nFirstVisibleRowOnList)
                CSprite2d::DrawRect(CRect(MENU_X_LEFT_ALIGNED(PLAYERSETUP_LIST_LEFT),MENU_Y(rowStartY),
                    MENU_X_RIGHT_ALIGNED(PLAYERSETUP_LIST_RIGHT),MENU_Y(rowEndY)),CRGBA(0,0,0,FadeIn(100)));
            CFont::SetColor(CRGBA(groupColour.r,groupColour.g,groupColour.b,FadeIn(255)));
'''+marker)
    # File modification dates did not identify the applied or previewed model.
    # Use the existing column for explicit state without changing name colours.
    body=body.replace('TheText.Get("FES_DAT")','TheText.Get("FM_STAT")')
    begin=body.index('\t\t\t// If not "Default skin" option')
    date_end=body.index('\n\t\t\t++orderInVisibles;',begin)
    body=body[:begin]+'''            const auto skinState=gta2k_skin::SkinStatus(m_pSelectedSkin->skinNameOriginal,m_PrefsSkinFile,
                orderInVisibles==m_nSelectedListRow-m_nFirstVisibleRowOnList);
            if(skinState!=gta2k_skin::SkinRowState::None){
                const bool inUse=skinState==gta2k_skin::SkinRowState::InUse;
                CFont::SetColor(inUse?CRGBA(255,255,255,FadeIn(255)):CRGBA(210,210,210,FadeIn(255)));
                CFont::SetRightJustifyOn();
                CFont::PrintString(MENU_X_RIGHT_ALIGNED(PLAYERSETUP_DATE_COLUMN_RIGHT), MENU_Y(rowTextY), TheText.Get(inUse?"FM_USED":"FM_PREV"));
            }
'''+body[date_end:]
    # Use Skin below the list is the single apply control for every menu style.
    apply_start=body.index('\t\t// Big apply button\n')
    apply_end=body.index('\n\t}\n',apply_start)
    body=body[:apply_start]+body[apply_end:]
    marker='\t\t\tif (m_nMousePosX > MENU_X_LEFT_ALIGNED(PLAYERSETUP_LIST_LEFT)'
    body=body.replace(marker,'''            if(!gta2k_skin::SkinSelectable(m_pSelectedSkin->skinNameOriginal) &&
                m_nMousePosX>MENU_X_LEFT_ALIGNED(PLAYERSETUP_LIST_LEFT) && m_nMousePosX<MENU_X_RIGHT_ALIGNED(PLAYERSETUP_LIST_RIGHT) &&
                m_nMousePosY>=MENU_Y(rowStartY) && m_nMousePosY<MENU_Y(rowStartY+PLAYERSETUP_ROW_HEIGHT) &&
                m_nHoverOption==HOVEROPTION_SKIN)m_nHoverOption=HOVEROPTION_NOT_HOVERING;
'''+marker)
    body=body.replace('m_nMousePosY < MENU_Y(rowEndY)', 'm_nMousePosY < MENU_Y(rowStartY+PLAYERSETUP_ROW_HEIGHT)')
    body=body.replace('if (m_nMousePosX > MENU_X_LEFT_ALIGNED(PLAYERSETUP_LIST_LEFT)',
        'if (gta2k_skin::SkinSelectable(m_pSelectedSkin->skinNameOriginal) && m_nMousePosX > MENU_X_LEFT_ALIGNED(PLAYERSETUP_LIST_LEFT)')
    body=body.replace('if (orderInVisibles == m_nSelectedListRow - m_nFirstVisibleRowOnList)',
        'if (gta2k_skin::SkinSelectable(m_pSelectedSkin->skinNameOriginal) && orderInVisibles == m_nSelectedListRow - m_nFirstVisibleRowOnList)')
    body=body.replace('static int lastSelectedSkin = -1;','')
    body=body.replace('if (m_nSelectedListRow != lastSelectedSkin)', 'if (strcmp(m_aSkinName,m_pSelectedSkin->skinNameOriginal))')
    body=body.replace('lastSelectedSkin = m_nSelectedListRow;','')
    if style:
        marker='\t// Header (Skin - Date)\n'
        body=body.replace(marker,marker+'    if(Gta2kMenuSlideshowActive()) CFont::SetColor(CRGBA(255,255,255,FadeIn(255)));\n    else\n')
        marker='\t\t\t\tCFont::SetColor(CRGBA(255, 255, 255, FadeIn(255)));'
        if body.count(marker)!=1:raise ValueError('Pinned selected skin row differs')
        body=body.replace(marker,'''                if(Gta2kMenuSlideshowActive()) {
                        CSprite2d::DrawRect(CRect(MENU_X_LEFT_ALIGNED(PLAYERSETUP_LIST_LEFT),MENU_Y(rowStartY),
                            MENU_X_RIGHT_ALIGNED(PLAYERSETUP_LIST_RIGHT-PLAYERSETUP_SCROLLBAR_WIDTH-2),MENU_Y(rowEndY)),CRGBA(255,255,255,FadeIn(255)));
                        CFont::SetColor(CRGBA(0,0,0,FadeIn(255)));
                    } else CFont::SetColor(CRGBA(255,255,255,FadeIn(255)));''')
        body=body.replace('CFont::SetColor(CRGBA(255, 255, 155, FadeIn(255)));','CFont::SetColor(Gta2kMenuSlideshowActive()?CRGBA(255,255,255,FadeIn(255)):CRGBA(255,255,155,FadeIn(255)));')
        body=body.replace('CRGBA(100, 100, 66, FadeIn(205))','Gta2kMenuSlideshowActive()?CRGBA(0,0,0,FadeIn(205)):CRGBA(100,100,66,FadeIn(205))')
        for key in ('UPON','UPOFF','DOWNON','DOWNOFF'):
            old=f'm_aMenuSprites[MENUSPRITE_{key}].Draw('
            if body.count(old)!=2:raise ValueError('Pinned skin scroll buttons differ')
            body=body.replace(old,f'Gta2kSkinScroll(m_aMenuSprites[MENUSPRITE_{key}],{str(key.startswith("DOWN")).lower()},{str(key.endswith("ON")).lower()},')
        # Use Skin is already available below the list; don't obscure the preview.
        marker='\t// Back button\n'
        replacement='''    if(Gta2kMenuSlideshowActive()) {
            Gta2kSkinButton(MENU_X_RIGHT_ALIGNED(PLAYERSETUP_LIST_RIGHT-4),SCREEN_SCALE_FROM_BOTTOM(PLAYERSETUP_LIST_BOTTOM-6),
                TheText.Get("FEDS_TB"),true,m_nHoverOption==HOVEROPTION_BACK,true,FadeIn(255));
            Gta2kSkinButton(MENU_X_LEFT_ALIGNED(PLAYERSETUP_LIST_LEFT+1),SCREEN_SCALE_FROM_BOTTOM(PLAYERSETUP_LIST_BOTTOM-6),
                TheText.Get("FES_SET"),false,m_nHoverOption==HOVEROPTION_USESKIN,strcmp(m_aSkinName,m_PrefsSkinFile)!=0,FadeIn(255));
            return;
        }
    '''
        body=body.replace(marker,replacement+marker)
    begin=body.index('\t\t// Scrollbar background')
    finish=body.index('\t\tCPlayerSkin::RenderFrontendSkinEdit();',begin)
    native_scroll=body[begin:finish]
    body=body[:begin]+'''#ifdef PS2_LIKE_MENU
        // Shared track bounds and proportional travel: both ends reach the
        // arrow buttons, with the same horizontal inset on either side.
        using SkinLayout=gta2k::PlayerSetupLayout;
        const auto thumb=gta2k::PlayerSetupThumb(m_nFirstVisibleRowOnList,m_nSkinsTotal);
        const float trackLeft=std::round(MENU_X_LEFT_ALIGNED(SkinLayout::ScrollLeft));
        const float trackRight=std::round(MENU_X_LEFT_ALIGNED(SkinLayout::ScrollRight));
        const float top=std::round(MENU_Y(thumb.top)),bottom=std::round(MENU_Y(thumb.bottom));
        CSprite2d::DrawRect(CRect(trackLeft,MENU_Y(SkinLayout::ListTop),trackRight,
            MENU_Y(480-SkinLayout::ListBottom)),CRGBA(100,100,66,FadeIn(205)));
        CSprite2d::DrawRect(CRect(trackLeft+1,top,trackRight-1,bottom),
            CRGBA(SCROLLBAR_COLOR.r,SCROLLBAR_COLOR.g,SCROLLBAR_COLOR.b,FadeIn(255)));
        for(int down=0;down<2;++down){
            const float buttonTop=std::round(MENU_Y(down?SkinLayout::TrackBottom:SkinLayout::ListTop));
            const float buttonBottom=std::round(MENU_Y(down?480-SkinLayout::ListBottom:SkinLayout::TrackTop));
            const bool pressed=m_nHoverOption==(down?HOVEROPTION_CLICKED_SCROLL_DOWN:HOVEROPTION_CLICKED_SCROLL_UP);
            const auto fill=pressed?SELECTION_HIGHLIGHTBG_COLOR:SCROLLBAR_COLOR;
            CSprite2d::DrawRect(CRect(trackLeft,buttonTop,trackRight,buttonBottom),CRGBA(80,80,70,FadeIn(255)));
            CSprite2d::DrawRect(CRect(trackLeft+1,buttonTop+1,trackRight-1,buttonBottom-1),
                CRGBA(fill.r,fill.g,fill.b,FadeIn(255)));
            const float middle=(trackLeft+trackRight)*.5f,half=(trackRight-trackLeft)*.25f;
            const float tip=buttonTop+(buttonBottom-buttonTop)*(down?.72f:.28f);
            const float base=buttonTop+(buttonBottom-buttonTop)*(down?.28f:.72f);
            CSprite2d::Draw2DPolygon(middle-half,base,middle+half,base,middle,tip,middle,tip,
                CRGBA(HEADER_COLOR.r,HEADER_COLOR.g,HEADER_COLOR.b,FadeIn(255)));
        }
#else
'''+native_scroll+'''#endif
'''+body[finish:]
    # The PS2 page uses list confirmation and tabs/Escape, without footer buttons.
    footer=body.index('\t// Back button\n')
    body=body[:footer]+'#ifndef PS2_LIKE_MENU\n'+body[footer:body.rfind('\n}')]+ '\n#endif\n'+body[body.rfind('\n}'):]
    source=source[:start]+body+source[end:]
    marker='\tbool SkinFound = false;'
    if source.count(marker)!=1:raise ValueError('Pinned saved skin validation differs')
    source=source.replace(marker,'''    // Older builds exposed the identical loose stock atlas as a second row.
    if(!strcasecmp(m_PrefsSkinFile,"player"))strcpy(m_PrefsSkinFile,DEFAULT_SKIN_NAME);
    if(!strcasecmp(m_aSkinName,"player"))strcpy(m_aSkinName,DEFAULT_SKIN_NAME);
    if(!gta2k_skin::SkinSelectable(m_PrefsSkinFile))strcpy(m_PrefsSkinFile,DEFAULT_SKIN_NAME);
    if(!gta2k_skin::SkinSelectable(m_aSkinName))strcpy(m_aSkinName,DEFAULT_SKIN_NAME);
\tbool SkinFound = Gta2kBuiltinSkin(m_PrefsSkinFile) && Gta2kSkinAvailable(m_PrefsSkinFile);''')
    source=source.replace('strcpy(m_PrefsSkinFile, m_aSkinName);',
        'if(!gta2k_skin::SkinSelectable(m_aSkinName))return;\n\t\t\t\tstrcpy(m_PrefsSkinFile, m_aSkinName);')
    return source

def patch_skin_texture(source):
    source=source.replace('#include "common.h"','#include "common.h"\n#include "StockSkin.h"\n#include "PlayerPreview.h"',1)
    source=source.replace('#include "PlayerPreview.h"','#include "PlayerPreview.h"\n#include "Gta2kSettings.h"',1)
    source=source.replace('const RwV3d pos = { 1.35f, 0.35f, 7.725f };','''#ifdef PS2_LIKE_MENU
    const auto viewWindow=RwCameraGetViewWindow(Scene.camera);
    const auto placement=gta2k::PlacePlayerPreview({float(SCREEN_WIDTH),float(SCREEN_HEIGHT),Gta2kMenuAspectRatioConstraint},
        viewWindow->x,viewWindow->y,Gta2kPlayerPreviewBounds(gpPlayerClump));
    const RwV3d pos={placement.x,placement.y,placement.z};
#else
    const RwV3d pos = { 1.35f, 0.35f, 7.725f };
#endif''')
    old='\ttex = RwTextureRead(texName, NULL);'
    if source.count(old)!=1:raise ValueError('Pinned skin texture cache differs')
    source=source.replace(old,'''    // RwTextureRead manufactures a dummy for an absent name in librw. A skin
    // cache miss must load its BMP instead of accepting that empty raster.
    tex = RwTexDictionaryFindNamedTexture(CTxdStore::GetSlot(m_txdSlot)->texDict,texName);
    if(tex)tex->addRef();''')
    marker='\tif (tex != nil) return tex;'
    if source.count(marker)!=1:raise ValueError('Pinned skin texture return differs')
    source=source.replace(marker,marker+'''
    if(Gta2kBuiltinSkin(texName)) {
        tex=Gta2kLoadBuiltinSkin(texName);
        if(tex)RwTexDictionaryAddTexture(CTxdStore::GetSlot(m_txdSlot)->texDict,tex);
        return tex;
    }''')
    # The directory handle used for each preview was never closed.
    source=source.replace('\tCDirectory::DirectoryInfo info;','\tCDirectory::DirectoryInfo info;\n\toffset=size=0;')
    source=source.replace('\tdo {\n\t\tif (!CFileMgr::Read(file, (char*)&info, sizeof(CDirectory::DirectoryInfo)))\n\t\t\treturn;', '\tif(!file)return;\n\tdo {\n\t\tif (CFileMgr::Read(file,(char*)&info,sizeof(info))!=sizeof(info)) { CFileMgr::CloseFile(file); return; }')
    source=source.replace('\toffset = info.offset;','\tCFileMgr::CloseFile(file);\n\toffset = info.offset;')
    source=source.replace('\tFindPlayerDff(offset, size);','\tFindPlayerDff(offset,size);\n\tif(!size){if(streamWasAdded)CdStreamRemoveImages();return;}')
    source=source.replace('\tRpClumpForAllAtomics(gpPlayerClump,','\tif(gpPlayerClump)RpClumpForAllAtomics(gpPlayerClump,')
    source=source.replace('\tRpClumpDestroy(gpPlayerClump);','\tif(gpPlayerClump)RpClumpDestroy(gpPlayerClump);')
    source=source.replace('\tRwFrame *frame = RpClumpGetFrame(gpPlayerClump);','\tif(!gpPlayerClump)return;\n\tRwFrame *frame = RpClumpGetFrame(gpPlayerClump);')
    source=source.replace('\tSetAmbientColours(&AmbientColor);\n\tRpClumpRender(gpPlayerClump);','''    RwBool oldTest,oldWrite;
    RwRenderStateGet(rwRENDERSTATEZTESTENABLE,&oldTest);
    RwRenderStateGet(rwRENDERSTATEZWRITEENABLE,&oldWrite);
    // List rectangles also write near-plane depth. The frontend's 3D preview
    // needs a fresh depth buffer, while retaining the already drawn artwork.
    RwRGBA clear={0,0,0,0};RwCameraClear(Scene.camera,&clear,rwCAMERACLEARZ);
    RwRenderStateSet(rwRENDERSTATEZTESTENABLE,(void*)TRUE);
    RwRenderStateSet(rwRENDERSTATEZWRITEENABLE,(void*)TRUE);
\tSetAmbientColours(&AmbientColor);
\tRpClumpRender(gpPlayerClump);
    RwRenderStateSet(rwRENDERSTATEZTESTENABLE,(void*)oldTest);
    RwRenderStateSet(rwRENDERSTATEZWRITEENABLE,(void*)oldWrite);''')
    source=source.replace('RpClump *gpPlayerClump;','RpClump *gpPlayerClump;\nstatic bool gta2kSkinEditing=false;')
    source=source.replace('static uint32 LastFlash = 0;','static uint32 LastFlash = 0;\n    static uint32 lastIdleTime=0;')
    source=source.replace('\tRwFrameTransform(frame,', '''    const auto idleTime=CTimer::GetTimeInMillisecondsPauseMode();
    Gta2kUpdatePlayerPreview(gpPlayerClump,lastIdleTime?float(idleTime-lastIdleTime)*.001f:0);
    lastIdleTime=idleTime;
\tRwFrameTransform(frame,''')
    source=source.replace('\tLoadPlayerDff();\n\tif(gpPlayerClump)RpClumpForAllAtomics(gpPlayerClump, CClumpModelInfo::SetAtomicRendererCB, (void*)CVisibilityPlugins::RenderPlayerCB);','\tgta2kSkinEditing=true;')
    source=source.replace('\tCWorld::Players[0].LoadPlayerSkin();','\tCWorld::Players[0].LoadPlayerSkin();\n\tGta2kRefreshPlayerAppearance();')
    source=source.replace('\tif(gpPlayerClump)RpClumpDestroy(gpPlayerClump);','\tGta2kDestroyPlayerAppearance(gpPlayerClump);')
    source=source.replace('\tgpPlayerClump = NULL;','\tgpPlayerClump = NULL;\n\tgta2kSkinEditing=false;')
    source=source.replace('\tRwFrameUpdateObjects(frame);','''\tRwFrameUpdateObjects(frame);
#ifdef PED_SKIN
    if(IsClumpSkinned(gpPlayerClump)) {
        auto hierarchy=GetAnimHierarchyFromSkinClump(gpPlayerClump);
        if(hierarchy)RpHAnimHierarchyUpdateMatrices(hierarchy);
    }
#endif''')
    # Replace only after the complete matching model/texture pair is ready.
    source+='''\nbool Gta2kRefreshPlayerAppearance() {
    if(!gta2kSkinEditing)return true;
    auto replacement=Gta2kCreatePlayerAppearance(CWorld::Players[0].m_aSkinName,true);
    if(!replacement)return false;
    if(!Gta2kStartPlayerPreview(replacement)){Gta2kDestroyPlayerAppearance(replacement);return false;}
    Gta2kDestroyPlayerAppearance(gpPlayerClump);gpPlayerClump=replacement;
    return true;
}
'''
    return source

def patch_player_model(name,source):
    if name=='VisibilityPlugins.cpp':
        source=source.replace('#include "common.h"','#include "common.h"\n#include "StockSkin.h"',1)
        marker='CVisibilityPlugins::RenderPlayerCB(RpAtomic *atomic)\n{'
        if source.count(marker)!=1:raise ValueError('Pinned player render callback differs')
        source=source.replace(marker,marker+'''
    // Novy is a playable character, not a replacement for scripted Claude
    // cutscene models. Keep their native materials instead of painting his
    // atlas over Claude's separate cutscene head.
    auto texture=CWorld::Players[0].m_pSkinTexture;
    auto model=GetClumpModelInfo(RpAtomicGetClump(atomic));
    if(texture && Gta2kBuiltinSkin(RwTextureGetName(texture)) && model && strcmp(model->GetModelName(),"player")) {
        RENDERCALLBACK(atomic);return atomic;
    }
''')
    if name=='Ped.cpp':
        source=source.replace('#include "common.h"','#include "common.h"\n#include "StockSkin.h"',1)
        source=source.replace('#include "Pools.h"','#include "Pools.h"\n#include "PlayerInfo.h"\n#include "PlayerSkin.h"',1)
        marker='\tCEntity::SetModelIndex(mi);\n\tRpAnimBlendClumpInit(GetClump());'
        if source.count(marker)!=1:raise ValueError('Pinned player model initialization differs')
        source=source.replace(marker,'''\tCEntity::SetModelIndex(mi);
    if(mi==MI_PLAYER && !strcasecmp(CModelInfo::GetModelInfo(mi)->GetModelName(),"player"))
        Gta2kSetPlayerAppearance(this,CWorld::Players[0].m_aSkinName);
\tRpAnimBlendClumpInit(GetClump());''')
        # The shared hit-collision template belongs to the streamed base model,
        # which may be skinned even when this player's chosen model is rigid.
        source=source.replace('modelInfo->CreateHitColModelSkinned(GetClump());','modelInfo->CreateHitColModelSkinned(modelInfo->m_clump);')
    if name=='PlayerInfo.cpp':
        source=source.replace('#include "common.h"','#include "common.h"\n#include "StockSkin.h"',1)
        marker='\tLoadPlayerSkin();\n}'
        if source.count(marker)!=1:raise ValueError('Pinned skin application differs')
        source=source.replace('\tstrncpy(m_aSkinName, skin, 32);','''    if(!strcmp(m_aSkinName,skin) && m_pSkinTexture)return;
    char previous[32];strcpy(previous,m_aSkinName);
\tstrncpy(m_aSkinName,skin,31);m_aSkinName[31]=0;''',1)
        source=source.replace(marker,'''\tLoadPlayerSkin();
    const bool builtin=Gta2kBuiltinSkin(m_aSkinName);
    const bool preview=Gta2kRefreshPlayerAppearance();
    bool player=true;
    if(m_pPed && m_pPed->GetModelIndex()==MI_PLAYER)
        player=Gta2kSetPlayerAppearance(m_pPed,m_aSkinName);
    if(!preview || !player || !m_pSkinTexture || (builtin && strcmp(RwTextureGetName(m_pSkinTexture),m_aSkinName))) {
        strcpy(m_aSkinName,previous);LoadPlayerSkin();
        Gta2kRefreshPlayerAppearance();
        if(m_pPed && m_pPed->GetModelIndex()==MI_PLAYER)
            Gta2kSetPlayerAppearance(m_pPed,previous);
        debug("Player model could not be applied; retained the previous selection.\\n");
    }
}''')
    return source
