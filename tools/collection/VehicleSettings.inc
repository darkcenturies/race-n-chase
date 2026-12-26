// Read once for this player process. Older installations used [Effects].
static const char* Settings() { return getenv("GTA_COLLECTION_DYNAMICS_INI"); }
static int Option(const char* section, const char* key, int fallback)
{
    return Settings() ? int(GetPrivateProfileIntA(section,key,fallback,Settings())) : fallback;
}
static bool EnabledOption(const char* key, const char* legacy = nullptr)
{
    return Option("On/Off",key,Option("Effects",legacy ? legacy : key,1)) != 0;
}
static float Level(const char* key, const char* fallback = "high")
{
    char value[24] = {};
    if(Settings()) GetPrivateProfileStringA("Levels",key,fallback,value,sizeof value,Settings());
    const char* choice = *value ? value : fallback;
    if(!_stricmp(choice,"off")) return 0.f;
    if(!_stricmp(choice,"low")) return .75f;
    if(!_stricmp(choice,"high")) return 1.25f;
    return 1.f;
}
struct Options {
    bool local = Option("Compatibility","SAMP",0) != 0;
    bool handling = !local && Option("Compatibility","Handling",1);
    bool driver = Option("Compatibility","DriverJolt",1) != 0;
    float soft = handling ? Level("SoftSuspension","medium") : 0;
    float speed = local ? 0.f : Level("SpeedShake","medium");
    float rubber = Level("TyreSmoke"), smoke = Level("EngineSmoke");
    float sand = Level("Sand"), dirt = Level("Dirt"), sparks = Level("Sparks");
    float body = local ? 1.f : Max(0,Option("Damage","BodyDamage",70)) * .01f;
    float engine = local ? 1.f : Max(0,Option("Damage","EngineDamage",130)) * .01f;
    bool shake = !local && EnabledOption("ChassisShake");
    bool spin = handling && EnabledOption("Wheelspin");
    bool diff = spin && EnabledOption("OpenDiff");
    bool wheelie = spin && EnabledOption("MuscleWheelie");
    bool air = handling && EnabledOption("AirControl");
    bool flat = !local && EnabledOption("TyreBursts");
    bool flip = handling && flat && EnabledOption("ShotTyresFlip");
    bool tyreFire = flat && EnabledOption("BurstTyresCatchFire");
    bool spring = handling && EnabledOption("BrokenSuspension");
    bool stalls = !local && EnabledOption("EngineStalls","CrashStalls");
    bool crank = !local && EnabledOption("EngineCrank");
    bool sounds = EnabledOption("CrashSounds");
    bool heat = !local && EnabledOption("FlippedCarsCatchFire");
    bool fuel = !local && EnabledOption("GasCapFireSpreads");
    bool objects = handling && EnabledOption("BreakThrough");
    bool hood = handling && EnabledOption("PedsOverTheHood");
    bool solid = !local && EnabledOption("SolidDoors");
    bool glass = EnabledOption("BreakableGlass");
    bool exit = !local && EnabledOption("BlockedDoorExits");
    bool skip = EnabledOption("SkipDoorClose");
    bool close = EnabledOption("CloseDoorsLater");
    bool light = EnabledOption("InteriorLight");
    bool launch = handling && Option("Effects","ProgressiveLaunch",1);
};
static const Options& Config()
{
    static const Options opts;
    return opts;
}
