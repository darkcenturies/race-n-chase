"""Replay actual particle motion and appearance between simulation updates.

ModernCore's particle motion tracker reconstructs identities from anonymous
submitted quads. Here the native simulation already provides a stable pool
slot. Capture the endpoints there and invalidate them on each allocation.
"""
from pathlib import Path


def replace(text, key, new, count=1):
    if text.count(key) != count:
        raise ValueError(f"Check particle replay binding: {key}")
    return text.replace(key, new)


def edit(path, transform):
    code = path.read_text(encoding="latin1")
    if '#include "ParticleReplay.h"' not in code:
        path.write_bytes(transform(code).encode("latin1"))


_CLASSIC = """
static RncParticleStep rncParticles[MAX_PARTICLES_ON_SCREEN];

static RncParticlePose rncParticlePose(const CParticle* p)
{
    RncParticlePose pose = {p->m_vecPosition.x, p->m_vecPosition.y, p->m_vecPosition.z,
        p->m_fSize, float(p->m_nRotation), float(p->m_nAlpha), float(p->m_nColorIntensity), 0.0f};
    return pose;
}

static RncParticlePose rncParticlePicture(const CParticle* p)
{
    const RncParticlePose current = rncParticlePose(p);
    RncParticlePose result;
    const float fraction = RNC_FRACTION;
    if (fraction < 1.0f && !CTimer::GetIsPaused() &&
        RncParticleSample(&rncParticles[p - gParticleArray], CTimer::GetFrameCounter(),
                          &current, fraction, &result)) return result;
    return current;
}
"""

_STRETCH = """
static RncParticleStretch rncStretch[MAX_PARTICLES_ON_SCREEN];
static float rncParticleStretch(const CParticle* p, bool vertical, float low, float high)
{
    const auto draw = [=]() { return CGeneral::GetRandomNumberInRange(low, high); };
    if (rncParticleFraction >= 1.f || CTimer::GetIsPaused()) return draw();
    return rncStretch[p - gParticleArray].sample(CTimer::GetFrameCounter(), vertical, draw);
}
"""

_CARRIED = """
    if (CParticleSourceScope::ms_bActive) {
        RncParticlePose to = rncParticlePose(pParticle), from = to;
        from.x = pParticle->m_vecPrevPosition.x;
        from.y = pParticle->m_vecPrevPosition.y;
        from.z = pParticle->m_vecPrevPosition.z;
        rncParticles[pParticle - gParticleArray].capture(CTimer::GetFrameCounter(), 1.f, from, to);
    }
"""


def screen_trail(draw, key):
    start = draw.index("else if ( psystem->Flags & SCREEN_TRAIL )")
    stop = draw.index("else if ( psystem->Flags & SPEED_TRAIL )", start)
    block = draw[start:stop]
    fields = ("particle->m_vecScreenPosition = coors;" if key == "iii" else
              "particle->m_fZGround = coors.x;")
    record = block.index(fields)
    close = block.rindex("}")
    tag = "float fTrailLength;"
    block = replace(block[:record], tag, tag + """
                    RncParticleTrail& trail = rncTrails[particle - gParticleArray];
                    const uint32 tick = CTimer::GetFrameCounter();
                    const bool repeat = trail.replay(tick, fTrailLength, fRotation);
                    if (!repeat) {
                    const RncParticleStep& step = rncParticles[particle - gParticleArray];
                    const float trailStep = step.tick == tick && step.duration > 0 ?
                        step.duration : CTimer::GetTimeStep();
                    """) + block[close:]
    block = replace(block, "fSpeed * CTimer::GetTimeStep() * w", "fSpeed * trailStep * w")
    tag = "CSprite::RenderBufferedOneXLUSprite_Rotate_Dimension("
    block = replace(block, tag, """trail.record(tick, fTrailLength, fRotation);
                    """ + draw[start+record:start+close] + """
                    }
                    """ + tag)
    return draw[:start] + block + draw[stop:]


