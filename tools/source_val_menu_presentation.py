"""Native menu actions retain their domains; the module owns copied presentation."""
from pathlib import Path
from tools.source_graphics_tweaks import one
ROOT=Path(__file__).resolve().parents[1]

def patch(files):
    for name in ('MenuPresentationHost.cpp','MenuPresentationHost.h','MenuScrollWindow.h'):
        files['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    path='src/core/Frontend.cpp'
    s='#include "MenuPresentationHost.h"\n#include "MenuScrollWindow.h"\n'+files[path].decode('utf8')
    marker='#define TIDY_UP_PBP // ProcessButtonPresses'
    colours={'LABEL_COLOR':'TEXT','MENUOPTION_COLOR':'TEXT','SELECTEDMENUOPTION_COLOR':'SELECTED','HEADER_COLOR':'HEADER','DARKMENUOPTION_COLOR':'DISABLED',
        'SLIDERON_COLOR':'SELECTED','SLIDEROFF_COLOR':'DISABLED','LIST_OPTION_COLOR':'TEXT','SCROLLBAR_COLOR':'ACCENT','TEXT_COLOR':'TEXT',
        'SELECTION_HIGHLIGHTBG_COLOR':'HIGHLIGHT','LIST_BACKGROUND_COLOR':'HIGHLIGHT','CONTSETUP_HIGHLIGHTBG_COLOR':'HIGHLIGHT','CONTSETUP_DISABLED_HIGHLIGHTBG_COLOR':'HIGHLIGHT'}
    s=one(s,marker,'\n'.join('#define '+key+' Re3CampaignMenuColour(RE3_MENU_'+role+','+key+')' for key,role in colours.items())+'\n'+marker)
    marker='#ifdef PS2_LIKE_MENU\n#define PAGE_NAME_X MENU_X_RIGHT_ALIGNED'
    s=one(s,marker,'''// Capture native scaling before replacing macros. Each argument is evaluated once.
static float Re3OriginalMenuX(float x){return MENU_X_LEFT_ALIGNED(x);}
static float Re3OriginalMenuRight(float x){return MENU_X_RIGHT_ALIGNED(x);}
static float Re3OriginalMenuSizeX(float x){return MENU_X(x);}
static float Re3OriginalMenuY(float y){return MENU_Y(y);}
#undef MENU_X_LEFT_ALIGNED
#undef MENU_X_RIGHT_ALIGNED
#undef MENU_X
#undef MENU_Y
#define MENU_X_LEFT_ALIGNED(x) (Re3CampaignMenuLayoutActive()?Re3CampaignMenuX(x):Re3OriginalMenuX(x))
#define MENU_X_RIGHT_ALIGNED(x) (Re3CampaignMenuLayoutActive()?Re3CampaignMenuX(640.f-(x)):Re3OriginalMenuRight(x))
#define MENU_X(x) (Re3CampaignMenuLayoutActive()?Re3CampaignMenuSizeX(x):Re3OriginalMenuSizeX(x))
#define MENU_Y(y) (Re3CampaignMenuLayoutActive()?Re3CampaignMenuY(y):Re3OriginalMenuY(y))
'''+marker)
    marker='\t\tlastActiveBarX = DisplaySlider('
    i=s.index('#define ProcessSlider');j=s.index('#define ProcessRadioIcon',i)
    section=s[i:j]
    section=one(section,marker,'\t\tif(Re3CampaignMenuSliderHover(*this,nextItemY,value,increaseAction,decreaseAction,i,itemsAreSelectable))break; \\\n'+marker)
    s=s[:i]+section+s[j:]
    # Keep the entire stock backdrop and fade path available without the module.
    a=s.rindex('CMenuManager::DrawFrontEndNormal()');b=s.index('\n}\n',a)
    section=s[a:b]
    section=one(section,'\tLoadSplash(nil);','\tif(!Re3CampaignMenuBackground(*this)){\n\tLoadSplash(nil);')
    marker='\tRwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERNEAREST);'
    section=one(section,marker,'\t}\n'+marker)
    section=one(section,'\t// Draw mouse','\tRe3CampaignMenuFrame(*this);\n\t// Draw mouse')
    s=s[:a]+section+s[b:]
    # The native renderer keeps action-value resolution, slots, confirmations,
    # radio selection and helper state. It passes labels/values by call only.
    a=s.index('CMenuManager::Draw()');b=s.index('\n}\n',a);section=s[a:b]
    # Back has a fixed footer position and must be submitted even when its
    # native action index falls outside the scrolling body window.
    marker='\tfor (int i = firstOption; i < firstOption + MAX_VISIBLE_OPTION && i < NUM_MENUROWS; ++i) {'
    section=one(section,marker,'''\tfor (int i = 0; i < NUM_MENUROWS; ++i) {
        if(!re3menu::RowVisible(i,firstOption,MAX_VISIBLE_OPTION,
            aScreens[m_nCurrScreen].m_aEntries[i].m_EntryName,campaignPresentation))continue;''')
    marker='\t\tif ((i == NUM_MENUROWS - 1 || aScreens[m_nCurrScreen].m_aEntries[i+1].m_EntryName[0] == \'\\0\') && strcmp(aScreens[m_nCurrScreen].m_aEntries[i].m_EntryName, "FEDS_TB") == 0)'
    section=one(section,marker,marker.replace('if ((', 'if (!campaignPresentation && (',1))
    section=one(section,'\tfloat nextYToUse = 40.0f;','''    Re3MenuLayout campaignLayout{};
    const bool campaignPresentation=Re3CampaignMenuLayout(campaignLayout);
    float nextYToUse=campaignPresentation?campaignLayout.body_top:40.f;
    if(campaignPresentation)m_nHoverOption=HOVEROPTION_NOT_HOVERING;''')
    section=one(section,"if (aScreens[m_nCurrScreen].m_ScreenName[0] != '\\0') {","if (!campaignPresentation && aScreens[m_nCurrScreen].m_ScreenName[0] != '\\0') {")
    start=section.index('#ifdef FIX_BUGS\n\t\t// Label is wrapped')
    end=section.index('\n#endif',start)+len('\n#endif')
    section=section[:start]+'''        if(campaignPresentation){nextYToUse+=Re3CampaignMenuMessage(*this,str)+campaignLayout.row_step;}else{
'''+section[start:end]+'\n        }'+section[end:]
    marker='\tfloat usableLineHeight = lineHeight * 0.9f;'
    section=one(section,marker,'''    if(campaignPresentation){
        columnWidth=0;headerHeight=0;lineHeight=int(campaignLayout.row_step);
        CFont::SetFontStyle(FONT_LOCALE(FONT_BANK));CFont::SetCentreOff();CFont::SetRightJustifyOff();CFont::SetJustifyOff();
        CFont::SetScale(MENU_X(campaignLayout.body_scale_x),MENU_Y(campaignLayout.body_scale_y));
    }
'''+marker)
    start=section.index('\t\t\tif (!foundTheHoveringItem) {')
    end=section.index('\n\t\t\tif (m_nPrefsAudio3DProviderIndex',start)
    section=section[:start]+'''            bool campaignDisabled=false;
#ifdef CUSTOM_FRONTEND_OPTIONS
            campaignDisabled=isOptionDisabled;
#endif
            if(!strcmp(aScreens[m_nCurrScreen].m_aEntries[i].m_EntryName,"FED_RES") && !m_bGameNotLoaded)campaignDisabled=true;
            const bool campaignRow=Re3CampaignMenuItem(*this,i,leftText,rightText,nextItemY,itemsAreSelectable,campaignDisabled);
            if(!campaignRow){
'''+section[start:end]+'\n            }'+section[end:]
    marker='nextYToUse += lineHeight * CFont::GetNumberLines(MENU_X_LEFT_ALIGNED(60.0f), MENU_Y(nextYToUse), leftText);'
    section=one(section,marker,'nextYToUse += campaignRow?lineHeight:lineHeight*CFont::GetNumberLines(MENU_X_LEFT_ALIGNED(60.f),MENU_Y(nextYToUse),leftText);')
    s=s[:a]+section+s[b:]
    # Tabless reference menus expose Back to keyboard navigation too. Retain
    # the upstream hidden-Back policy only for its original presentation.
    marker='if ((goUp || goDown) && m_nCurrScreen != MENUPAGE_MULTIPLAYER_FIND_GAME && strcmp(aScreens[m_nCurrScreen].m_aEntries[m_nCurrOption].m_EntryName, "FEDS_TB") == 0)'
    s=one(s,marker,marker.replace('if ((', 'if (!Re3CampaignMenuLayoutActive() && (',1))
    # Native specialised pages share the module title, not the old amber footer.
    needle='CFont::PrintString(PAGE_NAME_X(MENUHEADER_POS_X), SCREEN_SCALE_FROM_BOTTOM(MENUHEADER_POS_Y),'
    s=s.replace(needle,'if(!Re3CampaignMenuLayoutActive()) '+needle)
    files[path]=s.encode('utf8')
