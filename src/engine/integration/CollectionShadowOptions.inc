namespace ShadowOptions {
template<int Row> wchar* Draw(bool* disabled, bool)
{
    static wchar text[128];
    if (!CollectionShadows::Rendering()) {
        if (disabled) *disabled = true;
        return Widen("-", text);
    }
    if (Row == 0) {
        const char* styles[] = {"Dynamic", "Default", "Both"};
        return Widen(styles[std::clamp(Re3ShadowMode(), 0, 2)], text);
    }
    char number[24];
    if (Row == 1) snprintf(number, sizeof(number), "%.0f%%", CollectionShadows::distance * 100);
    else snprintf(number, sizeof(number), "%u", Re3ShadowBudget());
    return Widen(number, text);
}
template<int Row> void Change(int8 action)
{
    if (action == FEOPTION_ACTION_FOCUSLOSS || !CollectionShadows::Rendering()) return;
    const int direction = action == FEOPTION_ACTION_LEFT ? -1 : 1;
    if (Row == 0) Re3ShadowSetMode((Re3ShadowMode() + direction + 3) % 3);
    if (Row == 1) CollectionShadows::distance = std::clamp(CollectionShadows::distance + .25f * direction, 1.f, 8.f);
    if (Row == 2) Re3ShadowSetBudget(float(Re3ShadowBudget()) + 64.f * direction);
    FrontEndMenuManager.SaveSettings();
}
void Install()
{
    const int parent = PixelOptions::screen;
    if (parent == MENUPAGE_NONE || !CollectionShadows::Active()) return;
    const int page = AddScreen("ML_SH", parent, 24);
    FrontendOptionSetCursor(parent, 1);
    AddLink("ML_SH", page);
    FrontendOptionSetCursor(page, 0);
    AddAction("ML_SHM", Draw<0>, Change<0>);
    AddAction("ML_SHD", Draw<1>, Change<1>);
    AddAction("ML_SHB", Draw<2>, Change<2>);
    PixelOptions::AddSunControls();
    AddLink("FEDS_TB", parent);
}
}
