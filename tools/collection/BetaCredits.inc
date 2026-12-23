#include "CollectionFeatures.h"

namespace BetaCredits {
static bool inserted;

static void Team(uint32& line, float scroll)
{
    // Match the opening groups in CCredits::Render, including the integer
    // line advances in PrintCreditText. Freeze the offset once the last
    // name leaves the scroll so a later toggle cannot skip original credits.
    constexpr int end = 50 + 25 + 3 * 42 + 100;
    if (scroll < DEFAULT_SCREEN_HEIGHT + end)
        inserted = CollectionFeatures::BetaCredits();
    if (!inserted) return;

    // Inherit the roll's font, colour and alignment. The producer group
    // already supplies the next two-line space.
    CCredits::PrintCreditSpace(2.0f, line);
    auto row = [&](const char* name, float height) {
        wchar text[32];
        AsciiToUnicode(name, text);
        CCredits::PrintCreditText(1.7f, height, text, line, scroll);
    };
    row("GTA III BETA", 1.0f);
    row("TECVALKYRIE", 1.7f);
    row("NORBI", 1.7f);
    row("ALEX MOREAU", 1.7f);
    row("REBELDAVID2010", 1.7f);
}
} // namespace BetaCredits
