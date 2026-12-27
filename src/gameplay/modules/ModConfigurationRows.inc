// The labels and control order follow LINK/2012's San Andreas Mod Loader menu.
constexpr Row modLink[]={Link(RE3_SETTINGS_MODLOADER,"ML_FEO","Mod Configuration")};
constexpr Row modLoader[]={
 C(MOD_MENU,"ML_F0E0","Enable Menu",1,1,"Takes effect after restarting."),
 C(MOD_PLUGINS,"ML_F0EP","Enable Plugins",1,1,"Takes effect after restarting."),
 C(MOD_LOG,"ML_F0EL","Enable Logging",1,0),C(MOD_FLUSH,"ML_F0LF","Log Immediate Flush",1,0),
 C(MOD_LOGSIZE,"ML_F0LS","Log Maximum Size",100,10),C(MOD_REFRESH,"ML_F0RR","Refresh Modifications",1,0),
 C(MOD_AUTO,"ML_F0RA","Automatic Refresh",1,0),Link(RE3_SETTINGS_MODLIST,"ML_F0MM","Modifications"),
 Link(RE3_SETTINGS_OPTIONS,"FEDS_TB","Back")};
constexpr Row modList[]={
 C(MOD_0,"ML_FMY1","",1,0),C(MOD_1,"ML_FMY2","",1,0),C(MOD_2,"ML_FMY3","",1,0),
 C(MOD_3,"ML_FMY4","",1,0),C(MOD_4,"ML_FMY5","",1,0),C(MOD_5,"ML_FMY6","",1,0),
 C(MOD_6,"ML_FMY7","",1,0),C(MOD_7,"ML_FMY8","",1,0),C(MOD_8,"ML_FMY9","",1,0),
 Link(RE3_SETTINGS_MODLOADER,"FEDS_TB","Back")};
constexpr Row modDetail[]={C(MOD_ENABLED,"ML_FYE0","Enabled",1,1,"Native code mods require a restart."),
 C(MOD_PRIORITY,"ML_FYPR","Priority",100,50,"Higher priority overrides lower priority."),Link(RE3_SETTINGS_MODLIST,"FEDS_TB","Back")};