def classic(text, key):
    # Display state never replaces native particle slots, even temporarily.
    fraction = {
        "iii": "CTimer::GetLogicalFrameFraction()",
        "vc": "CTimer::IsFixedRender() ? CTimer::Presentation().alpha : 1.0f",
        "openlcs": "rncParticleFraction",
    }[key]
    tag = "CParticle gParticleArray[MAX_PARTICLES_ON_SCREEN];"
    phase = "\nfloat rncParticleFraction = 1.f;\n" + _STRETCH if key == "openlcs" else ""
    if key != "vc":
        phase += "\nstatic RncParticleTrail rncTrails[MAX_PARTICLES_ON_SCREEN];\n"
    text = replace(text, tag, tag + phase + _CLASSIC.replace("RNC_FRACTION", fraction))
    tag = "m_pUnusedListHead = pParticle->m_pNext;"
    reset = "rncParticles[pParticle - gParticleArray].reset();\n"
    if key == "openlcs":
        reset += "    rncStretch[pParticle - gParticleArray].reset();\n"
    if key != "vc":
        reset += "    rncTrails[pParticle - gParticleArray].reset();\n"
    text = replace(text, tag, reset +
                   (_CARRIED if key == "iii" else "") + "    " + tag)
    tag = "void CParticle::RemoveParticle(CParticle *pParticle, CParticle *pPrevParticle, tParticleSystemData *pPSystemData)\n{"
    text = replace(text, tag, tag + "\n    " + reset)
    start = text.index("void CParticle::Update()")
    end = text.index("particle->m_vecPosition = " + ("moveStep;" if key == "iii" else "vecPos;"), start)
    end = text.index(";", end) + 1
    tag = "bRemoveParticle = false;"
    loop = replace(text[start:end], tag, tag + """
            RncParticleStep& rncStep = rncParticles[particle - gParticleArray];
            RncParticlePose rncFrom = rncParticlePose(particle);
            // An attached newborn can have an authored source transform.
            if (rncStep.duration > 0 && rncStep.tick == CTimer::GetFrameCounter())
                rncFrom = rncStep.start;
            rncStep.reset();""")
    text = text[:start] + loop + """
            rncStep.capture(CTimer::GetFrameCounter(), CTimer::GetTimeStep(), rncFrom,
                            rncParticlePose(particle));""" + text[end:]

    # 2D screen droplets retain native timing. Only the projected world sprite
    # changes, including the point used to sort its translucent layer.
    if key == "iii":
        text = replace(text, "float depth; bool overlay; };",
                       "float depth; bool overlay; RncParticlePose pose; };")
        tag = "const float depth=overlay?0.f:(TheCamera.m_viewMatrix*p->m_vecPosition).z;"
        text = replace(text, tag, """const auto pose = overlay ? rncParticlePose(p) : rncParticlePicture(p);
            const float depth=overlay?0.f:(TheCamera.m_viewMatrix*CVector(pose.x,pose.y,pose.z)).z;""")
        text = replace(text, "int32(count),depth,overlay}", "int32(count),depth,overlay,pose}")
    if key == "vc":
        # Keep the existing per-tick stretch and trail samples.
        for line in ("CVector previous;", "view.previous = pParticle->m_vecPosition;",
                     "view.previous = particle->m_vecPosition;"):
            text = replace(text, line, "")
        text = replace(text, "CVector position = particle->m_vecPosition;", "")
        text = replace(text, "if(CTimer::IsFixedRender())\n\t\t\t\t\tposition = view.previous + "
                       "(position - view.previous) * CTimer::Presentation().alpha;", "")
    arg = "position" if key == "vc" else "particle->m_vecPosition"
    start = text.index(f"if ( CSprite::CalcScreenCoors({arg}, &coors, &w, &h, true) )")
    end = text.index("CSprite::FlushSpriteBuffer();", start)
    draw = text[start:end]
    if key == "openlcs":
        # Match the existing per-axis VC approach for projected particles.
        for axis, vertical, count in (("w", "false", 3), ("h", "true", 3)):
            draw = replace(draw, axis + " += CGeneral::GetRandomNumberInRange(",
                           axis + " += rncParticleStretch(particle, " + vertical + ", ", count)
    for field, value in (("m_vecPosition", "position"), ("m_fSize", "rncDraw.size"),
                         ("m_nRotation", "rncDraw.degrees"), ("m_nAlpha", "rncOpacity"),
                         ("m_nColorIntensity", "rncIntensity")):
        draw = draw.replace("particle->" + field, value)
    intro = ("const RncParticlePose& rncDraw = item.pose;" if key == "iii" else
             "const RncParticlePose rncDraw = rncParticlePicture(particle);")
    intro += """
            CVector position(rncDraw.x,rncDraw.y,rncDraw.z);
            const uint8 rncOpacity = uint8(rncDraw.alpha + 0.5f);
            const uint8 rncIntensity = uint8(rncDraw.intensity + 0.5f);
            """
    if key != "vc":
        # Avoid NaN for two identical projections of a stationary trail.
        draw = draw.replace("Asin(vecDist.x / fDist)",
                            "fDist > 0 ? Asin(Clamp(vecDist.x / fDist, -1.0f, 1.0f)) : 0.0f")
        draw = screen_trail(draw, key)
    return '#include "ParticleReplay.h"\n' + text[:start] + intro + draw + text[end:]


