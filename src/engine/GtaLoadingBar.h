#pragma once

// GTA III's LoadingScreen bar, shared by the game and pre-renderer setup.
struct GtaLoadingBar {
    float left, top, length, height;

    GtaLoadingBar(float width, float screenHeight, float scaleX, float scaleY)
        : left(40 * scaleX), top(screenHeight - 13 * scaleY),
          length(width - 100 * scaleX), height(7 * scaleY) {}

    template<class FillRectFn>
    void Draw(float fraction, FillRectFn fill) const
    {
        fill(left, top, left + length, top + height, 40, 53, 68);
        fill(left, top, left + length * fraction, top + height, 81, 106, 137);
    }
};
