#pragma once

namespace FusionOptions {
extern signed char menuRate, subtitleSize, fieldOfView, lockStation;
int MenuLimit();
float Scale(signed char value);
}

namespace PauseBackdrop {
extern signed char blur;
bool NeedsScene();
void Capture();
bool Visible();
bool Draw();
void Release();
}
