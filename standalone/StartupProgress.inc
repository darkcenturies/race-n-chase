// Owned by the same STA that creates the game window. See DirectBeta.Step.
// One segment per real setup step. Only count work that has already finished.
static int startupProgress;
static const wchar_t* const startupLabels[] = {
    L"Checking your mod library", L"Preparing game content", L"Reading your profile",
    L"Applying your mods", L"Preparing display settings", L"Starting the game engine",
    L"Setting up the display"
};

static void PaintStartup(HDC dc, int w, int h)
{
    if (w < 1 || h < 1) return;
    RECT background = {0, 0, w, h};
    FillRect(dc, &background, (HBRUSH)GetStockObject(BLACK_BRUSH));
    int size = h >= 720 ? 256 : 128;
    if (size > h / 2) size = h / 2;
    const int top = (h - size) / 2 - h / 22;
    HICON icon = (HICON)LoadImage(GetModuleHandle(nullptr), MAKEINTRESOURCE(IDI_MAIN_ICON),
                                 IMAGE_ICON, size, size, LR_DEFAULTCOLOR);
    if (icon) {
        DrawIconEx(dc, (w-size)/2, top, icon, size, size, 0, nullptr, DI_NORMAL);
        DestroyIcon(icon);
    }

    int width = h * 2 / 5;
    if (width < 300) width = 300;
    if (width > w - 32) width = w - 32;
    if (width <= 0) return;
    const int left = (w-width)/2, y = top + size + h / 28;
    const int thickness = h < 800 ? 4 : h / 180;
    RECT rail = {left, y, left + width, y + thickness};
    HGDIOBJ brush = GetStockObject(DC_BRUSH);
    const COLORREF oldColor = SetDCBrushColor(dc, RGB(54, 53, 50));
    FillRect(dc, &rail, (HBRUSH)brush);
    rail.right = left + MulDiv(width, startupProgress, 7000);
    SetDCBrushColor(dc, RGB(252, 186, 55));
    FillRect(dc, &rail, (HBRUSH)brush);
    SetDCBrushColor(dc, oldColor);

    int height = h / 47;
    if (height < 16) height = 16;
    HFONT font = CreateFontW(-height, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                             DEFAULT_PITCH, L"Segoe UI");
    HGDIOBJ oldFont = font ? SelectObject(dc, font) : nullptr;
    int mode = SetBkMode(dc, TRANSPARENT);
    COLORREF oldText = SetTextColor(dc, RGB(238, 236, 228));
    RECT text = {8, y + thickness + height * 2 / 3, w - 8, h};
    int step = startupProgress / 1000;
    DrawTextW(dc, startupLabels[step < 7 ? step : 6], -1, &text,
              DT_CENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SetTextColor(dc, oldText);
    SetBkMode(dc, mode);
    if (font) { SelectObject(dc, oldFont); DeleteObject(font); }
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
    if (value < 0 || value > 7000 || value < startupProgress) return;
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
