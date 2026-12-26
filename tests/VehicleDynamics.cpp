#include "../tools/collection/VehicleDynamics.h"
#include <cassert>
using namespace VehicleDynamics;

int main()
{
    assert(Delay(500, 1000, 0, 0) == 675);
    assert(Delay(700, 1000, 1, 0) == 1245);
    assert(Delay(1800, 1000, 1, 1) == 2730);
    assert(Delay(700, 750, 0, 0) == 1475);
    assert(Delay(700, 500, 0, 1) == 2225);
    assert(Delay(1800, 200, 1, 1) == 3800);
    Starter crank{0xfffffff0, 40};
    assert(crank.running(23) && !crank.running(24));
    assert(Launch(.7f, 0) == .7f && Launch(.7f, .07f) > .7f);
    assert(Launch(.7f, .14f) == 1 && Launch(.7f, .5f) == 1);
    assert(!Severe(300, 1000, .32f) && Severe(400, 1000, .32f));
    assert(!Severe(400, 2000, .32f));
}
