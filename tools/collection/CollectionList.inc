// The menu owns the actions, including Back. Only the visible range moves.
namespace {
constexpr float leftEdge = 72, rightEdge = 548, railEnd = 564;
constexpr float topEdge = 28, rowTop = 51, pitch = 18.5f, bottomEdge = rowTop + visibleMods * pitch;
constexpr float railTop = topEdge + 18, railBottom = bottomEdge - 18;
bool dragging;
float grab;

struct ListLayout {
    float sx = SCREEN_WIDTH / 640.0f, sy = SCREEN_HEIGHT / 480.0f;
    float height = std::max(18.f, (railBottom - railTop) * ModRows() / std::max(1, int(listOrder.size())));
    float travel = railBottom - railTop - height;
    float thumb = railTop + travel * firstMod / std::max(1, LastTop());
    CRect rect(float x, float y, float end, float bottom) const {
        return CRect(x*sx, y*sy, end*sx, bottom*sy);
    }
};

void ListInput(bool searched)
{
    auto& m = FrontEndMenuManager;
    auto* pad = CPad::GetPad(0);
    ListLayout l;
    float x = m.m_nMousePosX / l.sx, y = m.m_nMousePosY / l.sy;
    bool click = pad->GetLeftMouseJustDown();
    m.m_nHoverOption = HOVEROPTION_NOT_HOVERING;
    if (!pad->GetLeftMouse()) dragging = false;
    if (searched) return;
    if (pad->GetHomeJustDown()) { firstMod = 0; m.m_nCurrOption = 0; }
    if (pad->GetEndJustDown()) { firstMod = LastTop(); m.m_nCurrOption = std::max(0, ModRows()-1); }
    if (pad->GetPageUpJustDown()) firstMod = ModOffset(firstMod - ModRows());
    if (pad->GetPageDownJustDown()) firstMod = ModOffset(firstMod + ModRows());
    if (pad->GetMouseWheelUpJustDown()) firstMod = ModOffset(firstMod - 1);
    if (pad->GetMouseWheelDownJustDown()) firstMod = ModOffset(firstMod + 1);
    if (click && LastTop() && x >= rightEdge && x < railEnd && y >= topEdge && y < bottomEdge) {
        if (y < railTop) firstMod = ModOffset(firstMod - 1);
        else if (y >= railBottom) firstMod = ModOffset(firstMod + 1);
        else if (y < l.thumb) firstMod = ModOffset(firstMod - ModRows());
        else if (y >= l.thumb + l.height) firstMod = ModOffset(firstMod + ModRows());
        else { dragging = true; grab = y - l.thumb; }
    }
    if (dragging) {
        firstMod = ModOffset(int((y - railTop - grab) * LastTop() / l.travel + 0.5f));
        return;
    }
    int row = -1;
    if (x >= leftEdge && x < rightEdge && y >= rowTop && y < rowTop + pitch * ModRows())
        row = int((y - rowTop)/pitch);
    if (x >= rightEdge - 90 && x < rightEdge && y >= bottomEdge && y < bottomEdge + 30)
        row = ModRows();
    if (row >= 0 && (click || (m.m_bShowMouse && (m.m_nMousePosX != m.m_nMouseOldPosX || m.m_nMousePosY != m.m_nMouseOldPosY)))) {
        m.m_nHoverOption = HOVEROPTION_RANDOM_ITEM;
        m.m_nOptionMouseHovering = m.m_nCurrOption = row;
    }
}
}

int CollectionModMenu::VisibleRows(int screen, int fallback)
{
#ifdef COLLECTION_PIXEL_OPTIONS
    if (screen != MENUPAGE_NONE && screen == PixelOptions::screen) return GetNumberOfMenuOptions(screen);
#endif
    if (screen == modifications && screen != MENUPAGE_NONE) return NUM_MENUROWS;
    return screen == MENUPAGE_DISPLAY_SETTINGS && fallback == 12 ? 14 : fallback;
}

int CollectionModMenu::PreviousRow(int screen)
{
    if (screen != detail || !ModRows()) return -1;
    return std::clamp(SelectedListRow() - firstMod, 0, ModRows()-1);
}

void CollectionModMenu::NavigateList(bool& up, bool& down)
{
    auto& m = FrontEndMenuManager;
    if (m.m_nCurrScreen != modifications) return;
    if (up && m.m_nCurrOption == 0 && firstMod > 0) { --firstMod; up = false; }
    if (down && m.m_nCurrOption == ModRows()-1 && firstMod < LastTop()) { ++firstMod; down = false; }
}

