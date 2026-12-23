#pragma once
template<class Entry> bool Gta2kParticleDrawBefore(const Entry& a,const Entry& b){
    if(a.overlay!=b.overlay)return !a.overlay;
    if(!a.overlay && a.depth!=b.depth)return a.depth>b.depth;
    return a.sequence<b.sequence;
}
