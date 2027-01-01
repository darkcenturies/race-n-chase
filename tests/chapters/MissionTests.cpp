#include "Missions.h"
#include "Scene.h"
#include <iostream>
#include <stdexcept>
using namespace rnc::chapters;

using Data = std::vector<std::uint8_t>;

void put(Data& bytes, unsigned where, unsigned value) {
    for (unsigned i=0; i!=4; ++i) bytes.at(where+i) = std::uint8_t(value >> (8*i));
}
Data script(ScriptFormat type) {
    const bool extended = type == ScriptFormat::Extended;
    unsigned base = type == ScriptFormat::Stories ? 8 : 0;
    Data bytes(100+base);
    if (base) { put(bytes,0,84); put(bytes,4,10); }
    auto jump = [&](unsigned at, unsigned next) {
        put(bytes,base+at,base ? 0x060002 : 0x010002);
        put(bytes,base+at+3,next);
    };
    jump(0,16); jump(16,32);
    unsigned offsets = 32 + (extended ? 24 : 20);
    jump(32,offsets+8);
    bytes[base+39] = extended;
    put(bytes,base+40,base ? 0xabcdef : 84);
    put(bytes,base+44,10);
    put(bytes,base+48,2);
    put(bytes,base+offsets,84);
    put(bytes,base+offsets+4,94);
    bytes[base+84] = 123;
    bytes[base+94] = 234;
    return bytes;
}
bool rejects(Data data, ScriptFormat type) {
    try { (void)Missions::parse(std::move(data),type); }
    catch (const std::runtime_error&) { return true; }
    return false;
}
int main() {
    Scene scene;
    Data ipl(116);
    put(ipl,0,0x79726e62u);
    put(ipl,4,1);
    put(ipl,28,76);
    put(ipl,76,0x3f800000u);
    put(ipl,104,987);
    scene.appendBinary(ipl);
    if (scene.objects.size()!=1 || scene.objects[0].model!=987 ||
        scene.objects[0].position[0]!=1.f || scene.density().find('1')==std::string::npos) return 6;
    for (auto k : {0,4,28,76}) {
        auto malformed = ipl;
        put(malformed,k,0xffffffffu);
        try { scene.appendBinary(malformed); return 7; } catch (const std::runtime_error&) {}
    }
    if (scene.objects.size()!=1) return 8;
    for (auto type : {ScriptFormat::Classic,ScriptFormat::Extended,ScriptFormat::Stories}) {
        auto data = script(type);
        auto scripts = Missions::parse(data,type);
        if (scripts.count()!=2 || scripts.main().size()!=84 || scripts.largest()!=10 ||
            scripts.mission(0).front()!=123 || scripts.mission(1).front()!=234 ||
            scripts.mission(1).size()!=6) return 1;
        try { (void)scripts.mission(2); return 2; }
        catch (const std::out_of_range&) {}
        unsigned base = type == ScriptFormat::Stories ? 8 : 0;
        for (auto offset : {3u,19u,35u,44u,48u, type == ScriptFormat::Extended ? 60u : 56u}) {
            auto broken = data;
            put(broken,base+offset,0xffffffff);
            if (!rejects(broken,type)) return 3;
        }
        for (unsigned n=0; n<=base+94; ++n)
            if (!rejects(Data(data.begin(),data.begin()+n),type)) return 4;
        auto corrupt = data;
        put(corrupt,base+44,5);
        if (!rejects(corrupt,type)) return 5;
    }
    std::cout << "Classic, extended and Stories SCM directories passed\n";
}
