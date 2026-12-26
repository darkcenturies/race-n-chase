"""Bind HUD counters and result lettering without changing the shared font atlas."""
from pathlib import Path

from .prepare_re3 import replace_once


def script_prompts(code: str) -> str:
    # Each script parser handles the green objective and red warning tokens.
    if '#include "BetaResults.h"' not in code:
        code = replace_once(code, '#include "Font.h"',
                            '#include "Font.h"\n#include "CollectionFeatures.h"\n#include "BetaResults.h"')
    for token, rgb, colour in (("g", "95, 160, 106", "objective"), ("r", "113, 43, 73", "face")):
        old = f"case '{token}': SetColor(CRGBA({rgb}, 255)); break;"
        if code.count(old) != 2:
            raise ValueError(f"Both native {token} tokens are required")
        code = code.replace(old, f"""case '{token}': {{
            constexpr unsigned ink = BetaResults::{colour};
            SetColor(CollectionFeatures::BetaHud() ?
                CRGBA(ink >> 16, (ink >> 8) & 255, ink & 255, 255) : CRGBA({rgb}, 255));
            break;
        }}""")
    return code


def counter_shadows(text: str) -> str:
    # Preserve the non-Beta expressions, including asymmetric icon baselines.
    lines = text.splitlines(keepends=True)
    for i, line in enumerate(lines):
        if "CFont::PrintString(" not in line or "SCREEN_SCALE_Y_FIX(2.0f)" not in line:
            continue
        if not any(anchor in line for anchor in ("MONEY_X", "HEALTH_X", "182.0f", "CLOCK_X", "fStarsX", "TIMER_RIGHT_OFFSET")):
            continue
        line = line.replace("SCREEN_SCALE_Y_FIX(2.0f)", "counterY")
        if "sPrintIcon" in line and "fStarsX" not in line:
            if "182.0f" in line:
                line = line.replace("SCREEN_SCALE_X_FIX(2.0f)", "(betaHudColours ? 0.f : SCREEN_SCALE_X_FIX(2.0f))")
            line = line.replace("SCREEN_SCALE_X(2.0f)", "iconDrop")
        else:
            line = line.replace("SCREEN_SCALE_X_FIX(2.0f)", "counterX").replace("SCREEN_SCALE_X(2.0f)", "iconDrop")
        lines[i] = line
    return "".join(lines)


def cash_digits(text: str) -> str:
    # Keep the engine's active palette, signed formatting and leading-zero
    # setting. Fall back to the two original passes if the provider is absent.
    start = text.index("CFont::PrintString(SCREEN_SCALE_FROM_RIGHT(MONEY_X)")
    end = text.index("SCREEN_SCALE_Y(43.0f), sPrint);", start) + len("SCREEN_SCALE_Y(43.0f), sPrint);")
    shadow, tint, face = (line.strip() for line in text[start:end].splitlines())
    if not tint.startswith("CFont::SetColor(") or not tint.endswith(");") or "MONEY_X" not in face:
        raise ValueError("Unexpected cash counter layout")
    ink = tint[len("CFont::SetColor("):-2]
    return text[:start] + f"""const CRGBA cashInk = {ink};
        const bool customCash = CollectionFeatures::BetaFonts() &&
            BetaHud::drawCash(sPrint, cashInk, counterY);
        if (!customCash) {shadow}
        CFont::SetColor(cashInk);
        if (!customCash) {face}""" + text[end:]


