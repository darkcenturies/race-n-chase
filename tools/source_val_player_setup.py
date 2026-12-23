"""Keep native skin actions; route presentation and list policy through .val."""
from pathlib import Path
from tools.source_distances import one
ROOT=Path(__file__).resolve().parents[1]
def patch(files):
    for name in ('PlayerSetupHost.cpp','PlayerSetupHost.h','PlayerSetupService.h'):
        files['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    path='src/core/Frontend.cpp';s='#include "PlayerSetupHost.h"\n'+files[path].decode('utf8')
    s=one(s,'#define MAX_VISIBLE_LIST_ROW 30','#define MAX_VISIBLE_LIST_ROW Re3PlayerSetupRows()')
    s=one(s,'#define SCROLLBAR_MAX_HEIGHT 263.0f','#define SCROLLBAR_MAX_HEIGHT Re3PlayerSetupScrollHeight()')
    marker='CMenuManager::ProcessList(bool &goBack, bool &optionSelected)\n{'
    s=one(s,marker,marker+'\n    const int re3PreviousSkinRow=m_nSelectedListRow;\n    if(Re3PlayerSetupBeforeInput(*this,goBack))return;')
    s=one(s,'if (CPad::GetPad(0)->GetTabJustDown()) {','if (CPad::GetPad(0)->GetTabJustDown() && !Re3PlayerSetupActive()) {')
    marker='\n}\n// ------ Functions not in the game/inlined ends'
    s=one(s,marker,'\n    Re3PlayerSetupAfterInput(*this,re3PreviousSkinRow);'+marker)
    start=s.index('CMenuManager::DrawPlayerSetupScreen()');end=s.index('CMenuManager::FadeIn(',start);body=s[start:end]
    marker='\t\tm_bSkinsEnumerated = true;\n\t}'
    body=one(body,marker,marker+'\n    if(Re3PlayerSetupDraw(*this))return;')
    s=s[:start]+body+s[end:];files[path]=s.encode('utf8')
