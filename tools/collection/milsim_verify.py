"""Exercise MilSim through the hidden controller, never desktop input."""
from pathlib import Path
from .prepare_re3 import replace_once


def apply(engine: Path):
    core = engine / "src/core"
    name = "RncMilsimVerify.inc"
    (core / name).write_bytes(Path(__file__).with_name(name).read_bytes())
    bullets = engine / "src/weapons/BulletInfo.cpp"
    marker = "++ms_shots;"
    bullets.write_bytes(replace_once(bullets.read_text("latin-1"), marker, marker + """
        extern bool CollectionVerifying();
        extern void RncMilsimCountRound(CEntity*);
        if (CollectionVerifying()) RncMilsimCountRound(pSource);""").encode("latin-1"))
    pad = core / "Pad.cpp"
    marker = "if (BetaSkipIntro()) GetPad(0)->NewState.Cross = 255;"
    pad.write_bytes(replace_once(pad.read_text("latin-1"), marker, marker + """
        extern void RncMilsimTestInput(CPad&);
        RncMilsimTestInput(*GetPad(0));""").encode("latin-1"))
    verify = core / "BetaVerification.inc"
    code = replace_once(verify.read_text("latin-1"), "static void VerifyBetaFrame()",
                        '#include "RncMilsimVerify.inc"\n\nstatic void VerifyBetaFrame()')
    marker = "if (betaPlayFrames >= 75 && CTimer::GetTimeInMilliseconds() - betaStartMs >= 3200) {"
    code = replace_once(code, marker, """if (RncMilsimEnabled() && !VerifyMilsimFrame()) return;
    """ + marker)
    code = replace_once(code, "betaComplete = valid && frame && ready",
                        "betaComplete = (!RncMilsimEnabled() || milsimPassed) && valid && frame && ready")
    verify.write_bytes(code.encode("latin-1"))
