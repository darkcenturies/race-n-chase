#include "RncPlugin.h"
#include <cassert>
#include <cstdlib>

int main(int argc, char** argv) {
    _set_error_mode(_OUT_TO_STDERR);
    assert(RncPlugin::available("ordinary-asset-mod"));
    if (argc == 3) {
        const auto read = RncPlugin::resolve<bool(*)(const char*)>("SkipStartupVideos", "Enabled");
        const auto set = RncPlugin::resolve<bool(*)(const char*,bool)>("SkipStartupVideos", "SetEnabled");
        assert(read && set && read(argv[2]));
        assert(set(argv[2], false) && !read(argv[2]));
        assert(set(argv[2], true) && read(argv[2]));
        return 0;
    }
    auto choose=RncPlugin::resolve<int(*)(bool,unsigned,unsigned,unsigned,int,int,int,int,int,int)>(
        "ManualReload","ReloadAnimation");
    if (argc>1) {
        assert(!choose && !RncPlugin::available("extended-manual-reload"));
        return 0;
    }
    assert(choose && RncPlugin::available("extended-manual-reload"));
    assert(choose(false,5,12,30,1,1,2,11,12,13)==11);
    assert(choose(false,5,12,30,2,1,2,11,12,13)==12);
    assert(choose(false,5,12,30,3,1,2,11,12,13)==13);
    assert(choose(false,12,12,30,1,1,2,11,12,13)==-1);
    assert(choose(false,5,12,5,1,1,2,11,12,13)==-1);
    assert(choose(true,5,12,30,1,1,2,11,12,13)==-1);
    auto shadow=RncPlugin::resolve<float(*)(float)>("BetaHud","CounterShadow");
    auto ink=RncPlugin::resolve<unsigned(*)(unsigned)>("BetaHud","Colour");
    auto reward=RncPlugin::resolve<void(*)(unsigned short*)>("BetaHud","HideReward");
    assert(shadow && shadow(1080)==6.f && shadow(720)==4.f);
    assert(ink && ink(0)==0xce4228 && ink(2)==0xf26b33);
    unsigned short text[]{'O','K',' ','$','5','0','0',0};
    assert(reward);
    reward(text);
    assert(text[0]=='O' && text[1]=='K' && !text[2]);
    assert(!RncPlugin::resolve<void(*)()>("ManualReload","CounterShadow"));
    assert(!RncPlugin::resolve<void(*)()>("Unknown","CounterShadow"));
}
