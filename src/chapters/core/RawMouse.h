#pragma once

// Called only by the window/game thread. Samples are unsigned by user
// preferences here; the camera applies inversion after choosing a source.
extern "C" {
void RncRawStep(void* window, int x, int y);
void RncRawPreview(float* x, float* y);
void RncRawStop();
}
