enum tVehicleType
{
	HANDLING_LANDSTAL,
	HANDLING_IDAHO,
	HANDLING_STINGER,
	HANDLING_LINERUN,
	HANDLING_PEREN,
	HANDLING_SENTINEL,
	HANDLING_PATRIOT,
	HANDLING_FIRETRUK,
	HANDLING_TRASH,
	HANDLING_STRETCH,
	HANDLING_MANANA,
	HANDLING_INFERNUS,
	HANDLING_BLISTA,
	HANDLING_PONY,
	HANDLING_MULE,
	HANDLING_CHEETAH,
	HANDLING_AMBULAN,
	HANDLING_FBICAR,
	HANDLING_MOONBEAM,
	HANDLING_ESPERANT,
	HANDLING_TAXI,
	HANDLING_KURUMA,
	HANDLING_BOBCAT,
	HANDLING_MRWHOOP,
	HANDLING_BFINJECT,
	HANDLING_POLICE,
	HANDLING_ENFORCER,
	HANDLING_SECURICA,
	HANDLING_BANSHEE,
	HANDLING_PREDATOR,
	HANDLING_BUS,
	HANDLING_RHINO,
	HANDLING_BARRACKS,
	HANDLING_TRAIN,
	HANDLING_HELI,
	HANDLING_DODO,
	HANDLING_COACH,
	HANDLING_CABBIE,
	HANDLING_STALLION,
	HANDLING_RUMPO,
	HANDLING_RCBANDIT,
	HANDLING_BELLYUP,
	HANDLING_MRWONGS,
	HANDLING_MAFIA,
	HANDLING_YARDIE,
	HANDLING_YAKUZA,
	HANDLING_DIABLOS,
	HANDLING_COLUMB,
	HANDLING_HOODS,
	HANDLING_AIRTRAIN,
	HANDLING_DEADDODO,
	HANDLING_SPEEDER,
	HANDLING_REEFER,
	HANDLING_PANLANT,
	HANDLING_FLATBED,
	HANDLING_YANKEE,
	HANDLING_BORGNINE,

	NUMHANDLINGS
};

// Older installations used [Effects].
static std::string ini;
static const char* Settings() { return ini.empty() ? nullptr : ini.c_str(); }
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
    float body = local ? 1.f : std::max(0,Option("Damage","BodyDamage",70)) * .01f;
    float engine = local ? 1.f : std::max(0,Option("Damage","EngineDamage",130)) * .01f;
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
static void ReloadOptions(Options&);
static const Options& Config()
{
    static Options opts;
    ReloadOptions(opts);
    return opts;
}

static Class Category(int identifier,float mass,bool van)
{
    switch(identifier) {
    case HANDLING_RHINO: case HANDLING_RCBANDIT: case HANDLING_DODO:
    case HANDLING_DEADDODO: case HANDLING_AIRTRAIN: case HANDLING_TRAIN:
    case HANDLING_HELI: return Off;
    case HANDLING_INFERNUS: case HANDLING_CHEETAH: return Super;
    case HANDLING_STINGER: case HANDLING_BANSHEE: case HANDLING_YAKUZA: return Sports;
    case HANDLING_STALLION: case HANDLING_DIABLOS: return Muscle;
    case HANDLING_ESPERANT: case HANDLING_IDAHO: case HANDLING_YARDIE: return Classic;
    case HANDLING_PATRIOT: case HANDLING_LANDSTAL: case HANDLING_BOBCAT:
    case HANDLING_BFINJECT: case HANDLING_COLUMB: return SUV;
    case HANDLING_SENTINEL: case HANDLING_MAFIA: case HANDLING_STRETCH: return Luxury;
    case HANDLING_BUS: case HANDLING_COACH: return Bus;
    default:
        if(mass >= 3000.f) return Truck;
        return van ? Van : Sedan;
    }
}

RNC_EXPORT Tune RncTune(int identifier,float mass,bool van,int model,const char* name,Class& type)
{
    type = Category(identifier,mass,van);
    if(type != Off && Settings()) {
        char value[24];

        char id[16];
        _snprintf_s(id, sizeof id, _TRUNCATE, "%d", model);
        if(GetPrivateProfileStringA("Classes", id, "", value, sizeof value, Settings()) ||
           GetPrivateProfileStringA("Classes", name, "", value, sizeof value, Settings())) {
            const char* names[] = {"off","super","sports","muscle","suv","luxury","sedan","van","truck","bus","70s"};
            for(unsigned i=0; i<std::size(names); ++i)
                if(!_stricmp(value, names[i])) type = Class(i);
        }
    }
    // Launch fraction and crash thresholds are RnC tuning in re3 units.
    if(type == Off) return {0, 1.f, 0.f};
    unsigned base = mass >= 3000.f ? 1800 :
        type == Muscle || type == Classic ? 1200 : type == Super || type == Sports ? 500 : 700;
    const float launch[] = {1.f,.96f,.9f,.93f,.74f,.79f,.76f,.67f,.59f,.54f,.71f};
    return {base, launch[type], type == SUV || type == Truck ? .42f : .32f};
}
