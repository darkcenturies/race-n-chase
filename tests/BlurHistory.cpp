#include "CollectionBlur.h"
#include <cassert>

int main()
{
    CollectionBlur state;
    CollectionBlur::View shot{1, 2, 3, 0, 1, 0, false};
    assert(state.alpha(0, false) == 30);
    assert(state.alpha(80, true) == 30);
    assert(state.alpha(150, true) == 30);
    assert(state.alpha(85, false) == 85);
    for (double fps : {30., 60., 120., 165., 240.}) {
        const auto gameplay = state.weights(state.alpha(0, false), 1.0 / fps);
        const auto cinematic = state.weights(state.alpha(150, true), 1.0 / fps);
        assert(gameplay.history == cinematic.history && gameplay.current == cinematic.current);
        assert(gameplay.history > 0.0 && gameplay.history <= 0.16);
        assert(std::abs(gameplay.history + gameplay.current - 1.0) < 1e-12);
        if (fps == 30.) assert(std::abs(gameplay.history - 30.0/255.0) < 1e-12);
        assert(state.weights(255, 1.0 / fps).history <= 0.16);
    }

    unsigned frame = 0;
    auto step = [&](int mode = 2, bool enabled = true, bool cut = false, double length = 0.5) {
        return state.update(++frame, length, enabled, mode, cut, shot);
    };
    assert(step().reset);
    const auto normal = step();
    assert(!normal.reset && std::abs(normal.seconds - 1.0/60.0) < 1e-12);
    shot.cinematic = true;
    assert(step().reset);
    shot.x += 0.25;
    assert(!step().reset);
    shot.x += 12;
    assert(step().reset);
    shot.fx = 1;
    shot.fy = 0;
    assert(step().reset);
    assert(!step().reset);
    assert(step(2, true, true).reset);
    assert(step(1).reset);
    assert(step(1, false).reset);
    assert(step(1).reset);
    assert(!step(1).reset);
    ++frame;
    assert(step(1).reset);
    assert(step(1, true, false, 8.0).reset);
    assert(step(1, true, false, 0.0).reset);
    shot.cinematic = false;
    assert(step(1).reset);
}