bool CollectionModMenu::DrawList()
{
    auto& m = FrontEndMenuManager;
    if (m.m_nCurrScreen != modifications || modifications == MENUPAGE_NONE) return false;
    ListLayout l;
    CRGBA gold(238,172,46,255), light(255,221,113,255), white(243,243,235,255), muted(180,177,163,255);
    CSprite2d::DrawRect(l.rect(leftEdge,topEdge,rightEdge,bottomEdge), CRGBA(42,43,17,195));
    CSprite2d::DrawRect(l.rect(rightEdge,railTop,railEnd,railBottom), CRGBA(40,38,19,225));
    if (ModRows()) CSprite2d::DrawRect(l.rect(rightEdge+1,l.thumb,railEnd-1,l.thumb+l.height),dragging ? light : gold);
    // Only the top-left part of the 64x64 skin-list sprites contains the button.
    constexpr float uv = PLAYERSETUP_SCROLLBUTTON_HEIGHT / PLAYERSETUP_SCROLLBUTTON_TXD_DIMENSION;
    m.m_aMenuSprites[MENUSPRITE_UPOFF].Draw(l.rect(rightEdge,topEdge,railEnd,railTop),white,0,0,uv,0,0,uv,uv,uv);
    m.m_aMenuSprites[MENUSPRITE_DOWNOFF].Draw(l.rect(rightEdge,railBottom,railEnd,bottomEdge),white,0,0,uv,0,0,uv,uv,uv);
    CFont::SetJustifyOff();
    CFont::SetCentreOff();
    CFont::SetRightJustifyOff();
    CFont::SetWrapx(SCREEN_WIDTH);
    CFont::SetRightJustifyWrap(0);
    CFont::SetFontStyle(FONT_HEADING);
    auto print = [&](wchar* str, float x, float y, float width, float scale, CRGBA color, bool right=false) {
        if (right) CFont::SetRightJustifyOn();
        CFont::SetScale(l.sx * scale, l.sy * scale * 1.36f);
        float measured = CFont::GetStringWidth(str, true);
        if (measured > l.sx*width) CFont::SetScale(l.sx*scale*(l.sx*width/measured),l.sy*scale*1.36f);
        CFont::SetColor(color);
        CFont::PrintString(x*l.sx,y*l.sy,str);
        if (right) CFont::SetRightJustifyOff();
    };
    wchar text[128];
    print(Widen("MOD NAME",text),leftEdge+14,topEdge+1,300,.55f,light);
    print(Widen("STATUS",text),rightEdge-10,topEdge+1,94,.55f,light,true);
    for (int i=0; i<ModRows(); ++i) {
        float y = rowTop + pitch*i;
        const auto& mod = mods[CatalogIndex(firstMod+i)];
        bool active = m.m_nCurrOption == i;
        if (active) CSprite2d::DrawRect(l.rect(leftEdge,y,rightEdge,y+pitch),CRGBA(110,145,67,150));
        auto* raw = Widen(mod.name,text);
        if (mod.enabled != mod.applied) DrawMarks(ModKey(i), raw, (leftEdge+13)*l.sx, (y+5)*l.sy);
        // The heading font maps slash to a cross.
        for (auto* ch = raw; *ch; ++ch) if (*ch == '/') *ch = '-';
        print(NativeCaption(ModKey(i),raw),leftEdge+14,y,355,.46f,active ? light : mod.enabled ? white : muted);
        auto* status = mod.enabled && profile.Missing(mod) ? Widen("WAITING",text) : TheText.Get(mod.enabled ? "FEM_ON" : "FEM_OFF");
        print(NativeCaption(ModKey(i),status,true),rightEdge-10,y,86,.46f,active ? light : mod.enabled ? gold : muted,true);
    }
    auto range = std::to_string(ModRows() ? firstMod+1 : 0) + " - " + std::to_string(firstMod+ModRows()) + " OF " + std::to_string(listOrder.size());
    print(Widen(range,text),leftEdge+14,bottomEdge+4,150,.5f,white);
    auto counts = std::to_string(onCount) + " ON";
    if (waitingCount) counts += "   " + std::to_string(waitingCount) + " WAITING";
    counts += "   " + std::to_string(int(listOrder.size()) - onCount - waitingCount) + " OFF";
    print(Widen(counts,text),leftEdge+166,bottomEdge+4,206,.5f,light);
    print(TheText.Get("FEDS_TB"),rightEdge-10,bottomEdge+2,80,.64f,m.m_nCurrOption == ModRows() ? light : gold,true);
    return true;
}
