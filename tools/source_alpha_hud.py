"""Replace Alpha campaign status rendering while retaining native radar/wanted UI."""
def patch_alpha_hud(name,s):
    if name=='MenuScreensCustom.cpp':
        marker='static const char* gta2kMusicChoices[]='
        if s.count(marker)!=1:raise ValueError('Pinned wanted-style menu names differ')
        s=s.replace(marker,'static const char* gta2kWantedChoices[]={"FM_STAR","FM_WHDS"};\n'+marker)
        marker='\t\tMENUACTION_BRIGHTNESS,'
        if s.count(marker)!=2:raise ValueError('Pinned display wanted-style rows differ: '+str(s.count(marker)))
        s=s.replace(marker,'        MENUACTION_CFO_SELECT,"FM_WSTY",{new CCFOSelect(&Gta2kWantedStyle,nil,nil,gta2kWantedChoices,2,false,Gta2kMenuChoiceChanged)},\n'+marker)
        return s
    if name=='MusicManager.cpp':
        s='#include "RadioHud.h"\n'+s
        marker='cMusicManager::DisplayRadioStationName()\n{'
        if s.count(marker)!=1:raise ValueError('Pinned radio capture boundary differs')
        s=s.replace(marker,marker+'\n#ifdef GTA2K_SOURCE_TESTING\n    if(std::getenv("GTA2K_TEST_PRESENTATION_HUD"))return; // Fixture supplies one controlled station label.\n#endif\n')
        old='''\t\t\tif(string == WideErrorString) {
\t\t\t\tpCurrentStation = nil;
\t\t\t\treturn;
\t\t\t}'''
        if s.count(old)!=1:raise ValueError('Pinned radio-off label fallback differs')
        s=s.replace(old,'''            if(string==WideErrorString){
                static wchar radioOffLabel[]={'N','o',' ','r','a','d','i','o',0};
                string=radioOffLabel;
            }''')
        begin=s.index('#ifdef EX_RADIO_ICONS // Draw radio icons in the game')
        end=s.index('#else',begin)
        s=s[:begin]+'''#ifdef EX_RADIO_ICONS // Draw radio icons in the game
        Gta2kRadioDraw(string,pRetune);
'''+s[end:]
        return s
    if name=='Radar.cpp':
        s='#include "AlphaHud.h"\n'+s
        from tools.source_graphics_tweaks import one
        s=one(s,'DrawRotatingRadarSprite(&CentreSprite, out.x, out.y, angle, 255);','Gta2kDrawRadarPlayerDot(out.x,out.y);')
        s=one(s,'DrawRadarSprite(RADAR_SPRITE_NORTH, out.x, out.y, 255);','// North icon retired: the player uses a plain white dot.')
        begin=s.index('void CRadar::ShowRadarTrace(');end=s.index('void CRadar::Shutdown()',begin)
        plain=s[begin:end]
        import re
        plain,count=re.subn(r'^\s*CSprite2d::(?:DrawRect|Draw2DPolygon)\([^\n]+CRGBA\(0, 0, 0, alpha\)\);','',plain,flags=re.M)
        if count!=4:raise ValueError('Pinned radar trace outlines differ: '+str(count))
        s=s[:begin]+plain+s[end:]
        s=one(s,'CSprite2d::SetVertices(numVertices, (float*)screenPoly, (float*)texCoords, CRGBA(255, 255, 255, 255));',
            'CSprite2d::SetVertices(numVertices, (float*)screenPoly, (float*)texCoords, CRGBA(255, 255, 255, Gta2kRadarMapAlpha()));')
        old='''#ifdef FIX_BUGS
\t\tout.x = (in.x + 1.0f) * 0.5f * SCREEN_SCALE_X(RADAR_WIDTH) + SCREEN_SCALE_X(RADAR_LEFT);
#else
\t\tout.x = (in.x + 1.0f) * 0.5f * SCREEN_SCALE_X(RADAR_WIDTH) + RADAR_LEFT;
#endif
\t\tout.y = (1.0f - in.y) * 0.5f * SCREEN_SCALE_Y(RADAR_HEIGHT) + SCREEN_SCALE_FROM_BOTTOM(RADAR_BOTTOM + RADAR_HEIGHT);'''
        new='''\tfloat alphaLeft,alphaTop,alphaWidth,alphaHeight;
\t\tif(Gta2kAlphaRadarBounds(alphaLeft,alphaTop,alphaWidth,alphaHeight)){
\t\t\tout.x=alphaLeft+(in.x+1.0f)*0.5f*alphaWidth;
\t\t\tout.y=alphaTop+(1.0f-in.y)*0.5f*alphaHeight;
\t\t}else{
#ifdef FIX_BUGS
\t\t\tout.x = (in.x + 1.0f) * 0.5f * SCREEN_SCALE_X(RADAR_WIDTH) + SCREEN_SCALE_X(RADAR_LEFT);
#else
\t\t\tout.x = (in.x + 1.0f) * 0.5f * SCREEN_SCALE_X(RADAR_WIDTH) + RADAR_LEFT;
#endif
\t\t\tout.y = (1.0f - in.y) * 0.5f * SCREEN_SCALE_Y(RADAR_HEIGHT) + SCREEN_SCALE_FROM_BOTTOM(RADAR_BOTTOM + RADAR_HEIGHT);
\t\t}'''
        if s.count(old)!=1:raise ValueError('Pinned radar transform differs')
        s=s.replace(old,new)
        marker='\tDrawRadarSection(x - 1, y - 1);'
        if s.count(marker)!=1:raise ValueError('Pinned radar background insertion differs')
        s=s.replace(marker,'\tGta2kAlphaRadarBackground();\n'+marker)
        marker='RwRenderStateSet(rwRENDERSTATETEXTURERASTER, RwTextureGetRaster(texture));'
        if s.count(marker)!=1:raise ValueError('Pinned radar tile raster differs')
        s=s.replace(marker,'RwRenderStateSet(rwRENDERSTATETEXTURERASTER, Gta2kAlphaRadarRaster(texture,x + RADAR_NUM_TILES * y));')
        marker='\tCVector2D out[8];\n\tCVector2D in;'
        if s.count(marker)!=1:raise ValueError('Pinned radar mask insertion differs')
        s=s.replace(marker,'\tif(Gta2kAlphaRadarMask())return;\n'+marker)
        return s
    if name!='Hud.cpp':return s
    s='#include "WantedHeads.h"\n#include "AlphaHud.h"\n#include "ObjectiveArrow.h"\n#include "ObjectiveDisplay.h"\n'+s
    s=s.replace('CFont::SetColor(MONEY_COLOR);','CFont::SetColor(Gta2kMoneyClockRGBA());')
    s=s.replace('CFont::SetColor(CLOCK_COLOR);','CFont::SetColor(Gta2kMoneyClockRGBA());')
    old='''\t\t\tCRect rect(0.0f, 0.0f, SCREEN_SCALE_X(RADAR_WIDTH), SCREEN_SCALE_Y(RADAR_HEIGHT));
\t\t\trect.Translate(SCREEN_SCALE_X_FIX(RADAR_LEFT), SCREEN_SCALE_FROM_BOTTOM(RADAR_BOTTOM + RADAR_HEIGHT));'''
    new='''\t\t\tfloat alphaLeft,alphaTop,alphaWidth,alphaHeight;
\t\t\tconst bool alphaRadar=Gta2kAlphaRadarBounds(alphaLeft,alphaTop,alphaWidth,alphaHeight);
\t\t\tCRect rect;
\t\t\tif(alphaRadar)rect=CRect(alphaLeft,alphaTop,alphaLeft+alphaWidth,alphaTop+alphaHeight);
\t\t\telse{rect=CRect(0.0f,0.0f,SCREEN_SCALE_X(RADAR_WIDTH),SCREEN_SCALE_Y(RADAR_HEIGHT));rect.Translate(SCREEN_SCALE_X_FIX(RADAR_LEFT),SCREEN_SCALE_FROM_BOTTOM(RADAR_BOTTOM+RADAR_HEIGHT));}'''
    if s.count(old)!=1:raise ValueError('Pinned radar disc bounds differ')
    s=s.replace(old,new)
    grow='''#ifdef PS2_HUD
	#ifdef FIX_BUGS
\t\t\trect.Grow(SCREEN_SCALE_X(2.0f), SCREEN_SCALE_X(4.0f), SCREEN_SCALE_Y(2.0f), SCREEN_SCALE_Y(4.0f));
	#else
\t\t\trect.Grow(2.0f, 4.0f);
	#endif
#else
	#ifdef FIX_BUGS
\t\t\trect.Grow(SCREEN_SCALE_X(4.0f), SCREEN_SCALE_X(4.0f), SCREEN_SCALE_Y(4.0f), SCREEN_SCALE_Y(4.0f));
	#else
\t\t\trect.Grow(4.0f);
	#endif
#endif'''
    if s.count(grow)!=1:raise ValueError('Pinned radar-disc grow block differs')
    s=s.replace(grow,'''if(!alphaRadar){
'''+grow+'''
\t\t\t}''')
    marker='\t\t/*\n\t\t\tDrawMoneyCounter\n\t\t*/'
    if s.count(marker)!=1:raise ValueError('Pinned money block differs')
    # Declarations are outside the branch: later native wanted/clock/pager use them.
    s=s.replace(marker,'''        Gta2kDrawObjectiveArrow();
        const bool gta2kAlphaHud=Gta2kAlphaHudDrawStatus();
        wchar sPrint[16];wchar sPrintIcon[16];char sTemp[16];
        if(!gta2kAlphaHud){
'''+marker,1)
    s=s.replace('\t\twchar sPrint[16];\n\t\twchar sPrintIcon[16];\n\t\tchar sTemp[16];','',1)
    marker='\t\t/*\n\t\t\tDrawWantedLevel\n\t\t*/'
    if s.count(marker)!=1:raise ValueError('Pinned wanted block differs')
    s=s.replace(marker,'        } // Alpha HUD owns money, ammo, weapon, health and armour.\n'+marker,1)
    begin=s.index(marker);end=s.index('\t\t/*\n\t\t\tDrawZoneName\n',begin)
    s=s[:begin]+'        if(!Gta2kWantedHeadsDraw() && (!gta2kAlphaHud || FindPlayerPed()->m_pWanted->GetWantedLevel()>0)){\n'+s[begin:end]+'        }\n'+s[end:]
    begin=s.index('\t\t\tDrawClock\n');begin=s.rfind('\t\t/*',0,begin)
    end=s.index('\n\t\t/*',begin+8)
    s=s[:begin]+'        if(!gta2kAlphaHud){\n'+s[begin:end]+'\n        }\n'+s[end:]
    marker='CHud::Shutdown()\n{'
    old='SCREEN_SCALE_Y(28.0f) + SCREEN_SCALE_Y_FIX((150.0f - PagerXOffset) * 0.6f)'
    if s.count(old)!=1:raise ValueError('Pinned help box wanted clearance differs')
    s=s.replace(old,'Gta2kWantedHelpTop(SCREEN_SCALE_Y(28.0f)) + SCREEN_SCALE_Y_FIX((150.0f - PagerXOffset) * 0.6f)')
    begin=s.index('\t\t\tDrawPager\n');end=s.index('\t\t\tDrawRadar\n',begin)
    pager=s[begin:end]
    pager=pager.replace('SCREEN_SCALE_Y(27.0f)','Gta2kWantedHelpTop(SCREEN_SCALE_Y(27.0f))')
    pager=pager.replace('SCREEN_SCALE_Y(54.0f)','Gta2kWantedHelpTop(SCREEN_SCALE_Y(27.0f)) + SCREEN_SCALE_Y(27.0f)')
    marker='\t\t\tconst bool pagerLCD='
    if pager.count(marker)!=1:raise ValueError('Pinned pager bounds differ')
    pager=pager.replace(marker,'''            Gta2kHudDebugRole("Pager");
            Gta2kHudDebugRect("Pager",SCREEN_SCALE_X(26.f)-SCREEN_SCALE_X_FIX(PagerXOffset),Gta2kWantedHelpTop(SCREEN_SCALE_Y(27.f)),
                SCREEN_SCALE_X(186.f)-SCREEN_SCALE_X_FIX(PagerXOffset),Gta2kWantedHelpTop(SCREEN_SCALE_Y(27.f))+SCREEN_SCALE_Y(80.f));
'''+marker)
    s=s[:begin]+pager+s[end:]
    marker='CHud::Shutdown()\n{'
    if s.count(marker)!=1:raise ValueError('Pinned HUD shutdown differs')
    s=s.replace(marker,marker+'\n    Gta2kWantedHeadsShutdown();\n    Gta2kHudPresentationShutdown();\n    Gta2kAlphaHudShutdown();')
    marker='CHud::ReInitialise() {'
    if s.count(marker)!=1:raise ValueError('Pinned HUD restart differs')
    s=s.replace(marker,marker+'\n    Gta2kWantedHeadsReset();')
    return s
