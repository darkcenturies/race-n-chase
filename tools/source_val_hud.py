"""Connect copied HUD facts and canvas leases to the required campaign service."""
from pathlib import Path
import re
from tools.source_graphics_tweaks import one
ROOT=Path(__file__).resolve().parents[1]

def guard_missing_marker_entities(source):
    # Serialized blips can outlive the entity pool handle during a reload.
    # Leave the blip in place, but never dereference an absent entity.
    begin=source.index('void CRadar::Draw3dMarkers()')
    end=source.index('void CRadar::DrawBlips()',begin)
    part=source[begin:end]
    for pool in ('Vehicle','Object'):
        line=f'CEntity *entity = CPools::Get{pool}Pool()->GetAt(ms_RadarTrace[i].m_nEntityHandle);'
        part=one(part,line,line+'\n                if(!entity) break;')
    line='''				if (entity != nil) {
					if (((CPed*)entity)->InVehicle())
						entity = ((CPed * )entity)->m_pMyVehicle;
				}'''
    part=one(part,line,line+'\n                if(!entity) break;')
    return source[:begin]+part+source[end:]

def patch(files):
    files['src/extras/HudPanel.h']=(ROOT/'src/source/HudPanel.h').read_bytes()
    for name in ('HudService.h','HudHost.h','HudHost.cpp'):
        files['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    path='src/renderer/Hud.cpp'
    s='#include "HudHost.h"\n'+files[path].decode('utf8')
    s=one(s,'CHud::Shutdown()\n{','CHud::Shutdown()\n{\n    Re3HudRendererRelease();')
    s=one(s,'CHud::ReInitialise() {','CHud::ReInitialise() {\n    Re3HudReset();')
    money='\t\t/*\n\t\t\tDrawMoneyCounter\n\t\t*/'
    wanted='\t\t/*\n\t\t\tDrawWantedLevel\n\t\t*/'
    s=one(s,money,'''        Re3DrawCampaignNavigation();
        const bool campaignHud=Gta2kAlphaHudDrawStatus();
        wchar sPrint[16];wchar sPrintIcon[16];char sTemp[16];
        if(!campaignHud){
'''+money)
    s=one(s,'\t\twchar sPrint[16];\n\t\twchar sPrintIcon[16];\n\t\tchar sTemp[16];','')
    s=one(s,wanted,'        }\n'+wanted)
    start=s.index(wanted);end=s.index('\t\t/*\n\t\t\tDrawZoneName\n',start)
    s=s[:start]+'        if(!Gta2kWantedHeadsDraw()){\n'+s[start:end]+'        }\n'+s[end:]
    start=s.index('\t\t\tDrawClock\n');start=s.rfind('\t\t/*',0,start);end=s.index('\n\t\t/*',start+8)
    s=s[:start]+'        if(!campaignHud){\n'+s[start:end]+'\n        }\n'+s[end:]
    s=s.replace('CFont::SetColor(MONEY_COLOR);','CFont::SetColor(Re3HudAvailable()?Gta2kMoneyClockRGBA():MONEY_COLOR);').replace('CFont::SetColor(CLOCK_COLOR);','CFont::SetColor(Re3HudAvailable()?Gta2kMoneyClockRGBA():CLOCK_COLOR);')
    # Reference help uses pale text on a violet panel. Retain native message
    # timing, wrapping, key tokens and the non-campaign fallback.
    begin=s.index('if (m_HelpMessage[0])');end=s.index('for (int i = 0; i < ARRAY_SIZE(CTheScripts::IntroTextLines)',begin)
    help_text=s[begin:end]
    old='CFont::SetColor(CRGBA(175, 175, 175, 255));'
    if help_text.count(old)!=2:raise ValueError('Pinned help text colour differs')
    # Native ~h~ / ~w~ tokens supply white emphasis and restore this grey body.
    help_text=help_text.replace(old,'CFont::SetColor(CRGBA(175,175,175,255));')
    help_text=one(help_text,'CFont::SetBackgroundColor(CRGBA(0, 0, 0, fAlpha * 0.9f));','CFont::SetBackgroundColor(Re3HudAvailable()?Gta2kHelpPanelRGBA(fAlpha):CRGBA(0,0,0,fAlpha*.9f));')
    help_text=one(help_text,'CFont::SetBackgroundOn();','CFont::SetBackgroundOn();\n            if(Re3HudAvailable())CFont::SetDropShadowPosition(0);')
    help_text=help_text.replace('SCREEN_SCALE_X(0.52f)', 'SCREEN_SCALE_X((Re3HudAvailable()&&CFont::ModIsLatin())?0.65f:0.52f)')
    help_text=help_text.replace('SCREEN_SCALE_X(0.52f * 0.85f)', 'SCREEN_SCALE_X(((Re3HudAvailable()&&CFont::ModIsLatin())?0.65f:0.52f)*0.85f)')
    help_text=one(help_text,'SCREEN_SCALE_Y(28.0f) + SCREEN_SCALE_Y_FIX((150.0f - PagerXOffset) * 0.6f)', 'Gta2kWantedHelpTop(SCREEN_SCALE_Y(28.0f)) + SCREEN_SCALE_Y_FIX((150.0f - PagerXOffset) * 0.6f)')
    help_text=help_text.replace("SCREEN_SCALE_Y(1.1f)", "SCREEN_SCALE_Y((Re3HudAvailable()&&CFont::ModIsLatin())?1.15f:1.1f)")
    help_text=help_text.replace("SCREEN_SCALE_Y(1.1f * 0.85f)", "SCREEN_SCALE_Y(((Re3HudAvailable()&&CFont::ModIsLatin())?1.15f:1.1f)*0.85f)")
    s=s[:begin]+help_text+s[end:]
    # Mission titles have a separate stock gold colour and an independent
    # fade; match the configured HUD yellow while retaining that fade.
    begin=s.index('DrawMissionTitle');end=s.index('\n\t\telse {',begin)
    title=s[begin:end]
    old='CFont::SetColor(CRGBA(MISSIONTITLE_COLOR.r, MISSIONTITLE_COLOR.g, MISSIONTITLE_COLOR.b, BigMessageAlpha[1]));'
    if title.count(old)!=2:raise ValueError('Pinned mission title colour differs')
    new='CFont::SetColor(Re3HudAvailable()?CRGBA(Gta2kMoneyClockRGBA().r, Gta2kMoneyClockRGBA().g, Gta2kMoneyClockRGBA().b, BigMessageAlpha[1]):CRGBA(MISSIONTITLE_COLOR.r, MISSIONTITLE_COLOR.g, MISSIONTITLE_COLOR.b, BigMessageAlpha[1]));'
    s=s[:begin]+title.replace(old,new)+s[end:]
    old='''\t\t\tCRect rect(0.0f, 0.0f, SCREEN_SCALE_X(RADAR_WIDTH), SCREEN_SCALE_Y(RADAR_HEIGHT));
\t\t\trect.Translate(SCREEN_SCALE_X_FIX(RADAR_LEFT), SCREEN_SCALE_FROM_BOTTOM(RADAR_BOTTOM + RADAR_HEIGHT));'''
    s=one(s,old,'''            float l,t,w,h;const bool campaignRadar=Gta2kAlphaRadarBounds(l,t,w,h);
            CRect rect;
            if(campaignRadar)rect=CRect(l,t,l+w,t+h);
            else{rect=CRect(0,0,SCREEN_SCALE_X(RADAR_WIDTH),SCREEN_SCALE_Y(RADAR_HEIGHT));rect.Translate(SCREEN_SCALE_X_FIX(RADAR_LEFT),SCREEN_SCALE_FROM_BOTTOM(RADAR_BOTTOM+RADAR_HEIGHT));}''')
    grow_start=s.index('#ifdef PS2_HUD',s.index('const bool campaignRadar='));depth=0;grow_end=grow_start
    for line in s[grow_start:].splitlines(keepends=True):
        directive=line.strip()
        if directive.startswith(('#if ','#ifdef ','#ifndef ')):depth+=1
        elif directive=='#endif':depth-=1
        grow_end+=len(line)
        if depth==0:break
    grow=s[grow_start:grow_end];assert grow.count('rect.Grow(')==4
    s=s[:grow_start]+'if(!campaignRadar){\n'+grow+'\n}\n'+s[grow_end:]
    for value in ('27.0f','28.0f'):
        original='SCREEN_SCALE_Y('+value+')'
        # Restrict to the pager/help region; unrelated y coordinates retain native behavior.
        begin=s.index('\t\t\tDrawPager\n');end=s.index('\t\t\tDrawRadar\n',begin)
        segment=s[begin:end].replace(original,'Gta2kWantedHelpTop('+original+')');s=s[:begin]+segment+s[end:]
    for title,next_title,text,alpha,role in (('DrawZoneName','DrawVehicleName','m_ZoneToPrint','fZoneAlpha',2),('DrawVehicleName','DrawClock','m_pVehicleNameToPrint','fVehicleAlpha',1)):
        start=s.index(title);end=s.index(next_title,start);part=s[start:end]
        # Keep native fade/state ownership and use the original renderer if the
        # module cannot render this script/language. Include both shadow draws.
        a=part.index('CFont::SetJustifyOff();');needle='CFont::PrintString(SCREEN_SCALE_FROM_RIGHT(32.0f), SCREEN_SCALE_FROM_BOTTOM('+('ZONE_Y' if role==2 else 'VEHICLE_Y')+'), '+text+');';b=part.index(needle,a)+len(needle)
        part=part[:a]+'if(!Re3DrawCampaignLabel('+str(role)+','+text+',uint8('+alpha+'))){\n'+part[a:b]+'\n}\n'+part[b:]
        if role==2:
            part=part.replace('if (!m_Message[0])','if ((Re3HudAvailable() && FindPlayerVehicle()) || !m_Message[0])').replace('if (!m_Message[0] && !m_BigMessage[2][0])','if (((Re3HudAvailable() && FindPlayerVehicle()) || !m_Message[0]) && !m_BigMessage[2][0])')
        else:
            part=part.replace('if (!m_Message[0])','if (Re3HudAvailable() || !m_Message[0])').replace('if (!m_Message[0] && !m_BigMessage[2][0])','if ((Re3HudAvailable() || !m_Message[0]) && !m_BigMessage[2][0])')
        s=s[:start]+part+s[end:]
    s=one(s,'        if(!campaignHud){\n\t\t/*\n\t\t\tDrawClock','        Re3DrawCampaignDrivebyBanner();\n        if(!campaignHud){\n\t\t/*\n\t\t\tDrawClock')
    files[path]=s.encode('utf8')

    path='src/core/Radar.cpp';original=files[path].decode('utf8')
    from tools.source_alpha_hud import patch_alpha_hud
    s=patch_alpha_hud('Radar.cpp',original).replace('#include "AlphaHud.h"','#include "HudHost.h"')
    s=guard_missing_marker_entities(s)
    s=one(s,'Gta2kDrawRadarPlayerDot(out.x,out.y);','if(Re3HudAvailable())Gta2kDrawRadarPlayerDot(out.x,out.y);else DrawRotatingRadarSprite(&CentreSprite,out.x,out.y,angle,255);')
    s=one(s,'// North icon retired: the player uses a plain white dot.','if(!Re3HudAvailable())DrawRadarSprite(RADAR_SPRITE_NORTH,out.x,out.y,255);')
    # Keep the original outline without a campaign service.
    trace=s.index('void CRadar::ShowRadarTrace(');stop=s.index('void CRadar::Shutdown()',trace)
    start_original=original.index('void CRadar::ShowRadarTrace(');stop_original=original.index('void CRadar::Shutdown()',start_original)
    before,count=re.subn(r'(^[ \t]*)(CSprite2d::(?:DrawRect|Draw2DPolygon)\([^\n]+CRGBA\(0, 0, 0, alpha\)\);)',r'\1if(!Re3HudAvailable())\2',original[start_original:stop_original],flags=re.M)
    assert count==4
    s=s[:trace]+before+s[stop:]
    old='uint32 color = GetRadarTraceColour(ms_RadarTrace[blipId].m_nColor, ms_RadarTrace[blipId].m_bDim);'
    if s.count(old)!=5:raise ValueError('Pinned GPS colour domains differ')
    s=s.replace(old,'uint32 color = Gta2kObjectiveBlipColour(blipId, GetRadarTraceColour(ms_RadarTrace[blipId].m_nColor, ms_RadarTrace[blipId].m_bDim));')
    gps=s.index('void CRadar::DrawGPS()');s=s[:gps]+s[gps:].replace('Gta2kObjectiveBlipColour(blipId,','Gta2kMissionGpsBlipColour(blipId,')
    begin=s.index('void CRadar::DrawBlips()');end=s.index('void CRadar::DrawMap()',begin)
    body,count=re.subn(r'(for\s*\(int blipId = 0; blipId < NUMRADARBLIPS; blipId\+\+\)\s*\{)',r'\1\n            if(!Gta2kObjectiveBlipVisible(blipId))continue;',s[begin:end]);assert count==3;s=s[:begin]+body+s[end:]
    s=s.replace(', WaypointColor);',', Gta2kWaypointGpsRGBA(WaypointColor));')
    draw='RadarSprites[sprite]->Draw(CRect(x - SCREEN_SCALE_X(8.0f), y - SCREEN_SCALE_Y(8.0f), x + SCREEN_SCALE_X(8.0f), y + SCREEN_SCALE_Y(8.0f)), CRGBA(255, 255, 255, alpha));'
    s=one(s,draw,'if(sprite==RADAR_SPRITE_WAYPOINT)Gta2kDrawObjectiveWaypoint(*RadarSprites[sprite],CRect(x-SCREEN_SCALE_X(8.f),y-SCREEN_SCALE_Y(8.f),x+SCREEN_SCALE_X(8.f),y+SCREEN_SCALE_Y(8.f)),alpha);else '+draw)
    if s.count('C3dMarkers::PlaceMarker(')!=3:raise ValueError('Pinned entity marker domains differ')
    s=s.replace('C3dMarkers::PlaceMarker(', 'Gta2kPlaceEntityObjectiveMarker(').replace('C3dMarkers::PlaceMarkerSet(', 'Gta2kPlaceObjectiveMarkerSet(')
    s=s.replace('vertex.color = RWRGBALONG(color.r, color.g, color.b, color.a);','RwIm2DVertexSetIntRGBA(&vertex,color.r,color.g,color.b,color.a);')
    files[path]=s.encode('utf8')
    path='src/control/Script4.cpp';s='#include "HudHost.h"\n'+files[path].decode('utf8');assert s.count('C3dMarkers::PlaceMarkerSet(')==2;s=s.replace('C3dMarkers::PlaceMarkerSet(', 'Gta2kPlaceObjectiveMarkerSet(');files[path]=s.encode('utf8')
    path='src/audio/MusicManager.cpp';s='#include "HudHost.h"\n'+files[path].decode('utf8');marker='#ifdef EX_RADIO_ICONS // Draw radio icons in the game';s=one(s,marker,'        if(Re3DrawCampaignLabel(0,pCurrentStation,255))return;\n'+marker);files[path]=s.encode('utf8')
