#pragma once

// Called only by the window/game thread. Samples are unsigned by user
// preferences here; the camera applies inversion after choosing a source.
extern "C" {
// Pass nativeWindow=1 for a Win32 HWND and 0 for an SDL_Window.
void RncRawStep(void* window, int x, int y, int nativeWindow = 0);
void RncRawPreview(float* x, float* y);
void RncRawStop();
}