def menu_shadow(frontend: Path):
    code = frontend.read_text(encoding="latin1")
    # The stock loops set the foreground colour at the end of layer zero.
    # Skip only its print, keeping selection, alignment and fade logic intact.
    anchor = "CFont::SetColor(CRGBA(0, 0, 0, FadeIn(90)));\n\n\t\t\t// Button and it's shadow"
    code = replace_once(code, anchor, """const bool betaRows = CollectionFeatures::BetaHud() && CFont::ModIsLatin();
            const bool headingRow = BetaHud::automaticShadow();
            CFont::SetColor(CRGBA(0, 0, 0, FadeIn(betaRows ? 255 : 90)));""")
    item = "float itemX = MENU_X_LEFT_ALIGNED(textLayer + columnWidth);"
    code = replace_once(code, item, item + """
                float valueX = MENU_X_RIGHT_ALIGNED(columnWidth - textLayer);
                if (betaRows && !textLayer && !headingRow) {
                    const float drop = BetaHud::headingShadow(CFont::Details.scaleY);
                    itemX = MENU_X_LEFT_ALIGNED(1.f + columnWidth) + drop;
                    valueX = MENU_X_RIGHT_ALIGNED(columnWidth - 1.f) + drop;
                    itemY = MENU_Y(1.f + nextItemY) + drop;
                }""")
    for args in ("itemX, itemY, leftText", "MENU_X_RIGHT_ALIGNED(columnWidth - textLayer), itemY, rightText"):
        original = "CFont::PrintString(" + args + ");"
        code = replace_once(code, original, "if (textLayer || !headingRow) " +
                            original.replace("MENU_X_RIGHT_ALIGNED(columnWidth - textLayer)", "valueX"))
    # The two controller layouts and the skin list have independent button loops.
    for prefix, count in (("MENU_X_RIGHT_ALIGNED(CONTSETUP_BACK_RIGHT", 2),
                          ("MENU_X_RIGHT_ALIGNED(PLAYERSETUP_LIST_RIGHT - 3 - i)", 1),
                          ("MENU_X_LEFT_ALIGNED(i + PLAYERSETUP_LIST_LEFT)", 1)):
        call = "CFont::PrintString(" + prefix
        if code.count(call) != count:
            raise ValueError("Missing menu shadow pass for " + prefix)
        code = code.replace(call, "if (i || !BetaHud::automaticShadow()) " + call)
    code = replace_once(code, '#include "Font.h"', '#include "Font.h"\n#include "BetaHeading.h"')
    frontend.write_bytes(code.encode("latin1"))