def fixed_scope(text):
    tag = "if (active) visitAll(Present, false, game.renderAlpha());"
    text = replace(text, tag, "rncParticleFraction = active ? game.renderAlpha() : 1.f;\n        " + tag)
    tag = "if (active) visitAll(Restore, false, 0.0f);"
    text = replace(text, tag, "rncParticleFraction = 1.f;\n        " + tag)
    return 'extern float rncParticleFraction;\n' + text


def hosted(text):
    tag = "class PictureParticle_c"
    text = replace(text, tag, """static RncParticleStep rncParticles[FX_NUM_EMITTER_PARTICLES];
static RncParticlePose rncParticlePose(const RwV3d& pos, float age, float degrees)
{
    RncParticlePose pose = {pos.x, pos.y, pos.z, 0.f, degrees, 0.f, 0.f, age};
    return pose;
}

""" + tag)
    tag = "bool m_bUnborn;"
    text = replace(text, tag, tag + "\n    bool m_bSampled;\n    float m_rotation;")
    tag = "float &currLife, float life)"
    text = replace(text, tag, """float &currLife, float life,
                      const RncParticleStep &step, float rotation, bool paused)""")
    text = replace(text, "m_bUnborn(false)", "m_bUnborn(false), m_bSampled(false), m_rotation(rotation)")
    tag = "if (delay <= 0.0f)\n            return;"
    text = replace(text, tag, """if (delay <= 0.0f || paused)
            return;
        // Interpolate across the actual physics result, including wind, drag
        // and water contacts. The interval is in picture-clock seconds, while
        // the age endpoints include the individual emitter's time multiplier.
        if (step.duration >= delay) {
            const RncParticlePose current = rncParticlePose(pos,currLife,rotation);
            RncParticlePose sampled;
            if (RncParticleSample(&step,CTimer::m_FrameCounter,&current,1.f-delay/step.duration,&sampled)) {
                pos.x=sampled.x; pos.y=sampled.y; pos.z=sampled.z;
                currLife=sampled.age;
                m_rotation=sampled.degrees;
                m_bSampled=true;
                return;
            }
        }""")
    tag = "bool IsUnborn() const { return m_bUnborn; }"
    text = replace(text, tag, tag + "\n    float Angle(float live) const { return m_bSampled ? m_rotation : live; }")
    tag = "prtPtr->m_currLife, prtPtr->m_life);"
    text = replace(text, tag, """prtPtr->m_currLife, prtPtr->m_life,
            rncParticles[prtPtr - g_fxMan.m_emitterParticles], prtPtr->m_currRot,
            prtPtr->m_fxSysPtr->m_playStatus == FX_PAUSED);""", 2)
    text = replace(text, "if (prtPtr->m_currRot > 0.0f)", """const float rncAngle = prtPtr->m_zRot == FX_PRT_NO_ZROT ?
            picture.Angle(prtPtr->m_currRot) : prtPtr->m_currRot;
        if (rncAngle != 0.0f)""", 2)
    text = replace(text, "prtPtr->m_currRot * (3.14159f / 180.0f)", "rncAngle * (3.14159f / 180.0f)", 2)
    tag = "prtPtr->m_currLife = 0.0f;"
    text = replace(text, tag, "rncParticles[prtPtr - g_fxMan.m_emitterParticles].reset();\n        " + tag)
    tag = "bool8 FxEmitterBP_c::UpdateParticle(float deltaTime, FxEmitterPrt_c *prtPtr)\n{"
    text = replace(text, tag, tag + """
    RncParticleStep& rncStep = rncParticles[prtPtr - g_fxMan.m_emitterParticles];
    rncStep.reset();
    const float rncInterval = deltaTime;
    const RncParticlePose rncFrom = rncParticlePose(prtPtr->m_pos,prtPtr->m_currLife,prtPtr->m_currRot);""")
    tag = "    return false;\n}\n\nbool8 FxEmitterBP_c::IsFxInfoPresent"
    text = replace(text, tag, """    rncStep.capture(CTimer::m_FrameCounter,rncInterval,rncFrom,
                    rncParticlePose(prtPtr->m_pos,prtPtr->m_currLife,prtPtr->m_currRot));
""" + tag)
    return '#include "ParticleReplay.h"\n' + text


def patch(key: str, root: Path):
    src = root / "src"
    if key == "sa":
        edit(src / "Game/Effects/fxEmitter.cpp", hosted)
        return
    if key == "openlcs":
        path = src / "core/main.cpp"
        text = path.read_text(encoding="latin1")
        if "extern float rncParticleFraction;" not in text:
            path.write_bytes(fixed_scope(text).encode("latin1"))
    edit(src / "renderer/Particle.cpp", lambda t: classic(t, key))
