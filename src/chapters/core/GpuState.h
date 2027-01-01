#pragma once
#include <array>
#include <cstring>

namespace rnc::gpu {
template<class T> struct Last {
    T value{};
    bool valid{};
    bool changed(const T& next) {
        if (valid && std::memcmp(&value,&next,sizeof(T))==0) return false;
        valid=true;
        value=next;
        return true;
    }
    bool bothFaces(bool both, const T& next) {
        if (both) return changed(next);
        valid=false; // A partial write splits the two faces.
        return true;
    }
};

template<class Command, class Buffer, class Viewport, class Scissor>
struct State {
    Command recording{};
    struct Stream {
        Buffer buffer{};
        unsigned long long offset{};
        bool valid{};
    };
    // Track a bounded prefix. Forward wider binds in full, updating any
    // overlapping slots so a later narrow bind cannot see stale state.
    std::array<Stream, 8> streams{};
    Buffer index{};
    unsigned long long indexOffset{};
    int indexType{};
    bool hasIndex{};
    Last<Viewport> viewport;
    Last<Scissor> scissor;
    bool carriedViewport{},carriedScissor{};
    Last<unsigned> cull,depthTest,depthWrite,depthCompare,frontFace,biasEnable;
    Last<std::array<float,3>> bias;
    Last<unsigned> stencilTest,stencilCompare,stencilWrite,stencilReference;
    Last<std::array<int,4>> stencilOps;

    void begin(Command cmd) { *this={}; recording=cmd; }
    void pipeline(bool dynamicRegions=false) {
        // Only values declared dynamic by every pipeline can survive a bind.
        if (!dynamicRegions) viewport.valid=scissor.valid=false;
        carriedViewport=viewport.valid;
        carriedScissor=scissor.valid;
        cull.valid=depthTest.valid=depthWrite.valid=depthCompare.valid=frontFace.valid=false;
        biasEnable.valid=bias.valid=stencilTest.valid=stencilOps.valid=false;
        stencilCompare.valid=stencilWrite.valid=stencilReference.valid=false;
    }
    template<class Offset>
    bool bindStreams(unsigned first,unsigned count,const Buffer* buffers,const Offset* offsets) {
        if (!count || first>=streams.size()) return true;
        bool changed=count>streams.size()-first;
        for (unsigned i=0;i<count && first+i<streams.size();++i) {
            auto& s=streams[first+i];
            if (s.valid && s.buffer==buffers[i] && s.offset==offsets[i]) continue;
            s={buffers[i],offsets[i],true};
            changed=true;
        }
        return changed;
    }
    bool bindIndex(Buffer buffer, unsigned long long offset, int type) {
        if (hasIndex && index==buffer && indexOffset==offset && indexType==type) return false;
        index=buffer;
        indexOffset=offset;
        indexType=type;
        hasIndex=true;
        return true;
    }
};

// Main, upload and secondary recordings may overlap on one render thread.
// Only a successful begin admits a handle. Excess recordings pass through.
template<class State> struct Recordings {
    using Command=decltype(State::recording);
    State slots[3]{};
    State* find(Command cmd) {
        if (cmd) for (auto& s:slots) if (s.recording==cmd) return &s;
        return nullptr;
    }
    void end(Command cmd) {
        if (auto* s=find(cmd)) s->recording={};
    }
    void begin(Command cmd,bool success=true) {
        end(cmd);
        if (cmd && success) for (auto& s:slots) if (!s.recording) {
            s.begin(cmd);
            return;
        }
    }
    void executed(Command cmd) {
        if (auto* s=find(cmd)) s->begin(cmd);
    }
};
}
