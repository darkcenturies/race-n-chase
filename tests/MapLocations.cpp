bool BetaSessionDemo(bool wanted) { return wanted; }
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <io.h>
#include "CollectionFeatures.h"
#include "Gta3Stunts.h"

struct Point {float x,y,z;};
static void selectMap(const char* ids) {
    assert(_putenv_s("GTA_COLLECTION_ACTIVE",ids)==0);
    CollectionFeatures::InvalidateProfile();
}

int main(int argc, char** argv) {
    assert(argc==2);
    const char* mode=argv[1];
    const auto& rules=MapLocations::current();
    if (!strcmp(mode,"empty")) {
        assert(rules.pickups.empty() && rules.jumps.empty() && rules.spawns.empty() && rules.parking.empty());
        return 0;
    }
    if (!strcmp(mode,"custom")) {
        const Point cases[]={{1,2,3},{4,5,6},{7,8,9},{10,11,12}};
        for (auto old: cases) {
            selectMap("|alt|");
            auto p=old;
            assert(MapLocations::Move(p)==(old.x!=4));
            assert(p.x==4 && p.y==5 && p.z==6 && !MapLocations::Move(p));
            selectMap("|none|");
            p=old;
            assert(MapLocations::Move(p)==(old.x!=1));
            assert(p.x==1 && p.y==2 && p.z==3 && !MapLocations::Move(p));
        }
        return 0;
    }
    assert(rules.pickups.size()==3 && rules.jumps.size()==2);
    assert(rules.spawns.size()==2 && rules.parking.size()==1);
    Point old[]={{174.0625f,-1259.5f,32.0625f},{145,-1584,30.6875f},{223.0625f,-272.1875f,16.0625f}};
    Point dest[]={{87,-1434,31.5f},{149.125f,-1534.3125f,30.6875f},{223,-268,17}};
    const char* city="|beta-fulger-portland|beta-campus-ground|";
    selectMap("|beta-campus-ground|");
    auto untouched=old[0];
    assert(!MapLocations::Move(untouched));
    for (int i=0;i<3;i++) {
        auto p=old[i];
        selectMap(city);
        assert(MapLocations::Move(p) && !memcmp(&p,&dest[i],sizeof p));
        assert(!MapLocations::Move(p));
        selectMap("|none|");
        assert(MapLocations::Move(p) && !memcmp(&p,&old[i],sizeof p));
        assert(!MapLocations::Move(p));
    }
    selectMap(city);
    Point lift={-270.6875f,-631.5625f,72.25f};
    assert(!MapLocations::Move(lift));
    if (!strcmp(mode,"map")) return 0;

    unsigned char code[108797], original[108797];
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
    assert(fread(original,1,sizeof original,stdin)==sizeof original);
    memcpy(code,original,sizeof code);
    auto apply = [&](){ Gta3Stunts::Apply(code,sizeof code); };
    auto same = [&](){ return !memcmp(code,original,sizeof code); };
    Gta3Stunts::Apply(code,450);
    assert(same());
    code[75534]^=1;apply();code[75534]^=1;
    assert(same());
    selectMap("|none|");
    apply();
    assert(same());
    if (!strcmp(mode,"unsupported")) {
        selectMap(city);
        apply();
        assert(same());
        return 0;
    }
    selectMap(mode);
    apply();apply();
    assert(!same());
    fwrite(code,1,sizeof code,stdout);
}
