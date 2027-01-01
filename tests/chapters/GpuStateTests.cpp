#include "GpuState.h"
#include <stdexcept>
#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while (0)
int main() {
    rnc::gpu::State<int,int,int,int> state;
    CHECK(!state.recordingHere(1));
    state.begin(1);
    CHECK(state.recordingHere(1));
    CHECK(state.bindVertex(1,0));
    CHECK(!state.bindVertex(1,0));
    CHECK(state.bindVertex(1,1));
    CHECK(state.bindVertex(1,0x100000001ull));
    CHECK(state.bindIndex(1,0,1));
    CHECK(!state.bindIndex(1,0,1));
    CHECK(state.bindIndex(1,0,2));
    CHECK(state.viewport.changed(1));
    CHECK(!state.viewport.changed(1));
    CHECK(state.depthTest.changed(0));
    CHECK(!state.depthTest.changed(0));
    state.pipeline();
    CHECK(state.viewport.changed(1));
    CHECK(state.depthTest.changed(0));
    CHECK(!state.bindIndex(1,0,2));
    CHECK(!state.recordingHere(2));
    CHECK(!state.recordingHere(1));
    state.begin(1);
    CHECK(state.bindIndex(1,0,2));
    state.begin(1);
    CHECK(state.bindIndex(1,0,2));
    state.invalidate();
    CHECK(!state.recordingHere(1));
}
