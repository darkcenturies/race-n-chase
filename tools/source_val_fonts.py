"""Keep native font parsing/languages and route copied glyph work to .val policy."""
from pathlib import Path
import re
from tools.source_graphics_tweaks import one
ROOT=Path(__file__).resolve().parents[1]

def patch(files):
    for name in ('FontHost.cpp','FontHost.h','FontService.h'):
        files['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    path='src/renderer/Font.h';s=files[path].decode('utf8');s=one(s,'public:\n','public:\n    static bool ModMetrics(int16* values,bool exchange);\n    static bool ModIsLatin();\n');files[path]=s.encode('utf8')
    path='src/renderer/Font.cpp';s='#include "FontHost.h"\n#include <algorithm>\n'+files[path].decode('utf8')
    marker='\tSprite[2].SetTexture("font1", "font1_mask");'
    if s.count(marker)!=2:raise ValueError('Pinned initial/reloaded font bindings differ')
    init='''
#ifdef MORE_LANGUAGES
    if(LanguageSet==FONT_LANGSET_EFIGS)Re3InitialiseCampaignFonts(&Size[FONT_LANGSET_EFIGS][0]);
#else
    Re3InitialiseCampaignFonts(&Size[0]);
#endif
'''
    s=s.replace(marker,marker+init)
    start=s.index('CFont::ReloadFonts(');s=s[:start]+s[start:].replace('if(LanguageSet==FONT_LANGSET_EFIGS)Re3InitialiseCampaignFonts','if(set==FONT_LANGSET_EFIGS)Re3InitialiseCampaignFonts',1)
    s=one(s,'CFont::Shutdown(void)\n{','''CFont::Shutdown(void)
{
#ifdef MORE_LANGUAGES
    Re3ReleaseCampaignFonts(&Size[FONT_LANGSET_EFIGS][0]);
#else
    Re3ReleaseCampaignFonts(&Size[0]);
#endif
''')
    marker='CFont::PrintChar(float x, float y, wchar c)\n{';s=one(s,marker,marker+'\n    if(Re3DrawCampaignGlyph(x,y,c))return;')
    marker='CFont::SetScale(float x, float y)\n{';s=one(s,marker,marker+'\n    Re3ScaleCampaignFont(x,y);')
    marker='CFont::SetFontStyle(int16 style)\n{';s=one(s,marker,marker+'\n    style=Re3CampaignFontStyle(style);')
    for marker in ('CFont::PrintString(float xstart, float ystart, wchar *s)\n{','CFont::GetNumberLines(float xstart, float ystart, wchar *s)\n{'):
        s=one(s,marker,marker+'\n    Re3FontLineFit fit(xstart,s);')
    # A word wider than an empty line must still advance the native cursor.
    # Otherwise GetNumberLines repeatedly wraps the same tutorial word forever.
    start=s.index('CFont::GetNumberLines(float xstart, float ystart, wchar *s)')
    end=s.index('CFont::GetTextRect(',start)
    part=s[start:end]
    part=one(part,'if(x + GetStringWidth(s) > f){',
        'if(x + GetStringWidth(s) > f && x > (Details.centre || Details.rightJustify ? 0.0f : xstart)){')
    s=s[:start]+part+s[end:]
    s+='''
bool CFont::ModIsLatin(){
#ifdef MORE_LANGUAGES
    return LanguageSet==FONT_LANGSET_EFIGS;
#else
    return true;
#endif
}
bool CFont::ModMetrics(int16* values,bool exchange){
    if(!values)return false;
#ifdef MORE_LANGUAGES
    if(LanguageSet!=FONT_LANGSET_EFIGS)return false;
    auto* widths=&Size[FONT_LANGSET_EFIGS][0];
#else
    auto* widths=&Size[0];
#endif
    for(int style=0;style<3;++style)for(int i=0;i<193;++i){
        if(exchange)std::swap(widths[style][i],values[style*193+i]);
        else values[style*193+i]=widths[style][i];
    }return true;
}
'''
    files[path]=s.encode('utf8')
    path='src/core/Frontend.cpp';s='#include "FontHost.h"\n'+files[path].decode('utf8');marker='CMenuManager::DrawFrontEnd()\n{';s=one(s,marker,marker+'\n    Re3FontScope campaignMenuFont(RE3_FONT_MENU);');files[path]=s.encode('utf8')
    path='src/renderer/Hud.cpp';s='#include "FontHost.h"\n'+files[path].decode('utf8')
    # Reuse the existing upright subtitle face and its proportional metrics for
    # help. Keep that lease local so menus, titles and pager lettering retain
    # their own roles. No additional font or atlas generator is introduced.
    marker='if (m_HelpMessage[0]) {'
    s=one(s,marker,marker+'\n        Re3FontScope campaignHelpFont(RE3_FONT_HELP);')
    if s.count('if(!campaignHud){')!=2:raise ValueError('Pinned numeric HUD font scopes differ')
    s=s.replace('if(!campaignHud){','if(!campaignHud){\n            Re3FontScope campaignNumericFont(RE3_FONT_NUMERIC);')
    s,count=re.subn(r'(if \(m_BigMessage\[\d\]\[0\]\) \{)',r'\1\n            Re3FontScope campaignMessageFont(RE3_FONT_HUD);',s)
    if count!=4:raise ValueError('Pinned big-message scopes differ')
    for marker in ('if (!m_BigMessage[1][0] && m_BigMessage[4][0]) {','if (m_BigMessage[5][0] && OddJob2OffTimer <= 0.0f) {'):
        s=one(s,marker,marker+'\n        Re3FontScope campaignMessageFont(RE3_FONT_HUD);')
    s=s.replace('if (m_BigMessage[3][0]) {\n            Re3FontScope campaignMessageFont(RE3_FONT_HUD);','if (m_BigMessage[3][0]) {\n            Re3FontScope campaignMessageFont(RE3_FONT_NOTICE);')
    s=s.replace('if (!m_BigMessage[1][0] && m_BigMessage[4][0]) {\n        Re3FontScope campaignMessageFont(RE3_FONT_HUD);','if (!m_BigMessage[1][0] && m_BigMessage[4][0]) {\n        Re3FontScope campaignMessageFont(RE3_FONT_NOTICE);')
    s,count=re.subn(r'(if \(CTheScripts::IntroTextLines\[i\].m_Text\[0\][^\n]+\{)',r'\1\n                Re3FontScope campaignScriptFont(RE3_FONT_HUD);',s)
    if count!=1:raise ValueError('Pinned before-fade script text differs')
    marker="if (line.m_Text[0] != '\\0' && !line.m_bTextBeforeFade) {";s=one(s,marker,marker+'\n            Re3FontScope campaignScriptFont(RE3_FONT_HUD);')
    marker='if (m_Message[0] && !m_BigMessage[2][0] && (FrontEndMenuManager.m_PrefsShowSubtitles == 1 || !TheCamera.m_WideScreenOn)) {';s=one(s,marker,marker+'\n            Re3FontScope campaignSubtitleFont(RE3_FONT_SUBTITLE);')
    files[path]=s.encode('utf8')
