#pragma once
#include <array>
#include <cstdint>
#include <cstring>
namespace gta2k_skin {
inline constexpr const char* PlayerFrames[]={"player","Swaist","Smid","Supperlegl","Supperlegr",
    "Slowerlegr","Sfootr","Slowerlegl","Sfootl","Storso","Supperarml","Supperarmr",
    "Shead","Slowerarmr","SRhand","Slowerarml","SLhand"};
inline bool SameName(const char* a,const char* b) {
    if(!a||!b)return false;
    for(unsigned i=0;i<24;++i){unsigned x=static_cast<unsigned char>(a[i]),y=static_cast<unsigned char>(b[i]);
        if(x>='A'&&x<='Z')x+=32;if(y>='A'&&y<='Z')y+=32;
        if(x!=y)return false;if(!x)return true;}
    return false;
}
struct Chunk {std::uint32_t type=0,start=0,end=0;};
inline std::uint32_t Word(const std::uint8_t* d,std::uint32_t p){std::uint32_t v;std::memcpy(&v,d+p,4);return v;}
inline bool Next(const std::uint8_t* d,std::uint32_t end,std::uint32_t& p,Chunk& c) {
    if(p>end||end-p<12)return false;const auto n=Word(d,p+4);
    if(n>end-p-12)return false;c={Word(d,p),p+12,p+12+n};p=c.end;return true;
}
// Select a complete PC rigid-limb player clump. novy.dff starts with an
// incompatible ten-frame LOD; never feed that clump to player animation code.
inline bool FullPlayerClump(const std::uint8_t* d,std::uint32_t size,Chunk& result) {
    if(!d)return false;std::uint32_t p=0;Chunk clump;
    while(Next(d,size,p,clump)) {
        if(clump.type!=0x10)continue;
        std::uint32_t q=clump.start;Chunk child,frames{},geometries{};
        std::array<Chunk,16> atomics{};unsigned numAtomics=0;bool invalid=false;
        while(q<clump.end) {
            if(!Next(d,clump.end,q,child)){invalid=true;break;}
            if(child.type==0xe)frames=child;
            if(child.type==0x1a)geometries=child;
            if(child.type==0x14){if(numAtomics>=16){invalid=true;break;}atomics[numAtomics++]=child;}
        }
        if(invalid||!frames.type||!geometries.type||numAtomics!=16)continue;
        q=frames.start;Chunk structure;
        if(!Next(d,frames.end,q,structure)||structure.type!=1||structure.end-structure.start!=4+17*56||Word(d,structure.start)!=17)continue;
        constexpr int parents[]={-1,0,1,1,1,4,5,3,7,2,9,9,9,11,13,10,15};
        bool valid=true;unsigned semanticMask=0;
        std::array<int,17> semantic{},serializedParents{};
        for(unsigned i=0;i<17&&valid;++i){
            serializedParents[i]=int(Word(d,structure.start+4+i*56+48));
            Chunk extension;if(!Next(d,frames.end,q,extension)||extension.type!=3){valid=false;break;}
            std::uint32_t n=extension.start;Chunk plugin;int joint=-1;
            while(n<extension.end){if(!Next(d,extension.end,n,plugin)){valid=false;break;}
                if(plugin.type==0x253f2fe){char name[24]{};auto len=plugin.end-plugin.start;
                    if(len>=sizeof(name)){valid=false;break;}std::memcpy(name,d+plugin.start,len);
                    if(i==0 && (SameName(name,"novy")||SameName(name,"player")||SameName(name,"playerp")||SameName(name,"cat")||SameName(name,"robber")))joint=0;
                    else for(unsigned j=1;j<17;++j)if(SameName(name,PlayerFrames[j]))joint=int(j);
                }}
            if(joint<0 || (semanticMask&(1u<<joint))){valid=false;break;}
            semantic[i]=joint;semanticMask|=1u<<joint;
        }
        // Restored rigs may serialize frames in another order. Require the same
        // complete named anatomy and parent graph, not a particular file order.
        for(unsigned i=0;i<17&&valid;++i){
            const int parent=serializedParents[i];
            if(i==0){if(parent!=-1 || semantic[i]!=0)valid=false;}
            else if(parent<0 || parent>=17 || semantic[parent]!=parents[semantic[i]])valid=false;
        }
        if(semanticMask!=0x1ffff)valid=false;
        if(!valid||q!=frames.end)continue;
        q=geometries.start;if(!Next(d,geometries.end,q,structure)||structure.type!=1||structure.end-structure.start!=4||Word(d,structure.start)!=16)continue;
        unsigned geometryCount=0;while(q<geometries.end){if(!Next(d,geometries.end,q,child)||child.type!=0xf){valid=false;break;}++geometryCount;}
        if(!valid||geometryCount!=16)continue;
        unsigned frameMask=0,geometryMask=0;
        for(auto atomic:atomics){q=atomic.start;if(!Next(d,atomic.end,q,structure)||structure.type!=1||structure.end-structure.start!=16){valid=false;break;}
            auto frame=Word(d,structure.start),geometry=Word(d,structure.start+4);
            if(frame<1||frame>16||geometry>=16||(frameMask&(1u<<frame))||(geometryMask&(1u<<geometry))){valid=false;break;}
            frameMask|=1u<<frame;geometryMask|=1u<<geometry;}
        if(valid&&frameMask==0x1fffe&&geometryMask==0xffff){result=clump;return true;}
    }
    return false;
}
}
