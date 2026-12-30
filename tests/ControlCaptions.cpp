#include "MenuFlowHost.h"
#include "Re3ModApi.h"
#include "TextHost.h"
#include <cassert>

static const uint16_t missing[] = {'?', 0};
static const uint16_t localized[] = {'M', 'a', 'r', 'c', 'h', 'e', 'r', 0};
static const uint16_t* overrideText;

extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept { return nullptr; }
const uint16_t* Re3CampaignMenuCaption(const char*) { return nullptr; }
const uint16_t* Re3CampaignTextFallback(const char*) { return overrideText; }

static void check(const char* key, const char* expected)
{
    const uint16_t* text = Re3ModTextFallback(key, missing, missing);
    assert(text);
    for (; *expected; ++text, ++expected) assert(*text == *expected);
    assert(!*text);
}

int main(int argc, char**)
{
    if (argc == 1) {
        assert(Re3ModTextFallback("FEC_WAL", missing, missing) == missing);
        return 0;
    }

    check("FEC_WAL", "Walk");
    check("FEC_RZO", "Radar zoom");
    check("FEC_REL", "Reload");
    check("FEC_ATK", "Attack");
    check("FEC_NRS", "Next station");
    check("FEC_PRS", "Previous station");
    check("FEC_RTC", "Rotate camera");
    check("FEC_PAD", "GAMEPAD");
    check("FEC_LSF", "LSHIFT");
    check("FEC_R3", "(R3 BUTTON)");
    check("FEC_WAR", "WARNING");
    check("FET_AGC", "GAMEPAD CONFIGURATION");
    check("PM_EXIT", "EXIT");

    assert(Re3ModTextFallback("FEC_WAL", localized, missing) == localized);
    overrideText = localized;
    assert(Re3ModTextFallback("FEC_WAL", missing, missing) == localized);
    overrideText = nullptr;
    check("FEC_WAL", "Walk");
}
