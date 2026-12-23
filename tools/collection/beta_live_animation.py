"""Integrate the linked III Beta hand and gang movement switch."""
from pathlib import Path

from .prepare_re3 import replace_once


def patch(engine: Path) -> None:
    directory = engine / "src/animation"
    manager = directory / "AnimManager.cpp"
    header = directory / "AnimManager.h"
    blend = directory / "RpAnimBlend.cpp"
    api = replace_once(header.read_text(encoding="latin-1"), "class CAnimBlendAssociation;",
        """class CAnimBlendAssociation;
bool BetaLiveAnimation(const char* root, bool enabled);
void BetaLiveAssociation(CAnimBlendAssociation& association);
bool BetaLiveSprint();""")
    source = manager.read_text(encoding="latin-1")
    anchor = '#include "CollectionPoseTemplates.inc"'
    source = replace_once(source, anchor, anchor + '\n#include "BetaLiveAnimation.inc"')
    source = replace_once(source, "ms_animCache.Shutdown();",
        "BetaAnimation::Unloading();\n\tms_animCache.Shutdown();")
    source = replace_once(source, """if (CollectionFeatures::Component("beta-gang-sprint", false)) {
        aGang1Animations[ANIM_STD_RUN] = aPlayerAnimations[ANIM_STD_RUNFAST];
        aGang2Animations[ANIM_STD_RUN] = aPlayerAnimations[ANIM_STD_RUNFAST];
    }""", """aGang1Animations[ANIM_STD_RUN] = aGang2Animations[ANIM_STD_RUN] =
        BetaLiveSprint() ? aPlayerAnimations[ANIM_STD_RUNFAST] : "run_gang1";""")
    anchor = "\n}\n\nvoid\nCAnimManager::LoadAnimFile(const char *filename)"
    source = replace_once(source, anchor, "\n    BetaAnimation::Loaded();" + anchor)

    update = blend.read_text(encoding="latin-1")
    anchor = "if(assoc->UpdateBlend(timeDelta)){"
    update = replace_once(update, anchor, anchor + """
            if (assoc->animId == ANIM_STD_RUN || assoc->animId == ANIM_STD_WEAPON_HGUN_BODY)
                BetaLiveAssociation(*assoc);""")
    update = replace_once(update,
        'static const bool betaGangSprint = CollectionFeatures::Component("beta-gang-sprint", false);',
        'const bool betaGangSprint = BetaLiveSprint();')
    header.write_bytes(api.encode("latin-1"))
    manager.write_bytes(source.encode("latin-1"))
    blend.write_bytes(update.encode("latin-1"))
    adapter = Path(__file__).with_name("BetaLiveAnimation.inc")
    (directory / adapter.name).write_bytes(adapter.read_bytes())
