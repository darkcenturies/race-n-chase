"""Story-specific staging in the assembled III campaign. Preserve the service ABI."""
from pathlib import Path


def bind_story_cameras(edit):
    host = 'extras/DarkelMissionHost.cpp'
    jobs = 'extras/collection-darkel/val/DarkelMissionModule.cpp'
    anchor = 'const Re3DarkelMissionHost* Re3DarkelMissionNative(){return &host;}'
    edit(host, anchor, anchor + '\n' + Path(__file__).with_name('BetaDarkelShots.inc').read_text())
    edit(jobs, '#include <vector>', '''#include <vector>
extern bool BetaDarkelStory();
extern void BetaEndShot();
extern bool BetaShotActive();
extern bool BetaHoldShot(uint32_t);
extern void BetaStartShot(int,Re3DarkelPoint,uint32_t);''')
    # Reuse the installed PC van sequence. Story keeps its own tunnel,
    # inventory lease, outcome and save flags. Other editions keep their jobs.
    edit(host, anchor, anchor + '\n' + Path(__file__).with_name('BetaVanJob.inc').read_text())
    edit(jobs, '#include <vector>', '''#include <vector>
extern bool BetaVanBegin();
extern int BetaVanTick(uint32_t);
extern void BetaVanEnd();''')

    # A zero search radius keeps the van on its mark. Retain the host's full
    # footprint and occupied-space tests. The tunnel ceiling is at 21.29.
    edit(host, 'c->SetHeading(HALFPI);c->PlaceOnRoadProperly();',
         '''const bool tunnel = CollectionFeatures::StoryDarkel() && model == MI_MRWHOOP && p->spiral_radius == 0;
  c->SetHeading(tunnel ? PI : HALFPI);
  c->PlaceOnRoadProperly();''')
    edit(jobs, ''' if(!Road(h,at,.5f))return false;
 constexpr Re3DarkelPlacement placement{6,6,4,.8f,12,121,.6f,.35f,.85f,.4f};''',
         ''' const bool tunnel = BetaDarkelStory() && role == RE3_DM_ICECREAM;
 if(!tunnel && !Road(h,at,.5f))return false;
 const Re3DarkelPlacement placement = tunnel
     ? Re3DarkelPlacement{2,3,1.25f,.8f,0,2,.6f,.35f,.85f,.4f}
     : Re3DarkelPlacement{6,6,4,.8f,12,121,.6f,.35f,.85f,.4f};''')
    # Don't stream a distant road under Claude while handing off the camera.
    # Both locations are sampled on the active Beta Portland grid.
    anchor = 'if(selected==0){s.destination={935,-690,16};ready=Road(*h,s.destination,.5f) &&'
    edit(jobs, anchor, '''if(selected==0){
  s.destination = BetaDarkelStory() ? Point{900.77f,-690,14.783f} : Point{935,-690,16};
  ready=(BetaDarkelStory() || Road(*h,s.destination,.5f)) &&''')
    anchor = 'else if(selected==1){Point at{1381,-382,15};'
    edit(jobs, anchor, '''else if(selected==1 && BetaDarkelStory()){
  s.destination={1219.6875f,-1137.1875f,11.82f};
  ready=false;
  for(float y : {-378.f,-387.f,-396.f}){
   if(CarSpawn(*h,RE3_DM_ICECREAM,{1320.22f,y,15.244f},true)){ready=true;break;}
   if(!s.cars.empty())break; // creation succeeded but the blip failed
  }
  if(!ready){Finish(*h,false,"There's no room for the van in the tunnel.");return 0;}
 }
 ''' + anchor)
    # FONT_HEADING uses upright capitals and slanted lowercase glyphs.
    # Match the original GXT titles without changing menu or save labels.
    edit(jobs, 'h->message(h->user,RE3_DM_BIG_MESSAGE,names[selected],15000,1);',
         '''const char* title=names[selected];
 if(BetaDarkelStory() && selected==1)title="I SCREAM, YOU SCREAM";
 if(BetaDarkelStory() && selected==0)title="BAD BUSINESS";
 h->message(h->user,RE3_DM_BIG_MESSAGE,title,15000,1);''')
    edit(jobs, 's.phase=(selected==0 || selected==2)?12:1;', '''s.phase=(selected==0 || selected==2)?12:1;
 if(BetaDarkelStory()){
  Re3DarkelCar van{};
  if(selected==1 && Vehicle(*h,0,van))BetaStartShot(selected,van.position,f.now);
  if(selected==0)BetaStartShot(selected,f.player.position,f.now);
 }
 ''')
    for anchor in ('const int finished=s.job;', 'void Emergency(const Host*h)noexcept{'):
        edit(jobs, anchor, ('BetaEndShot();' + anchor if anchor.startswith('const') else anchor + 'BetaEndShot();'))
    # DIAB2 owns its HUD. Do not query Crowd or draw the prototype timer.
    edit(jobs, 'if(s.job<0 || (s.job==0 && s.phase!=12)',
         'if(s.job<0 || BetaShotActive() || (s.job==1 && BetaDarkelStory()) || (s.job==0 && s.phase!=12)')
    edit(jobs, 'if(s.job==1 && s.phase==3 && Crowd(*h)==4',
         'if(s.job==1 && !BetaDarkelStory() && s.phase==3 && Crowd(*h)==4')
    edit(jobs, 'if(s.job>=0){\n  ClearBlip(*h,s.contact);', '''if(s.job>=0){
  if(BetaShotActive()){
   s.started=now;
   if(Controllable(f) && (f.flags&RE3_DM_PLAYING) && !(f.flags&RE3_DM_SCRIPT) && BetaHoldShot(now))return;
   BetaEndShot();
  }
  ClearBlip(*h,s.contact);''')
    edit(jobs, 'auto& van=s.cars[0];', '''auto& van=s.cars[0];
   Re3DarkelCar current{};
   if(s.phase==2 && Vehicle(*h,0,current) && Distance(current.position,s.destination)>=7){
    s.phase=1;
    s.lureStarted=0;
   }''')
    edit(jobs, 'const auto styled="~g~"+text;', 'const auto styled=(BetaDarkelStory()?"~w~":"~g~")+text;')
    for old, new in (
        ('Go pick up the ice cream van.', 'Get in the ~b~ice cream van~w~.'),
        ('Take the van down to Atlantic Quays.', 'Park the van in the ~b~yard at Atlantic Quays~w~.'),
        ('Give them a little music. Sound the chimes.', 'Play the ice cream chimes.'),
        ('Head over to Chinatown.', 'Head over to ~b~Chinatown~w~.'),
        ('You did not reach the job. Return to Darkel to retry.', "You're too late!"),
    ):
        edit(jobs, '"' + old + '"', '"' + new + '"')

    edit(jobs, 'BetaEndShot();const int finished=s.job;', 'BetaVanEnd();BetaEndShot();const int finished=s.job;')
    edit(jobs, 'void Emergency(const Host*h)noexcept{BetaEndShot();',
         'void Emergency(const Host*h)noexcept{BetaVanEnd();BetaEndShot();')
    edit(jobs, 'if(s.job==1 && !s.cars.empty()){', '''if(s.job==1 && BetaDarkelStory()){
   if(s.cars.empty()){Finish(*h,false,"You wrecked the van!");return;}
   if(!f.player.token.identity || (f.player.flags&RE3_DARKEL_DEAD) || !(f.flags&RE3_DM_PLAYING) ||
      (f.flags&RE3_DM_SCRIPT)){Finish(*h,false,"You blew it!");return;}
   auto& van=s.cars[0];
   if(s.phase==1 && Same(f.vehicle,van.token)){
    ClearObjective(*h);
    ClearBlip(*h,van.blip);
    if(!BetaVanBegin()){Finish(*h,false,"The van job is unavailable.");return;}
    s.phase=5;
   }
   if(s.phase==5){
    const int result=BetaVanTick(now);
    if(result)Finish(*h,result>0,result>0?"":"You blew it!");
    return;
   }
   Re3DarkelCar current{};
   if(!Vehicle(*h,0,current) || (current.flags&RE3_DM_WRECKED)){
    Finish(*h,false,"You wrecked the van!");return;
   }
   Objective(*h,"Get in the ~b~ice cream van~w~.");
   return;
  }
  if(s.job==1 && !s.cars.empty()){''')
    edit(host, 'else if(auto*c=Vehicle(t)){if(FindPlayerVehicle()==c){',
         '''else if(auto*c=Vehicle(t)){
  if(CollectionFeatures::StoryDarkel() && c->GetModelIndex()==MI_MRWHOOP && c->GetStatus()==STATUS_WRECKED)
   CTheScripts::CleanUpThisVehicle(c);
  else if(FindPlayerVehicle()==c){''')
    edit(host, 'if(operation==RE3_DM_RESULT){CMessages::AddBigMessage(TheText.Get(text),duration,style);return;}',
         '''if(operation==RE3_DM_RESULT){
  auto* line=TheText.Get(text);
  if(CollectionFeatures::StoryDarkel() && !std::strcmp(text,"M_PASS")){
   static wchar title[128];
   size_t i=0;
   while(i<127 && line[i] && line[i]!='$' && !(line[i]=='~' && line[i+1]=='1')){title[i]=line[i];++i;}
   while(i && title[i-1]==' ')--i;
   title[i]=0;
   line=title;
  }
  CMessages::AddBigMessage(line,duration,style);return;
 }''')
