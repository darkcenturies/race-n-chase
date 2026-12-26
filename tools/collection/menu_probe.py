"""Instrument the first presented response to a real frontend navigation event."""

def instrument(root):
    def edit(path, transform):
        file = root / path
        code = file.read_text(encoding="latin-1")
        file.write_bytes(transform(code).encode("latin-1"))

    def frontend(code):
        marker = "\t\tProcessButtonPresses();"
        if code.count(marker) != 1:
            raise ValueError("Unexpected frontend input dispatch")
        return code.replace(marker, r"""        // Exercise the same button edge and selection code as a controller.
        // Retry on following frames if input is still gated by a transition.
        extern bool StartupTestPending();
        extern void StartupSelection(int, int, int);
        if (m_bGameNotLoaded && m_bMenuActive && m_nCurrScreen != MENUPAGE_NONE && StartupTestPending()) {
            CPad *pad = CPad::GetPad(0);
            const int page = m_nCurrScreen, before = m_nCurrOption;
            const auto oldDown = pad->OldState.DPadDown, newDown = pad->NewState.DPadDown;
            pad->OldState.DPadDown = 0;
            pad->NewState.DPadDown = 255;
            ProcessButtonPresses();
            pad->OldState.DPadDown = oldDown;
            pad->NewState.DPadDown = newDown;
            if (page == m_nCurrScreen && before >= 0 && before != m_nCurrOption)
                StartupSelection(page, before, m_nCurrOption);
        } else {
            ProcessButtonPresses();
        }""")

    def main(code):
        start = code.index("\nFrontendIdle(void)\n{")
        end = code.index("\n}", start)
        present = code.index("DoRWStuffEndOfFrame();", start, end) + len("DoRWStuffEndOfFrame();")
        return code[:present] + """
    extern void StartupPresented(int, int);
    StartupPresented(FrontEndMenuManager.m_nCurrScreen, FrontEndMenuManager.m_nCurrOption);""" + code[present:]

    def win(code):
        return code + r"""

// QPC is shared across processes. The launcher retains the origin timestamp.
static int startupPage = -1, startupBefore, startupAfter;
static bool startupReported;
bool StartupTestPending()
{
    static const bool enabled = CollectionVerifying() && getenv("RNC_VERIFY_INTERACTIVE") &&
                                !strcmp(getenv("RNC_VERIFY_INTERACTIVE"), "1");
    return enabled && !startupReported;
}
void StartupSelection(int page, int before, int after)
{
    startupPage = page;
    startupBefore = before;
    startupAfter = after;
}
void StartupPresented(int page, int selection)
{
    if (startupPage < 0 || startupReported) return;
    const bool shown = page == startupPage && selection == startupAfter;
    startupPage = -1;
    if (!shown) return;
    LARGE_INTEGER now, frequency;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    FILE *f = fopen("verify-interactive.txt", "w");
    if (f) {
        fprintf(f, "pid=%lu qpc=%lld frequency=%lld before=%d after=%d\n",
            GetCurrentProcessId(), now.QuadPart, frequency.QuadPart, startupBefore, startupAfter);
        fclose(f);
    }
    startupReported = true;
}
"""

    edit("core/Frontend.cpp", frontend)
    edit("core/main.cpp", main)
    edit("skel/win/win.cpp", win)
