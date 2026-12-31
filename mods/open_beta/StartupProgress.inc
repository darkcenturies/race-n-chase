#include "GtaLoadingBar.h"
#include "StartupBank.h"
// Owned by the same STA that creates the game window. See DirectBeta.Step.
// One segment per real setup step. Only count work that has already finished.
static int startupProgress;
static const int raceIcon = 1041; // First icon group in win.rc, also used by Explorer.
static int startupIcon = raceIcon;
static const wchar_t* const startupLabels[] = {
    L"Checking GTA III files",
    L"Checking your mod library", L"Preparing game content", L"Reading your profile",
    L"Applying your mods", L"Preparing display settings", L"Starting the game engine",
    L"Setting up the display"
};
static const int startupSteps = sizeof(startupLabels) / sizeof(startupLabels[0]);
static const int startupEnd = startupSteps * 1000;

static void PaintStartup(HDC dc, int w, int h)
{
    if (w < 1 || h < 1) return;
    RECT background = {0, 0, w, h};
    FillRect(dc, &background, (HBRUSH)GetStockObject(BLACK_BRUSH));
    int size = h >= 720 ? 256 : 128;
    if (size > h / 2) size = h / 2;
    const int top = (h - size) / 2;
    HICON icon = (HICON)LoadImage(GetModuleHandle(nullptr), MAKEINTRESOURCE(startupIcon),
                                 IMAGE_ICON, size, size, LR_DEFAULTCOLOR);
    if (icon) {
        DrawIconEx(dc, (w-size)/2, top, icon, size, size, 0, nullptr, DI_NORMAL);
        DestroyIcon(icon);
    }

    // The renderer and its HUD settings are not available during setup.
    // Use GTA III's default aspect-correct 640 x 480 scale until handoff.
    const float scale = h / 480.0f;
    GtaLoadingBar bar(float(w), float(h), scale, scale);
    bar.left = (w - bar.length) * 0.5f;
    bar.Draw(float(startupProgress) / startupEnd,
        [dc](float x, float y, float right, float bottom, BYTE r, BYTE g, BYTE b) {
            RECT rect = {LONG(x + 0.5f), LONG(y + 0.5f), LONG(right + 0.5f), LONG(bottom + 0.5f)};
            const COLORREF previous = SetDCBrushColor(dc, RGB(r, g, b));
            FillRect(dc, &rect, (HBRUSH)GetStockObject(DC_BRUSH));
            SetDCBrushColor(dc, previous);
        });

    const int step = startupProgress / 1000;
    const auto* label = startupLabels[step < startupSteps ? step : startupSteps - 1];
    const int baseline = int(bar.top - 6 * scale);
    static const StartupBank bank;
    if (bank.Draw(dc, label, w, baseline, scale)) return;
    // Missing font data must not hide setup feedback.
    HGDIOBJ oldFont = SelectObject(dc, GetStockObject(DEFAULT_GUI_FONT));
    int mode = SetBkMode(dc, TRANSPARENT);
    COLORREF oldText = SetTextColor(dc, RGB(238, 236, 228));
    RECT text = {0, 0, w, baseline};
    DrawTextW(dc, label, -1, &text, DT_CENTER | DT_BOTTOM | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SetTextColor(dc, oldText);
    SetBkMode(dc, mode);
    SelectObject(dc, oldFont);
}

#ifdef RNC_QA
// The hidden verifier never shows a window. Exercise the same GDI drawing
// into an off-screen bitmap when explicitly requested by a verification run.
static void CaptureStartupStep(int step)
{
    char flag[4] = {};
    if (GetEnvironmentVariableA("RNC_VERIFY_LOADING", flag, 4) != 1 || flag[0] != '1') return;
    constexpr int width = 1280, height = 720;
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    HDC dc = CreateCompatibleDC(nullptr);
    if (!dc) return;
    void* bits = nullptr;
    HBITMAP image = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (image) {
        HGDIOBJ previous = SelectObject(dc, image);
        PaintStartup(dc, width, height);
        GdiFlush();
        // GDI leaves the high byte undefined. Some PNG exporters use it as alpha.
        for (int i = 0; i < width * height; ++i) static_cast<DWORD*>(bits)[i] |= 0xff000000u;
        char filename[] = "verify-startup-0.bmp";
        filename[15] = char('0' + step);
        HANDLE file = CreateFileA(filename, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            BITMAPFILEHEADER header = {};
            header.bfType = 0x4d42;
            header.bfOffBits = sizeof(header) + sizeof(info.bmiHeader);
            header.bfSize = header.bfOffBits + width * height * 4;
            DWORD written;
            WriteFile(file, &header, sizeof(header), &written, nullptr);
            WriteFile(file, &info.bmiHeader, sizeof(info.bmiHeader), &written, nullptr);
            WriteFile(file, bits, width * height * 4, &written, nullptr);
            CloseHandle(file);
        }
        SelectObject(dc, previous);
        DeleteObject(image);
    }
    DeleteDC(dc);
}
#endif

static void UpdateStartupProgress(int value)
{
    if (value < 0 || value > startupEnd || value < startupProgress) return;
    const int previous = startupProgress;
    startupProgress = value;
#ifdef RNC_QA
    if (CollectionVerifying()) {
        if (previous < 0 || value / 1000 != previous / 1000)
            CaptureStartupStep(value / 1000);
        return;
    }
#endif
    if (value != previous) {
        // ServiceStartupWindow dispatches the pending paint on the same thread.
        InvalidateRect(PSGLOBAL(window), nullptr, FALSE);
    }
}