def install(source: Path):
    renderer = source / "src/renderer"
    for name in ("BetaHeading.h", "BetaHudGlyphs.h", "BetaHud.h", "BetaResults.h", "CollectionBetaHud.inc"):
        (renderer / name).write_bytes(Path(__file__).with_name(name).read_bytes())
    hud = renderer / "Hud.cpp"
    text = hud.read_bytes().decode("latin1").replace("\r\n", "\n")
    if '#include "CollectionBetaHud.inc"' in text:
        return
    if "CHud::Layout().weaponX" in text:
        adapter = renderer / "CollectionBetaHud.inc"
        adapter.write_bytes(adapter.read_bytes().replace(b"WEAPON_X", b"CHud::Layout().weaponX"))

    anchor = '#include "CollectionE3Logo.inc"'
    if text.count(anchor) != 1 or "BetaHudEnabled()" in text:
        raise ValueError("Prepare Beta lettering from the clean pinned HUD")
    text = text.replace(anchor, anchor + '\n#include "CollectionBetaHud.inc"')

    # The cash provider never replaces the shared atlas used by menus.
    # Keep the minimum readable ammo width on small displays.
    ammo_print = "if (!CDarkel::FrenzyOnGoing() && !FindPlayerPed()->GetWeapon()->IsTypeMelee()) {"
    text = replace_once(text, ammo_print, ammo_print + """
            if (CollectionFeatures::BetaFonts() && CFont::Details.scaleX < 12.f/32.f)
                CFont::SetScale(12.f/32.f, CFont::Details.scaleY);""")
    scope = "const bool betaHudColours = CollectionFeatures::BetaHud();"
    text = cash_digits(counter_shadows(text))
    text = replace_once(text, scope, scope + """
        BetaHud::CounterInk counterInk;
        const float drop = BetaHud::counterShadow(SCREEN_HEIGHT);
        const float counterY = betaHudColours ? drop : SCREEN_SCALE_Y_FIX(2.0f);
        const float counterX = betaHudColours ? drop : SCREEN_SCALE_X_FIX(2.0f);
        const float iconDrop = betaHudColours ? drop : SCREEN_SCALE_X(2.0f);""")
    # Keep special Darkel icons ahead of the normal sprite in both UV branches.
    sprite = "Sprites[Re3AlphaWeaponIconBase(WeaponType)]"
    draw = sprite + ".Draw("
    if text.count(draw) != 2:
        raise ValueError("Missing weapon sprite branches")
    text = text.replace(draw, """\n            if (!(betaWeaponHud && betaHudColours && BetaHud::drawWeapon(
                    """ + sprite + """.m_pTexture,
                    CRect(SCREEN_SCALE_FROM_RIGHT(WEAPON_X), SCREEN_SCALE_Y(27.0f),
                          SCREEN_SCALE_FROM_RIGHT(WEAPON_X)+SCREEN_SCALE_X(64.0f),
                          SCREEN_SCALE_Y(27.0f)+weaponHeight), drop)))
                """ + draw)
    menu_shadow(source / "src/core/Frontend.cpp")
    shutdown = "void CHud::Shutdown()\n{"
    centred = "CFont::SetColor(CRGBA(0, 0, 0, BigMessageAlpha[0]));"
    if text.count(shutdown) != 1 or text.count(centred) != 1:
        raise ValueError("Missing HUD shutdown or centred mission result")
    text = text.replace(shutdown, "namespace BetaHud { static void releaseWeapon(); }\n" +
                        shutdown + "\n    BetaHud::releaseWeapon();")
    text = text.replace(centred, "BetaHud::MissionInk missionInk;\n\t\t\t\t" + centred)

    # GTA 2000's bright menu accent. Preserve the game's fade and black shadow.
    colour = "CRGBA(BIGMESSAGE_COLOR.r, BIGMESSAGE_COLOR.g, BIGMESSAGE_COLOR.b, BigMessageAlpha[0])"
    text = replace_once(text, colour, "CollectionFeatures::BetaHud() ? CRGBA(80, 155, 255, BigMessageAlpha[0]) : " + colour)

    # Keep both engine queues, timers and original fallback draws intact.
    # Use the same centre width and line measurement as the native caption.
    caption = ("CFont::PrintString(rectWidth / 2.0f + radarBulge - SCREEN_SCALE_X_FIX(shadow), "
               "SCREEN_SCALE_Y_PC(4.0f) + SCREEN_SCALE_FROM_BOTTOM(SUBS_Y) - SCREEN_SCALE_Y_FIX(shadow), m_Message);")
    text = replace_once(text, caption, """if (BetaResults::mission(m_BigMessage[0]) && BetaResultMask())
                CFont::PrintStringFromBottom(rectWidth / 2.0f + radarBulge - SCREEN_SCALE_X_FIX(shadow),
                    BetaResults::captionBottom(SCREEN_HEIGHT), m_Message);
            else
                """ + caption)
    # Suppress the location label while a mission result owns the corner.
    text = replace_once(text, "if (m_pZoneName) {",
                        "if (m_pZoneName && !(CollectionFeatures::BetaHud() && "
                        "BetaResults::mission(m_BigMessage[0]))) {")
    for slot, marker, extra in (
        (0, "BetaHud::MissionInk missionInk;", ", m_BigMessage[2][0] != 0"),
        (2, "CFont::SetColor(CRGBA(0, 0, 0, BigMessageAlpha[2]", ""),
    ):
        start = text.index(marker)
        end = text.index("\n\t\t\t}\n\t\t\telse", start)
        if f"m_BigMessage[{slot}]" not in text[start:end]:
            raise ValueError(f"Missing result draw for style {slot}")
        draw = f"DrawBetaResult(m_BigMessage[{slot}], BigMessageAlpha[{slot}]{extra})"
        text = (text[:start] + f"if (!{draw}) {{" + "\n\t\t\t\t\t" +
                text[start:end].replace("\n\t\t\t\t", "\n\t\t\t\t\t") + "\n\t\t\t\t}" + text[end:])
    # When the shared heading supplies a drop, skip only the old manual one.
    # Preserve all original calls for other editions and non-Latin dictionaries.
    def manual_shadows(code, markers):
        lines = code.splitlines(keepends=True)
        for marker in markers:
            hits = [i for i, line in enumerate(lines) if "CFont::PrintString(" in line and marker in line]
            if not hits:
                raise ValueError(f"Missing heading shadow for {marker}")
            for i in hits:
                lines[i] = lines[i].replace("CFont::PrintString(", "if (!BetaHud::automaticShadow()) CFont::PrintString(")
        return "".join(lines)

    text = manual_shadows(text, ("SCREEN_SCALE_Y_FIX(2.0f), m_BigMessage[0]",
                                 "SCREEN_SCALE_Y_PC(2.0f), m_BigMessage[1]",
                                 "SCREEN_SCALE_Y(4.0f), m_BigMessage[2]"))
    hud.write_bytes(text.encode("latin1"))
    for name, marker in (("audio/MusicManager.cpp", "SCREEN_SCALE_Y(2.0f), pCurrentStation"),
                         ("core/main.cpp", "SCREEN_SCALE_Y(40.0f+2.0f), ustr")):
        path = source / "src" / name
        code = replace_once(path.read_text(encoding="latin1"), '#include "Font.h"',
                            '#include "Font.h"\n#include "BetaHeading.h"')
        path.write_bytes(manual_shadows(code, (marker,)).encode("latin1"))

    font = renderer / "Font.cpp"
    code = script_prompts(font.read_text(encoding="latin1"))
    # Give each heading glyph a black drop with the same UVs as its face.
    # Black page titles and the timer clock must not get a second impression.
    code = replace_once(code, '#include "BetaResults.h"', '#include "BetaResults.h"\n#include "BetaHeading.h"')
    native = "if(Details.dropShadowPosition != 0){"
    code = replace_once(code, native, """if (BetaHud::automaticShadow()) {
            if (Details.color.r || Details.color.g || Details.color.b) {
                const float d = BetaHud::headingShadow(Details.scaleY);
                CSprite2d::AddSpriteToBank(Details.bank + Details.style,
                    CRect(x+d, y+d, x+d+32.f*Details.scaleX, y+d+20.f*Details.scaleY),
                    CRGBA(0, 0, 0, Details.color.a),
                    xoff/16.f, yoff/12.8f, (xoff+1.f)/16.f-.001f, yoff/12.8f,
                    xoff/16.f, (yoff+1.f)/12.8f-.002f, (xoff+1.f)/16.f-.001f, (yoff+1.f)/12.8f-.002f);
            }
        } else """ + native)
    font.write_bytes(code.encode("latin1"))

    # Only the M_PASS display copy loses the formatted cash suffix.
    # Leave script rewards, other big messages and the original GXT intact.
    messages = source / "src/text/Messages.cpp"
    code = messages.read_text(encoding="latin1")
    code = replace_once(code, '#include "Text.h"',
                        '#include "Text.h"\n#include "CollectionFeatures.h"\n#include "BetaResults.h"')
    display = "CHud::SetBigMessage(outstr, i);"
    code = replace_once(code, display, """if (i == 0 && outstr[0] && CollectionFeatures::BetaHud() &&
            BIGMessages[i].m_Stack[0].m_pText == TheText.Get("M_PASS"))
            BetaResults::hideReward(outstr);
        """ + display)
    messages.write_bytes(code.encode("latin1"))

    darkel = source / "src/control/Darkel.cpp"
    code = darkel.read_text(encoding="latin1")
    code = replace_once(code, '#include "Font.h"', '#include "Font.h"\n#include "BetaHeading.h"')
    timer = "if (CDarkel::TimeLimit >= 0) {"
    code = replace_once(code, timer, "BetaHud::CounterInk counterInk;\n\t\t\t" + timer)
    for row in ("108.0f", "DARKEL_COUNTER_HEIGHT"):
        original = f"SCREEN_SCALE_FROM_RIGHT(34.0f - 1.0f), SCREEN_SCALE_Y({row} + 1.0f)"
        offset = "(CollectionFeatures::BetaHud() ? BetaHud::counterShadow(SCREEN_HEIGHT) : SCREEN_SCALE_{}(1.0f))"
        code = replace_once(code, original, "SCREEN_SCALE_FROM_RIGHT(34.0f) + " + offset.format("X") +
                            f", SCREEN_SCALE_Y({row}) + " + offset.format("Y"))
    darkel.write_bytes(code.encode("latin1"))

    # Keep the stock texture and filtering for every font bank.
    sprites = renderer / "Sprite2d.cpp"
    code = sprites.read_text(encoding="latin1")
    code = replace_once(code, '#include "Font.h"', '#include "Font.h"\n#include "BetaHeading.h"')
    # Reuse the native append and capacity check for each half of a gradient.
    start = code.index("\tSetVertices(&maBankVertices", code.index("CSprite2d::AddSpriteToBank("))
    end = code.index("\n}", start)
    append = replace_once(code[start:end], "rect, col, col, col, col,", "box, bottom, bottom, top, top,")
    code = code[:start] + """    auto append = [&](const CRect& box, CRGBA top, CRGBA bottom,
                      float v0, float v1, float v2, float v3) {
""" + append + """
    };
    if (auto* ramp = BetaHud::headingRamp(bank, col)) {
        const CRect& r = rect;
        auto tint = [&](unsigned rgb) {
            return CRGBA(rgb >> 16, (rgb >> 8) & 255, rgb & 255, col.a);
        };
        // The ink occupies rows 8..31 of a 40-row cell. Extend the
        // colours over the padding while keeping UVs continuous.
        const float stops[] = {0.f, .2f, .5f, .8f, 1.f};
        const CRGBA shades[] = {tint(ramp->top), tint(ramp->top), tint(ramp->middle),
                                tint(ramp->bottom), tint(ramp->bottom)};
        for (int i = 0; i < 4; ++i) {
            const float y = r.top + (r.bottom-r.top)*stops[i];
            const float next = r.top + (r.bottom-r.top)*stops[i+1];
            const float v = v0 + (v2-v0)*stops[i];
            const float vn = v0 + (v2-v0)*stops[i+1];
            append(CRect(r.left,y,r.right,next), shades[i], shades[i+1], v,v,vn,vn);
        }
    } else append(rect,col,col,v0,v1,v2,v3);""" + code[end:]
    sprites.write_bytes(code.encode("latin1"))
