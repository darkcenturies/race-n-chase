#pragma once
// Stable C interface for the MSVC and LLVM chapter objects.
extern "C" {
void RncDisplayLoad(const wchar_t* file);
int RncDisplayDesktop();
int RncDisplayLimit();
int RncDisplayAnisotropy();
int RncDisplaySync(int chapter);
void RncDisplayAttach(void* handle, int sdl);
void RncDisplayWait();
}
