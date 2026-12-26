#pragma once
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace ExtraLights {
// Extend only existing zero-range fixtures. The game retains the original
// colour, on/off schedule, broken lamp state and corona for each fixture.
struct Table {
    struct Entry { int id; char model[32]; float radius; };
    Entry entries[64]{};
    unsigned count=0;
    Table(){
        const auto* path=_wgetenv(L"GTA_COLLECTION_EXTRA_LIGHTS");
        if(!path || !*path)return;
        FILE* file=_wfopen(path,L"r");
        if(!file)return;
        char line[128];
        while(count<64 && fgets(line,sizeof(line),file)){
            auto& e=entries[count];
            if(sscanf(line,"%d %31s %f",&e.id,e.model,&e.radius)==3 &&
               e.radius>0.f && e.radius<=24.f)++count;
        }
        fclose(file);
    }
};
inline float Range(int id,const char* name){
    static const Table table;
    for(unsigned i=0;i<table.count;++i){
        const auto& e=table.entries[i];
        if(e.id==id && !_stricmp(e.model,name))return e.radius;
    }
    return 0.f;
}
}
