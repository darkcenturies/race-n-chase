#pragma once
#include <cstring>

namespace rnc::gpu {
// Identity is scoped to one recording on its owning thread. Losing track of
// the command buffer forfeits reuse, including after secondary execution.
template<class T> struct Last {
    T value{};
    bool valid{};
    bool changed(const T& next) {
        if (valid && std::memcmp(&value,&next,sizeof(T))==0) return false;
        valid=true;
        value=next;
        return true;
    }
};

template<class Command, class Buffer, class Viewport, class Scissor>
struct State {
    Command recording{};
    Buffer vertex{},index{};
    unsigned long long vertexOffset{},indexOffset{};
    int indexType{};
    bool hasVertex{},hasIndex{};
    Last<Viewport> viewport;
    Last<Scissor> scissor;
    Last<unsigned> cull,depthTest,depthWrite,depthCompare,frontFace;

    void invalidate() { *this={}; }
    void begin(Command cmd) { invalidate(); recording=cmd; }
    void pipeline() {
        // A static pipeline may replace dynamic graphics state.
        viewport.valid=scissor.valid=false;
        cull.valid=depthTest.valid=depthWrite.valid=depthCompare.valid=frontFace.valid=false;
    }
    bool recordingHere(Command cmd) {
        if (cmd==recording && cmd) return true;
        invalidate();
        return false;
    }
    bool bindVertex(Buffer buffer, unsigned long long offset) {
        if (hasVertex && vertex==buffer && vertexOffset==offset) return false;
        vertex=buffer;
        vertexOffset=offset;
        hasVertex=true;
        return true;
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
}
