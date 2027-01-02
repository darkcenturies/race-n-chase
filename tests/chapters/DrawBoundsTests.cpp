#include "DrawBounds.h"
#include <cstdlib>

static void check(bool result) { if (!result) std::abort(); }

int main() {
    using namespace rnc_draw;
    check(inside(32,2,12,4));
    check(inside(32,4,8,0));
    check(!inside(31,2,12,4));
    check(!inside(32,0,0,0));
    check(!inside(32,4,9,0));
    check(!inside(UINT64_MAX,1,1,UINT64_MAX));
    check(!inside(UINT32_MAX,2,UINT32_MAX,2));
    check(mesh(60,12,20,3,6));
    check(!mesh(59,12,20,3,6));
    check(!mesh(60,11,20,3,6));
    check(!mesh(60,12,0,3,6));
    unsigned char data[72]{};
    check(immediate(data,3,20,data+60,6));
    unsigned char unaligned[]{0, 0,0, 1,0, 2,0};
    check(immediate(data,3,20,unaligned+1,3));
    unaligned[5]=3;
    check(!immediate(data,3,20,unaligned+1,3));
    check(!indexRange(0,unaligned+1,1));
    check(!indexRange(2,nullptr,1));
    check(immediate(data,3,20,nullptr,0));
    check(!immediate(data,3,20,nullptr,1));
    check(!immediate(nullptr,3,20,data,1));
    check(!immediate(data,UINT32_MAX,20,nullptr,0));
    check(!immediate(data,3,20,data,UINT32_MAX));
    check(!rnc_draw::index(3,-1) && !rnc_draw::index(3,3) && rnc_draw::index(3,2));
}
