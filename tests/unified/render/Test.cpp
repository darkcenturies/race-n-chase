#include "Options.h"
using namespace rnc::render;
int main() {
    if (settings("", "").enabled() || settings("1,1,0","0,1").enabled()) return 1;
    auto opts = settings("0.8,1.1,-0.3","1.4,1");
    if (!opts.enabled() || opts.brightness != -0.3f || opts.glow != 1.4f) return 2;
    for (auto v : {"NaN,1,0","3,2,1","1,0.2,0.1abc","1,1","1,1,0,","-1,2,-1","0,0,2"})
        if (settings(v,"1,1").enabled()) return 3;
    for (auto v : {"1", "inf,1", "1,", "-1,1", "0,3"})
        if (settings("1,1,1",v).enabled()) return 4;
    return 0;
}
