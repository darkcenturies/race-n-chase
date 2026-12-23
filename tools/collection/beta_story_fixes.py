"""Narrow changes to the assembled re3 host. Keep campaign save data intact."""


def bind_story_fixes(edit):
    # CStreaming stores the script label first. Only the DFF/TXD search and
    # loose-file lookup follow the selected ordinary outfit.
    anchor = 'bool found = ms_pExtraObjectsDir->FindItem(modelName, pos, size);'
    edit('core/Streaming.cpp', anchor,
         'modelName = CollectionFeatures::PlayerOutfit(modelName);\n\t' + anchor)
    edit('control/Script4.cpp', 're3OpeningDress=!strncmp(name,"playerp",KEY_LENGTH_IN_SCRIPT)?1:',
         're3OpeningDress=!strncmp(name,"playerp",KEY_LENGTH_IN_SCRIPT)?'
         '(CollectionFeatures::KeepPlayerOutfit()?0:1):')
    edit('extras/AppearanceHost.cpp', 'else if(ScenePlan(RE3_APPEARANCE_SCENE_PLAYER,model->GetModelName(),skin,plan))',
         'else if(ScenePlan(RE3_APPEARANCE_SCENE_PLAYER,CollectionFeatures::PlayerOutfit(model->GetModelName()),skin,plan))')

    host = 'extras/DarkelMissionHost.cpp'
    edit(host, 'if(t){auto*c=Vehicle(t);return c?CRadar::SetEntityBlip(BLIP_CAR,t->reference,RADAR_TRACE_YELLOW,BLIP_DISPLAY_BOTH):-1;}',
         '''if(t){
  auto*c=Vehicle(t);
  const int id=c?CRadar::SetEntityBlip(BLIP_CAR,t->reference,RADAR_TRACE_YELLOW,BLIP_DISPLAY_BOTH):-1;
  if(id>=0 && CollectionFeatures::StoryDarkel())CRadar::ChangeBlipScale(id,3);
  return id;
 }''')
    edit(host, 'if(contact && id>=0)CRadar::SetBlipSprite(id,RADAR_SPRITE_DARKEL);return id;',
         '''if(contact && id>=0)CRadar::SetBlipSprite(id,RADAR_SPRITE_DARKEL);
 else if(id>=0 && CollectionFeatures::StoryDarkel())CRadar::ChangeBlipScale(id,3);
 return id;''')

    jobs = 'extras/collection-darkel/val/DarkelMissionModule.cpp'
    # Only show the next objective. Reacquire the van marker on early exit.
    edit(jobs, 'if(ready){s.destinationBlip=h->blip(', 'if(ready && selected!=1){s.destinationBlip=h->blip(')
    edit(jobs, 'ClearBlip(*h,s.contact);Objective(*h,CurrentObjective(*h,f));',
         '''ClearBlip(*h,s.contact);
  if(s.job==1 && !s.cars.empty()){
   auto& van=s.cars[0];
   if(s.phase==1 && Same(f.vehicle,van.token)){
    ClearBlip(*h,van.blip);
    if(s.destinationBlip<0)s.destinationBlip=h->blip(h->user,nullptr,&s.destination,0);
   }else if(s.phase==1 || s.phase==2){
    ClearBlip(*h,s.destinationBlip);
    if(Same(f.vehicle,van.token))ClearBlip(*h,van.blip);
    else if(van.blip<0)van.blip=h->blip(h->user,&van.token,nullptr,0);
   }else ClearBlip(*h,van.blip);
  }
  Objective(*h,CurrentObjective(*h,f));''')
    edit(jobs, 'if(s.phase==2)return "Play the ice-cream chimes.";',
         '''if(s.phase==2)return !s.cars.empty() && Same(f.vehicle,s.cars[0].token)?
      "Give them a little music. Sound the chimes.":"Get back in the van.";''')
    for before, after in (
        ("Go to the marked job area.", "Head over to Chinatown."),
        ("Take the van to the marked yard.", "Take the van down to Atlantic Quays."),
        ("Get in the marked ice-cream van.", "Go pick up the ice cream van."),
        ("Wait for the crowd to gather.", "Here come your customers."),
        ("The crowd was lost before the trap. Meet Darkel again to retry.", "You lost your customers!"),
        ("The van was destroyed too early. Meet Darkel again to retry.", "You wrecked the van!"),
        ("Time ran out. Meet Darkel again to retry.", "You're out of time!"),
        ("Darkel job failed. Meet him again to retry.", "You blew it!"),
    ):
        edit(jobs, '"' + before + '"', '"' + after + '"', before.startswith('Darkel job failed'))
