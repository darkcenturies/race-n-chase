struct Options {
    bool local;
    bool handling;
    bool driver;
    float soft;
    float speed;
    float rubber;
    float smoke;
    float sand;
    float dirt;
    float sparks;
    float body;
    float engine;
    bool shake;
    bool spin;
    bool diff;
    bool wheelie;
    bool air;
    bool flat;
    bool flip;
    bool tyreFire;
    bool spring;
    bool stalls;
    bool crank;
    bool sounds;
    bool heat;
    bool fuel;
    bool objects;
    bool hood;
    bool solid;
    bool glass;
    bool exit;
    bool skip;
    bool close;
    bool light;
    bool launch;
};

static const Options& Config() {
    using Read=const Options*(*)(const char*);
    static auto read=RncPlugin::resolve<Read>("VehicleDynamics","RncSettings");
    static const Options off{};
    static const std::string ini=[] { auto p=getenv("GTA_COLLECTION_DYNAMICS_INI"); return std::string(p ? p : ""); }();
    const auto* settings=read ? read(ini.c_str()) : nullptr;
    return settings ? *settings : off;
}
